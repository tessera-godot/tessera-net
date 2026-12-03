// SPDX-License-Identifier: Apache-2.0
// What changes in the world when a snake grows: where it dies, from how far it eats, where the wall is for
// its head and how far from the others a new snake appears. The numbers are exact in binary: a snake that
// looks along +x moves 1.0 m in a step, a score of 0 is a radius of 0.5 m and a score of 1024 is one of 2.0
// m.
#include "rules/world.hpp"
#include "test_support.hpp"
#include "world_support.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>

using snake::DeathCause;
using snake::Rules;
using snake::Vec2;
using snake::World;
using snake::test::Distance;
using snake::test::ExactRules;
using snake::test::kExactStep;

namespace {

constexpr uint32_t kThin = 0;    // a radius of 0.5 m
constexpr uint32_t kWide = 1024; // a radius of 2.0 m
constexpr float kHalfPi = std::numbers::pi_v<float> / 2.0f;

Rules GrowingRules() {
    Rules rules = ExactRules();
    rules.max_radius_scale = 4.0f;
    rules.radius_full_score = 1024;
    return rules;
}

bool Alive(const World& world, snake::PlayerId player) {
    return world.FindSnake(player) != nullptr;
}

std::optional<snake::Death> TakeDeath(World& world, snake::PlayerId player) {
    for (const snake::Death& death : world.TakeEvents().died) {
        if (death.owner == player) {
            return death;
        }
    }
    return std::nullopt;
}

// One step with the head of `walker` going along +x so that it ends at (0, side), and the snake `still` (also
// going along +x) ending with its head at (1, 0) and its first segment at (0, 0). Returns the world after the
// step.
World SideBySide(uint32_t walker_score, uint32_t still_score, float side) {
    World world(GrowingRules(), 1);
    world.PlaceSnake(1, Vec2{-1.0f, side}, 0.0f, walker_score);
    world.PlaceSnake(2, Vec2{0.0f, 0.0f}, 0.0f, still_score);
    world.TakeEvents();
    world.Step(kExactStep);
    return world;
}

// Two snakes that go along +x side by side, the heads `gap` meters apart in z when the step ends (and in x,
// level).
World HeadsAbreast(uint32_t score_a, uint32_t score_b, float gap) {
    World world(GrowingRules(), 1);
    world.PlaceSnake(1, Vec2{1.0f, gap}, 0.0f, score_a);
    world.PlaceSnake(2, Vec2{1.0f, 0.0f}, 0.0f, score_b);
    world.TakeEvents();
    world.Step(kExactStep);
    return world;
}

} // namespace

TESSERA_TEST(a_wide_head_dies_further_from_a_body) {
    // The head of the walker ends 2.4 m from the first segment of the other snake: too near for a wide head
    // (2.5 m), and nowhere near for a thin one (1 m).
    World wide = SideBySide(kWide, kThin, 2.4f);
    TESSERA_CHECK(!Alive(wide, 1) && Alive(wide, 2));
    const auto death = TakeDeath(wide, 1);
    TESSERA_CHECK(death.has_value() && death->cause == DeathCause::Body);
    World thin = SideBySide(kThin, kThin, 2.4f);
    TESSERA_CHECK(Alive(thin, 1) && Alive(thin, 2));
}

TESSERA_TEST(a_thin_head_dies_at_the_edge_of_a_wide_body) {
    // The other way round: the walker is thin and the snake it meets is wide. 2.4 m from the first segment is
    // inside the 2.0 m of the segment and the 0.5 m of the head; 2.6 m is outside.
    World near_edge = SideBySide(kThin, kWide, 2.4f);
    TESSERA_CHECK(!Alive(near_edge, 1) && Alive(near_edge, 2));
    const auto death = TakeDeath(near_edge, 1);
    TESSERA_CHECK(death.has_value() && death->cause == DeathCause::Body);
    World far_edge = SideBySide(kThin, kWide, 2.6f);
    TESSERA_CHECK(Alive(far_edge, 1) && Alive(far_edge, 2));
}

TESSERA_TEST(the_distance_that_kills_is_still_strict_with_wide_snakes) {
    // Exactly the distance that kills (2.5 m) is not enough; a little less is.
    World exact = SideBySide(kWide, kThin, 2.5f);
    TESSERA_CHECK(Alive(exact, 1) && Alive(exact, 2));
    World closer = SideBySide(kWide, kThin, 2.4375f);
    TESSERA_CHECK(!Alive(closer, 1) && Alive(closer, 2));
    World exact_thin_head = SideBySide(kThin, kWide, 2.5f);
    TESSERA_CHECK(Alive(exact_thin_head, 1) && Alive(exact_thin_head, 2));
}

TESSERA_TEST(head_on_uses_both_radii) {
    // Two wide heads side by side die together when they end less than 4 m apart, and not at 4.1 m.
    World both_wide = HeadsAbreast(kWide, kWide, 3.9f);
    TESSERA_CHECK(!Alive(both_wide, 1) && !Alive(both_wide, 2));
    const snake::Events events = both_wide.TakeEvents();
    TESSERA_CHECK(events.died.size() == 2);
    for (const snake::Death& death : events.died) {
        TESSERA_CHECK(death.cause == DeathCause::HeadOn);
    }
    World far_wide = HeadsAbreast(kWide, kWide, 4.1f);
    TESSERA_CHECK(Alive(far_wide, 1) && Alive(far_wide, 2));
    // A wide head and a thin one: 2.5 m is the limit, in either order.
    for (const auto& [score_a, score_b] : {std::pair{kWide, kThin}, std::pair{kThin, kWide}}) {
        World near_heads = HeadsAbreast(score_a, score_b, 2.4f);
        TESSERA_CHECK(!Alive(near_heads, 1) && !Alive(near_heads, 2));
        World far_heads = HeadsAbreast(score_a, score_b, 2.6f);
        TESSERA_CHECK(Alive(far_heads, 1) && Alive(far_heads, 2));
    }
}

TESSERA_TEST(a_wide_head_eats_from_further_away) {
    // A piece 2.2 m from where the head ends: a wide head reaches 2.25 m, a thin one 0.75 m.
    for (const uint32_t score : {kThin, kWide}) {
        World world(GrowingRules(), 1);
        world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, score);
        world.AddFood(Vec2{1.0f, 2.2f}, 1);
        world.TakeEvents();
        world.Step(kExactStep);
        const bool ate = world.FindSnake(1)->score == score + 1;
        TESSERA_CHECK(ate == (score == kWide));
    }
    // Exactly the reach eats ("this close or closer"), a hair beyond it does not.
    World exact(GrowingRules(), 1);
    exact.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, kWide);
    exact.AddFood(Vec2{1.0f, 2.25f}, 1);
    exact.Step(kExactStep);
    TESSERA_CHECK(exact.FindSnake(1)->score == kWide + 1);
    World beyond(GrowingRules(), 1);
    beyond.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, kWide);
    beyond.AddFood(Vec2{1.0f, 2.3125f}, 1);
    beyond.Step(kExactStep);
    TESSERA_CHECK(beyond.FindSnake(1)->score == kWide);
}

TESSERA_TEST(the_border_kills_when_the_edge_of_the_head_crosses_it) {
    // A wide head (2.0 m) dies when its center is further than 198 m from the middle, and it is strict.
    World inside(GrowingRules(), 1);
    inside.PlaceSnake(1, Vec2{196.9f, 0.0f}, 0.0f, kWide); // ends at 197.9: the edge is at 199.9
    inside.Step(kExactStep);
    TESSERA_CHECK(Alive(inside, 1));
    World outside(GrowingRules(), 1);
    outside.PlaceSnake(1, Vec2{197.1f, 0.0f}, 0.0f, kWide); // ends at 198.1: the edge is at 200.1
    outside.TakeEvents();
    outside.Step(kExactStep);
    TESSERA_CHECK(!Alive(outside, 1));
    const auto death = TakeDeath(outside, 1);
    TESSERA_CHECK(death.has_value() && death->cause == DeathCause::Border);
    World exact(GrowingRules(), 1);
    exact.PlaceSnake(1, Vec2{197.0f, 0.0f}, 0.0f, kWide); // ends at 198: the edge is exactly on the wall
    exact.Step(kExactStep);
    TESSERA_CHECK(Alive(exact, 1));
    // The same on the other axis, going along z, with a thin head: the limit is 199.5 m.
    World thin_in(GrowingRules(), 1);
    thin_in.PlaceSnake(1, Vec2{0.0f, 198.5f}, kHalfPi, kThin);
    thin_in.Step(kExactStep);
    TESSERA_CHECK(Alive(thin_in, 1));
    World thin_out(GrowingRules(), 1);
    thin_out.PlaceSnake(1, Vec2{0.0f, 198.5625f}, kHalfPi, kThin);
    thin_out.Step(kExactStep);
    TESSERA_CHECK(!Alive(thin_out, 1));
}

TESSERA_TEST(the_body_has_no_hole_when_snakes_are_wide) {
    // A head that comes at a long body from the side, at every place along it, dies before it reaches the
    // line of the body: with a wide head and a thin body, and with a thin head and a wide body. (A body of 60
    // points is 20 m long, and a body of 1024 points 127 m.)
    struct Case {
        uint32_t walker_score;
        uint32_t body_score;
        float first_x;
    };
    for (const Case& test : {Case{kThin, kWide, -100.0f}, Case{kWide, 60u, -15.0f}}) {
        const uint32_t walker_score = test.walker_score;
        const uint32_t body_score = test.body_score;
        int escaped = 0;
        for (float x = test.first_x; x <= -2.0f; x += 0.25f) {
            World world(GrowingRules(), 1);
            world.PlaceSnake(2, Vec2{0.0f, 0.0f}, 0.0f, body_score);
            // The walker goes down along -z from 8 m to the side of the body (the sine of the heading is
            // exactly -1, and the cosine is about -4e-8, which is far less than the margin of 0.1 m).
            world.PlaceSnake(1, Vec2{x, 8.0f}, -kHalfPi, walker_score);
            for (int step = 0; step < 12 && Alive(world, 1); ++step) {
                world.Step(kExactStep);
            }
            escaped += Alive(world, 1);
        }
        TESSERA_CHECK(escaped == 0);
    }
}

TESSERA_TEST(the_spacing_stays_the_same_when_the_snake_gets_wide) {
    const std::size_t length = 40; // steps along a straight line
    std::size_t trail_thin = 0;
    std::size_t trail_wide = 0;
    for (const uint32_t score : {kThin, kWide}) {
        World world(GrowingRules(), 1);
        world.PlaceSnake(1, Vec2{-100.0f, 0.0f}, 0.0f, score);
        for (std::size_t i = 0; i < length; ++i) {
            world.Step(kExactStep);
        }
        const snake::Snake* snake = world.FindSnake(1);
        TESSERA_CHECK(snake != nullptr);
        TESSERA_CHECK(std::fabs(Distance(snake->head, snake->body.front()) - 1.0f) < 1e-3f);
        for (std::size_t i = 1; i < snake->body.size(); ++i) {
            TESSERA_CHECK(std::fabs(Distance(snake->body[i - 1], snake->body[i]) - 1.0f) < 1e-3f);
        }
        (score == kThin ? trail_thin : trail_wide) = snake->trail.size();
    }
    // The trail that the body is laid along is as long for a wide snake as for a thin one.
    TESSERA_CHECK(trail_thin == trail_wide);
}

TESSERA_TEST(a_new_snake_appears_clear_of_the_edge_of_a_wide_body) {
    Rules rules = GrowingRules();
    rules.half_size = 60.0f;
    int too_close = 0;
    int tried = 0;
    for (uint64_t seed = 1; seed <= 80; ++seed) {
        World world(rules, seed);
        world.PlaceSnake(100, Vec2{0.0f, 0.0f}, 0.0f, kWide);
        world.AddPlayer(1);
        world.Step(kExactStep);
        const snake::Snake* wide = world.FindSnake(100);
        const snake::Snake* born = world.FindSnake(1);
        TESSERA_CHECK(wide != nullptr && born != nullptr);
        // From the middle of the new head to the edge of the head and the segments of the wide snake. Both
        // moved 1 m in the step that made the new snake, so what was 8 m clear is at least 6 m clear.
        float nearest = Distance(born->head, wide->head) - 2.0f;
        for (const Vec2& segment : wide->body) {
            nearest = std::min(nearest, Distance(born->head, segment) - 2.0f);
        }
        ++tried;
        too_close += nearest < rules.spawn_clearance - 2.0f - 1e-3f;
    }
    TESSERA_CHECK(tried == 80);
    TESSERA_CHECK(too_close == 0);
}

TESSERA_TEST(with_a_scale_of_one_nothing_grows) {
    // With a maximum of one the radius is the base one for every score: the world plays the same whatever the
    // score that would have been needed to be at full size, and heads that are 1.0 m apart do not kill.
    Rules flat = ExactRules();
    flat.max_radius_scale = 1.0f;
    Rules flat_other = flat;
    flat_other.radius_full_score = 7;
    World a(flat, 5);
    World b(flat_other, 5);
    for (World* world : {&a, &b}) {
        world->PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, kWide);
        world->PlaceSnake(2, Vec2{0.0f, 1.0f}, 0.0f, kWide); // exactly the distance that kills: nobody dies
        world->PlaceSnake(3, Vec2{-40.0f, 30.0f}, 0.0f, 60);
        world->AddFood(Vec2{1.0f, 1.0f}, 3);
    }
    for (int i = 0; i < 60; ++i) {
        for (World* world : {&a, &b}) {
            world->SetTurn(3, i % 20 < 10 ? snake::Turn::Left : snake::Turn::Right);
            world->Step(kExactStep);
        }
        TESSERA_CHECK(a.Digest() == b.Digest());
    }
    TESSERA_CHECK(a.FindSnake(1) != nullptr && a.FindSnake(2) != nullptr);
    TESSERA_CHECK(a.FindSnake(1)->score == kWide + 3 || a.FindSnake(2)->score == kWide + 3);
}

TESSERA_TEST(a_new_snake_appears_clear_of_the_edge_of_a_wide_head) {
    // The head can be wider than the segments, so the clearance is counted from its own edge: here the head
    // of a snake of 1024 points has a radius of 8 m, and its segments of 2 m.
    Rules rules = GrowingRules();
    rules.head_radius = 2.0f;
    rules.half_size = 60.0f;
    int too_close = 0;
    for (uint64_t seed = 1; seed <= 80; ++seed) {
        World world(rules, seed);
        world.PlaceSnake(100, Vec2{0.0f, 0.0f}, 0.0f, kWide);
        world.AddPlayer(1);
        world.Step(kExactStep);
        const snake::Snake* wide = world.FindSnake(100);
        const snake::Snake* born = world.FindSnake(1);
        TESSERA_CHECK(wide != nullptr && born != nullptr);
        // Both moved 1 m in the step, so what was 8 m clear is at least 6 m clear.
        const float edge = Distance(born->head, wide->head) - rules.HeadRadiusFor(kWide);
        too_close += edge < rules.spawn_clearance - 2.0f - 1e-3f;
    }
    TESSERA_CHECK(too_close == 0);
}
