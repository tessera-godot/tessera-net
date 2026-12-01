// SPDX-License-Identifier: Apache-2.0
// A dead snake turns into food, the player comes back, and no point is lost on the way.
#include "rules/world.hpp"
#include "test_support.hpp"
#include "world_support.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

using snake::Rules;
using snake::Snake;
using snake::Turn;
using snake::Vec2;
using snake::World;
using snake::test::Distance;
using snake::test::ExactRules;
using snake::test::kExactStep;
using snake::test::kTick;
using snake::test::QuietRules;

namespace {

// What a snake of this score leaves behind when it is killed where it stands: the death and the food.
struct Left {
    snake::Death death;
    std::vector<snake::Food> food;
    std::vector<Vec2> body; // the body it had
};

Left KillOne(const Rules& rules, uint32_t score, uint64_t seed = 1) {
    World world(rules, seed);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, score);
    Left left;
    left.body = world.FindSnake(1)->body;
    world.TakeEvents();
    world.Kill(1);
    const snake::Events events = world.TakeEvents();
    if (!events.died.empty()) {
        left.death = events.died[0];
    }
    left.food = events.food_added;
    return left;
}

uint64_t Sum(const std::vector<snake::Food>& food) {
    uint64_t total = 0;
    for (const snake::Food& piece : food) {
        total += piece.value;
    }
    return total;
}

} // namespace

TESSERA_TEST(a_death_conserves_the_points) {
    int checks = 0;
    int failures = 0;
    for (const uint32_t segments : {1u, 2u, 5u, 21u, 128u}) {
        Rules rules = QuietRules();
        rules.max_segments = segments;
        for (uint32_t score = 0; score <= 400; ++score) {
            const Left left = KillOne(rules, score);
            ++checks;
            if (Sum(left.food) != score || left.death.score != score ||
                left.death.pieces != left.food.size()) {
                ++failures;
            }
        }
    }
    TESSERA_CHECK(failures == 0);
    TESSERA_CHECK(checks == 5 * 401);
}

TESSERA_TEST(death_makes_at_most_one_piece_per_segment) {
    for (const uint32_t segments : {1u, 2u, 5u, 21u}) {
        Rules rules = QuietRules();
        rules.max_segments = segments;
        const Left left = KillOne(rules, 400);
        TESSERA_CHECK(left.food.size() == segments);
        // On different segments: no two pieces on the same point.
        bool distinct = true;
        for (std::size_t i = 0; i < left.food.size(); ++i) {
            for (std::size_t k = i + 1; k < left.food.size(); ++k) {
                distinct = distinct && Distance(left.food[i].position, left.food[k].position) > 0.5f;
            }
        }
        TESSERA_CHECK(distinct);
    }
}

TESSERA_TEST(death_makes_at_most_the_cap) {
    const Left left = KillOne(QuietRules(), 381);
    TESSERA_CHECK(left.body.size() == 128);
    TESSERA_CHECK(left.food.size() == 32);
    TESSERA_CHECK(left.death.pieces == 32);
    TESSERA_CHECK(Sum(left.food) == 381);
}

TESSERA_TEST(pieces_are_worth_at_least_one_and_differ_by_at_most_one) {
    bool fine = true;
    // With one point for each segment a body has more segments than points, and there are fewer pieces than
    // segments.
    for (const uint32_t points_per_segment : {3u, 1u}) {
        Rules rules = QuietRules();
        rules.points_per_segment = points_per_segment;
        for (const uint32_t score : {1u, 2u, 5u, 31u, 32u, 33u, 64u, 100u, 381u, 1000u, 65535u}) {
            const Left left = KillOne(rules, score);
            if (left.food.empty() || Sum(left.food) != score) {
                fine = false;
                continue;
            }
            const auto [smallest, largest] = std::minmax_element(
                left.food.begin(), left.food.end(),
                [](const snake::Food& a, const snake::Food& b) { return a.value < b.value; });
            fine = fine && smallest->value >= 1 && largest->value - smallest->value <= 1;
        }
    }
    TESSERA_CHECK(fine);
}

TESSERA_TEST(a_score_of_zero_makes_no_food) {
    const Left left = KillOne(QuietRules(), 0);
    TESSERA_CHECK(left.food.empty());
    TESSERA_CHECK(left.death.pieces == 0);
}

TESSERA_TEST(a_snake_of_one_segment_makes_one_piece) {
    Rules rules = QuietRules();
    rules.max_segments = 1;
    const Left left = KillOne(rules, 5);
    TESSERA_CHECK(left.body.size() == 1);
    TESSERA_CHECK(left.food.size() == 1);
    if (left.food.size() == 1 && left.body.size() == 1) {
        TESSERA_CHECK(left.food[0].value == 5);
        TESSERA_CHECK(left.food[0].position.x == left.body[0].x && left.food[0].position.z == left.body[0].z);
    }
}

TESSERA_TEST(pieces_sit_on_the_body) {
    // 34 segments and 32 pieces: the piece k sits on segment (k * 34) / 32, so some segments are skipped.
    const Left left = KillOne(QuietRules(), 100);
    TESSERA_CHECK(left.body.size() == 34);
    TESSERA_CHECK(left.food.size() == 32);
    bool on_the_body = left.food.size() == 32;
    for (std::size_t k = 0; k < left.food.size() && on_the_body; ++k) {
        const Vec2& segment = left.body[k * left.body.size() / left.food.size()];
        on_the_body = left.food[k].position.x == segment.x && left.food[k].position.z == segment.z;
    }
    TESSERA_CHECK(on_the_body);
}

TESSERA_TEST(food_dropped_in_a_death_is_not_eaten_in_the_same_tick) {
    // A dies at the border and leaves food on its body. B is within reach of that food (the food is big
    // enough to be reached from where a head is safe from the body), and still does not eat it in the step it
    // was made.
    Rules rules = ExactRules();
    rules.food_radius = 1.0f; // eats from 1.5 m, where a head is only killed within 1.0 m
    World world(rules, 1);
    world.PlaceSnake(1, Vec2{199.5f, 0.0f}, 0.0f, 6);
    world.PlaceSnake(2, Vec2{197.5f, 1.25f}, 0.0f, 0);
    world.TakeEvents();
    world.Step(kExactStep);
    TESSERA_CHECK(world.FindSnake(1) == nullptr);
    TESSERA_CHECK(world.Foods().size() == 3);
    TESSERA_CHECK(world.FindSnake(2) != nullptr && world.FindSnake(2)->score == 0);
    world.Step(kExactStep);
    TESSERA_CHECK(world.FindSnake(2) != nullptr && world.FindSnake(2)->score > 0);
}

TESSERA_TEST(respawn_comes_after_the_delay_with_the_spawn_score) {
    Rules rules = QuietRules();
    rules.spawn_score = 3;
    World world(rules, 2);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 50);
    world.Kill(1);
    for (uint32_t i = 0; i + 1 < rules.respawn_ticks; ++i) {
        world.Step(kTick);
        TESSERA_CHECK(world.IsWaiting(1));
    }
    TESSERA_CHECK(world.FindSnake(1) == nullptr);
    world.TakeEvents();
    world.Step(kTick);
    const Snake* snake = world.FindSnake(1);
    TESSERA_CHECK(snake != nullptr && snake->score == 3 && snake->body.size() == 2);
    TESSERA_CHECK(!world.IsWaiting(1));
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.born.size() == 1);
}

TESSERA_TEST(respawn_is_a_new_snake_in_another_place) {
    int same_place = 0;
    int not_small = 0;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        const Rules rules = QuietRules();
        World world(rules, seed);
        world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 60);
        world.Kill(1);
        for (uint32_t i = 0; i < rules.respawn_ticks; ++i) {
            world.Step(kTick);
        }
        const Snake* snake = world.FindSnake(1);
        if (snake == nullptr) {
            ++same_place;
            continue;
        }
        same_place += Distance(snake->head, Vec2{0.0f, 0.0f}) < 1.0f ? 1 : 0;
        not_small += (snake->body.size() != 1 || snake->score != 0) ? 1 : 0;
    }
    TESSERA_CHECK(same_place == 0);
    TESSERA_CHECK(not_small == 0);
}

TESSERA_TEST(leaving_drops_the_food_like_dying) {
    World left_world(QuietRules(), 3);
    left_world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 60);
    left_world.TakeEvents();
    TESSERA_CHECK(left_world.RemovePlayer(1));
    const snake::Events events = left_world.TakeEvents();
    TESSERA_CHECK(events.died.size() == 1);
    if (events.died.size() == 1) {
        TESSERA_CHECK(events.died[0].cause == snake::DeathCause::Disconnected);
        TESSERA_CHECK(events.died[0].score == 60);
        TESSERA_CHECK(events.died[0].pieces == events.food_added.size());
    }
    TESSERA_CHECK(Sum(events.food_added) == 60);
    TESSERA_CHECK(left_world.Players().empty());
    TESSERA_CHECK(!left_world.IsWaiting(1));
    // A player that left does not come back by itself.
    for (uint32_t i = 0; i < 200; ++i) {
        left_world.Step(kTick);
    }
    TESSERA_CHECK(left_world.SnakeCount() == 0);
    // The same snake killed instead of leaving drops the same food.
    const Left killed = KillOne(QuietRules(), 60, 3);
    TESSERA_CHECK(killed.food.size() == events.food_added.size());
    TESSERA_CHECK(!left_world.RemovePlayer(1));
}

TESSERA_TEST(leaving_while_waiting_drops_nothing) {
    World world(QuietRules(), 4);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 60);
    world.Kill(1);
    world.TakeEvents();
    TESSERA_CHECK(world.RemovePlayer(1));
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.died.empty() && events.food_added.empty());
    TESSERA_CHECK(world.Players().empty());
}

TESSERA_TEST(total_points_stay_accounted_for_in_a_long_run) {
    Rules rules = QuietRules();
    rules.food_target = 200;
    World world(rules, 5);
    std::vector<snake::Rng> minds;
    for (snake::PlayerId player = 1; player <= 16; ++player) {
        world.AddPlayer(player);
        minds.emplace_back(player);
    }
    int deaths = 0;
    int steps_with_food_eaten = 0;
    bool balanced = true;
    for (int tick = 0; tick < 1500; ++tick) {
        for (snake::PlayerId player = 1; player <= 16; ++player) {
            snake::Rng& mind = minds[player - 1];
            const uint32_t pick = mind.Below(12);
            world.SetTurn(player, pick == 0 ? Turn::Left : (pick == 1 ? Turn::Right : Turn::Straight));
        }
        world.Step(kTick);
        const snake::Events events = world.TakeEvents();
        deaths += static_cast<int>(events.died.size());
        steps_with_food_eaten += events.food_removed.empty() ? 0 : 1;
        balanced = balanced &&
                   world.TotalPoints() + world.PointsLost() + world.PointsDecayed() == world.PointsSpawned();
    }
    TESSERA_CHECK(balanced);
    TESSERA_CHECK(deaths > 0);
    TESSERA_CHECK(steps_with_food_eaten > 0);
}
