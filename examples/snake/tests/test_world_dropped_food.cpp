// SPDX-License-Identifier: Apache-2.0
// The food that a dead snake leaves: it remembers whose it was for a while, and then it is food like any
// other.
#include "rules/world.hpp"
#include "test_support.hpp"
#include "world_support.hpp"

#include <algorithm>
#include <cstdint>
#include <numbers>
#include <vector>

using snake::Food;
using snake::Rules;
using snake::Vec2;
using snake::World;
using snake::test::ExactRules;
using snake::test::kExactStep;

namespace {

constexpr float kHalfPi = std::numbers::pi_v<float> / 2.0f;

// Rules with no food of the world, and a short highlight so that the tests do not have to wait.
Rules ShortHighlight(uint32_t ticks) {
    Rules rules = ExactRules();
    rules.dropped_food_ticks = ticks;
    return rules;
}

// Puts a snake with a body of three segments (a score of 6, so three pieces worth 2) on the x axis, with the
// head at the origin. The pieces it leaves are on the segments, at -1, -2 and -3 m.
void PlaceThreeSegments(World& world, snake::PlayerId player, float z) {
    world.PlaceSnake(player, Vec2{0.0f, z}, 0.0f, 6);
}

const Food* FindFood(const World& world, uint32_t id) {
    for (const Food& food : world.Foods()) {
        if (food.id == id) {
            return &food;
        }
    }
    return nullptr;
}

bool Contains(const std::vector<uint32_t>& ids, uint32_t id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

} // namespace

TESSERA_TEST(food_left_by_a_dead_snake_remembers_who_it_was) {
    Rules rules = ShortHighlight(600);
    rules.food_target = 4; // food of the world, made when the world is built
    World world(rules, 1);
    const uint32_t ordinary = world.AddFood(Vec2{5.0f, 5.0f}, 1);
    world.TakeEvents();
    PlaceThreeSegments(world, 0, 0.0f); // the owner 0 is the one that a "plus one" is for
    PlaceThreeSegments(world, 7, 50.0f);
    world.TakeEvents();
    TESSERA_CHECK(world.Kill(0));
    TESSERA_CHECK(world.Kill(7));
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.food_added.size() == 6);
    for (std::size_t i = 0; i < events.food_added.size(); ++i) {
        TESSERA_CHECK(events.food_added[i].dropped_by == (i < 3 ? 1u : 8u));
    }
    // The pieces that stay in the world say the same, and the ones that nobody dropped say nothing.
    std::size_t marked = 0;
    for (const Food& food : world.Foods()) {
        if (food.dropped_by != 0) {
            ++marked;
        } else {
            TESSERA_CHECK(food.id <= ordinary);
        }
    }
    TESSERA_CHECK(marked == 6);
    TESSERA_CHECK(FindFood(world, ordinary) != nullptr && FindFood(world, ordinary)->dropped_by == 0);
}

TESSERA_TEST(a_piece_stands_out_for_exactly_the_configured_ticks) {
    World world(ShortHighlight(5), 1);
    PlaceThreeSegments(world, 1, 0.0f);
    world.TakeEvents();
    TESSERA_CHECK(world.Kill(1));
    const snake::Events born = world.TakeEvents();
    TESSERA_CHECK(born.food_added.size() == 3);
    const uint32_t id = born.food_added[0].id;
    for (int step = 1; step <= 4; ++step) {
        world.Step(kExactStep);
        TESSERA_CHECK(FindFood(world, id)->dropped_by == 2);
        TESSERA_CHECK(world.TakeEvents().food_faded.empty());
    }
    world.Step(kExactStep); // the fifth step after the death
    TESSERA_CHECK(FindFood(world, id)->dropped_by == 0);
    const snake::Events at_the_end = world.TakeEvents();
    TESSERA_CHECK(at_the_end.food_faded.size() == 3 && Contains(at_the_end.food_faded, id));
}

TESSERA_TEST(a_faded_piece_keeps_its_points_and_its_place) {
    World world(ShortHighlight(3), 1);
    PlaceThreeSegments(world, 1, 0.0f);
    world.TakeEvents();
    world.Kill(1);
    const std::vector<Food> before(world.Foods().begin(), world.Foods().end());
    const uint64_t points = world.TotalPoints();
    TESSERA_CHECK(before.size() == 3 && points == 6);
    TESSERA_CHECK(world.TotalPoints() + world.PointsLost() + world.PointsDecayed() == world.PointsSpawned());
    for (int step = 0; step < 3; ++step) {
        world.Step(kExactStep);
    }
    TESSERA_CHECK(world.Foods().size() == before.size());
    for (std::size_t i = 0; i < before.size(); ++i) {
        const Food& after = world.Foods()[i];
        TESSERA_CHECK(after.id == before[i].id && after.value == before[i].value);
        TESSERA_CHECK(after.position.x == before[i].position.x && after.position.z == before[i].position.z);
        TESSERA_CHECK(before[i].dropped_by == 2 && after.dropped_by == 0);
    }
    TESSERA_CHECK(world.TotalPoints() == points);
    TESSERA_CHECK(world.TotalPoints() + world.PointsLost() + world.PointsDecayed() == world.PointsSpawned());
}

TESSERA_TEST(the_fade_is_announced_once) {
    World world(ShortHighlight(4), 1);
    PlaceThreeSegments(world, 1, 0.0f);
    world.TakeEvents();
    world.Kill(1);
    world.TakeEvents();
    std::size_t announced = 0;
    for (int step = 0; step < 30; ++step) {
        world.Step(kExactStep);
        announced += world.TakeEvents().food_faded.size();
    }
    TESSERA_CHECK(announced == 3);
}

TESSERA_TEST(a_piece_that_was_eaten_does_not_fade) {
    World world(ShortHighlight(5), 1);
    PlaceThreeSegments(world, 1, 0.0f);
    world.TakeEvents();
    world.Kill(1);
    const snake::Events born = world.TakeEvents();
    TESSERA_CHECK(born.food_added.size() == 3);
    const uint32_t eaten = born.food_added[2].id; // the piece at -3 m
    // A snake whose head ends on that piece in the next step, and then goes on away from the others.
    world.PlaceSnake(2, Vec2{-3.0f, 1.0f}, -kHalfPi, 0); // its head ends on the piece at -3 m, going along -z
    world.TakeEvents();
    std::vector<uint32_t> removed;
    std::vector<uint32_t> faded;
    for (int step = 0; step < 8; ++step) {
        world.Step(kExactStep);
        const snake::Events events = world.TakeEvents();
        removed.insert(removed.end(), events.food_removed.begin(), events.food_removed.end());
        faded.insert(faded.end(), events.food_faded.begin(), events.food_faded.end());
    }
    TESSERA_CHECK(removed.size() == 1 && removed[0] == eaten);
    TESSERA_CHECK(faded.size() == 2 && !Contains(faded, eaten));
    TESSERA_CHECK(world.FindSnake(2)->score == 2);
}

TESSERA_TEST(a_piece_trimmed_by_the_cap_does_not_fade) {
    Rules rules = ShortHighlight(5);
    rules.food_cap = 2; // the cap takes the oldest piece when the snake dies
    World world(rules, 1);
    PlaceThreeSegments(world, 1, 0.0f);
    world.TakeEvents();
    world.Kill(1);
    const snake::Events born = world.TakeEvents();
    TESSERA_CHECK(born.food_added.size() == 3);
    const uint32_t oldest = born.food_added[0].id;
    std::vector<uint32_t> removed;
    std::vector<uint32_t> faded;
    for (int step = 0; step < 8; ++step) {
        world.Step(kExactStep);
        const snake::Events events = world.TakeEvents();
        removed.insert(removed.end(), events.food_removed.begin(), events.food_removed.end());
        faded.insert(faded.end(), events.food_faded.begin(), events.food_faded.end());
    }
    TESSERA_CHECK(removed.size() == 1 && removed[0] == oldest);
    TESSERA_CHECK(faded.size() == 2 && !Contains(faded, oldest));
    TESSERA_CHECK(world.Foods().size() == 2);
}

TESSERA_TEST(no_highlight_when_the_rules_say_zero_ticks) {
    World world(ShortHighlight(0), 1);
    PlaceThreeSegments(world, 1, 0.0f);
    world.TakeEvents();
    world.Kill(1);
    const snake::Events born = world.TakeEvents();
    TESSERA_CHECK(born.food_added.size() == 3);
    for (const Food& food : born.food_added) {
        TESSERA_CHECK(food.dropped_by == 0);
    }
    for (int step = 0; step < 10; ++step) {
        world.Step(kExactStep);
        TESSERA_CHECK(world.TakeEvents().food_faded.empty());
    }
    for (const Food& food : world.Foods()) {
        TESSERA_CHECK(food.dropped_by == 0);
    }
}

TESSERA_TEST(the_digest_sees_the_highlight) {
    // Three worlds that play the same, except that the third has no highlight at all.
    World a(ShortHighlight(5), 3);
    World b(ShortHighlight(5), 3);
    World plain(ShortHighlight(0), 3);
    for (World* world : {&a, &b, &plain}) {
        PlaceThreeSegments(*world, 1, 0.0f);
        world->Kill(1);
    }
    TESSERA_CHECK(a.Digest() == b.Digest());
    TESSERA_CHECK(a.Digest() != plain.Digest()); // the mark is part of the state
    for (int step = 1; step <= 5; ++step) {
        for (World* world : {&a, &b, &plain}) {
            world->Step(kExactStep);
        }
        TESSERA_CHECK(a.Digest() == b.Digest());
        // The mark is there until the fifth step, and the digest says so; after that the piece is like one
        // that never had a mark.
        TESSERA_CHECK((a.Digest() == plain.Digest()) == (step == 5));
    }
}

TESSERA_TEST(a_marked_piece_is_eaten_like_any_other) {
    World world(ShortHighlight(600), 1);
    PlaceThreeSegments(world, 1, 0.0f);
    world.TakeEvents();
    world.Kill(1);
    const snake::Events born = world.TakeEvents();
    const uint32_t id = born.food_added[2].id;
    TESSERA_CHECK(FindFood(world, id)->dropped_by == 2);
    world.PlaceSnake(2, Vec2{-3.0f, 1.0f}, -kHalfPi, 0); // its head ends on the piece at -3 m, going along -z
    world.TakeEvents();
    world.Step(kExactStep);
    TESSERA_CHECK(world.FindSnake(2)->score == 2); // the value of the piece, as for any piece
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.food_removed.size() == 1 && events.food_removed[0] == id);
    TESSERA_CHECK(FindFood(world, id) == nullptr);
}

TESSERA_TEST(the_digest_sees_when_the_highlight_ends) {
    // Two worlds whose pieces stand out for different times are the same in everything but the time that the
    // mark goes away, and the digest tells them apart.
    World short_mark(ShortHighlight(5), 3);
    World long_mark(ShortHighlight(6), 3);
    for (World* world : {&short_mark, &long_mark}) {
        PlaceThreeSegments(*world, 1, 0.0f);
        world->Kill(1);
    }
    TESSERA_CHECK(short_mark.Digest() != long_mark.Digest());
    short_mark.Step(kExactStep);
    long_mark.Step(kExactStep);
    TESSERA_CHECK(short_mark.Digest() != long_mark.Digest());
}
