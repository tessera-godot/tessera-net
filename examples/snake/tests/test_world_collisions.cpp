// SPDX-License-Identifier: Apache-2.0
// Where a snake dies: at the border, on the body of another snake, and head on.
#include "rules/world.hpp"
#include "test_support.hpp"
#include "world_support.hpp"

#include <algorithm>
#include <cstdint>
#include <numbers>
#include <optional>

using snake::DeathCause;
using snake::Rules;
using snake::Turn;
using snake::Vec2;
using snake::World;
using snake::test::ExactRules;
using snake::test::kExactStep;
using snake::test::kTick;
using snake::test::QuietRules;

namespace {

constexpr float kHalfPi = std::numbers::pi_v<float> / 2.0f;

// The death of the player that was reported since the last call, if there was one.
std::optional<snake::Death> TakeDeath(World& world, snake::PlayerId player) {
    for (const snake::Death& death : world.TakeEvents().died) {
        if (death.owner == player) {
            return death;
        }
    }
    return std::nullopt;
}

bool Alive(const World& world, snake::PlayerId player) {
    return world.FindSnake(player) != nullptr;
}

} // namespace

TESSERA_TEST(head_beyond_the_border_dies) {
    // The border is strict, and it is the edge of the head that counts (a radius of 0.5 m): a head whose edge
    // is exactly on the wall is still inside.
    World world(ExactRules(), 1);
    world.PlaceSnake(1, Vec2{198.5f, 0.0f}, 0.0f, 0);
    world.Step(kExactStep);
    TESSERA_CHECK(Alive(world, 1) && world.FindSnake(1)->head.x == 199.5f);
    world.Step(kExactStep);
    TESSERA_CHECK(!Alive(world, 1));
    const auto death = TakeDeath(world, 1);
    TESSERA_CHECK(death.has_value() && death->cause == DeathCause::Border);
    // The same on the other axis: a head that keeps z = 199.5 lives, one at z = 199.5625 does not.
    World sideways(ExactRules(), 1);
    sideways.PlaceSnake(1, Vec2{-100.0f, 199.5f}, 0.0f, 0);
    sideways.PlaceSnake(2, Vec2{100.0f, 199.5625f}, 0.0f, 0);
    sideways.Step(kExactStep);
    TESSERA_CHECK(Alive(sideways, 1));
    TESSERA_CHECK(!Alive(sideways, 2));
}

TESSERA_TEST(head_hitting_another_body_dies_and_the_other_lives) {
    World world(QuietRules(), 2);
    // B is a long snake that goes along z, with its body across the way of A.
    world.PlaceSnake(2, Vec2{3.0f, -4.0f}, -kHalfPi, 60);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
    world.TakeEvents();
    std::optional<snake::Death> death;
    for (int i = 0; i < 30 && !death; ++i) {
        world.Step(kTick);
        death = TakeDeath(world, 1);
    }
    TESSERA_CHECK(death.has_value() && death->cause == DeathCause::Body);
    TESSERA_CHECK(!Alive(world, 1));
    TESSERA_CHECK(Alive(world, 2));
}

TESSERA_TEST(own_body_never_kills) {
    // A long snake in a tight circle runs over its own body again and again, and lives.
    World world(QuietRules(), 3);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 90);
    world.TakeEvents();
    for (int i = 0; i < 300; ++i) {
        world.SetTurn(1, Turn::Right);
        world.Step(kTick);
    }
    TESSERA_CHECK(Alive(world, 1));
    TESSERA_CHECK(world.TakeEvents().died.empty());
}

TESSERA_TEST(head_on_kills_both) {
    World world(QuietRules(), 4);
    world.PlaceSnake(1, Vec2{-0.75f, 0.0f}, 0.0f, 0);
    world.PlaceSnake(2, Vec2{0.75f, 0.0f}, std::numbers::pi_v<float>, 0);
    world.TakeEvents();
    for (int i = 0; i < 5; ++i) {
        world.Step(kTick);
    }
    TESSERA_CHECK(!Alive(world, 1) && !Alive(world, 2));
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.died.size() == 2);
    for (const snake::Death& death : events.died) {
        TESSERA_CHECK(death.cause == DeathCause::HeadOn);
    }
}

TESSERA_TEST(head_on_distance_is_strict) {
    // Side by side, a meter apart: exactly the distance that kills is not enough to kill.
    World apart(ExactRules(), 5);
    apart.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
    apart.PlaceSnake(2, Vec2{0.0f, 1.0f}, 0.0f, 0);
    apart.Step(kExactStep);
    TESSERA_CHECK(Alive(apart, 1) && Alive(apart, 2));
    World closer(ExactRules(), 5);
    closer.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
    closer.PlaceSnake(2, Vec2{0.0f, 0.9375f}, 0.0f, 0);
    closer.TakeEvents();
    closer.Step(kExactStep);
    TESSERA_CHECK(!Alive(closer, 1) && !Alive(closer, 2));
    const snake::Events events = closer.TakeEvents();
    TESSERA_CHECK(events.died.size() == 2);
    for (const snake::Death& death : events.died) {
        TESSERA_CHECK(death.cause == DeathCause::HeadOn);
    }
}

TESSERA_TEST(body_hit_distance_is_strict) {
    // B is ahead of A on the same line. After a step A is at (1, 0) and the segment of B at (2, 0) for B at
    // (2, 0), or at (1.9375, 0) for B at (1.9375, 0).
    World exactly(ExactRules(), 6);
    exactly.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
    exactly.PlaceSnake(2, Vec2{2.0f, 0.0f}, 0.0f, 0);
    exactly.Step(kExactStep);
    TESSERA_CHECK(Alive(exactly, 1));
    TESSERA_CHECK(exactly.FindSnake(1)->head.x == 1.0f);
    TESSERA_CHECK(exactly.FindSnake(2) != nullptr && exactly.FindSnake(2)->body[0].x == 2.0f);
    World inside(ExactRules(), 6);
    inside.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
    inside.PlaceSnake(2, Vec2{1.9375f, 0.0f}, 0.0f, 0);
    inside.TakeEvents();
    inside.Step(kExactStep);
    TESSERA_CHECK(!Alive(inside, 1) && Alive(inside, 2));
    const auto death = TakeDeath(inside, 1);
    TESSERA_CHECK(death.has_value() && death->cause == DeathCause::Body);
}

TESSERA_TEST(two_snakes_that_hit_each_others_bodies_both_die) {
    // After the step each head is within a meter of the segment next to the head of the other, and the heads
    // are more than a meter apart, so neither of them is a head on.
    World world(ExactRules(), 7);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
    world.PlaceSnake(2, Vec2{0.125f, -0.125f}, kHalfPi, 0);
    world.TakeEvents();
    world.Step(kExactStep);
    TESSERA_CHECK(!Alive(world, 1) && !Alive(world, 2));
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.died.size() == 2);
    for (const snake::Death& death : events.died) {
        TESSERA_CHECK(death.cause == DeathCause::Body);
    }
}

TESSERA_TEST(a_snake_of_one_segment_can_be_hit) {
    World world(ExactRules(), 8);
    world.PlaceSnake(2, Vec2{5.0f, 3.0f}, kHalfPi, 0);
    world.PlaceSnake(1, Vec2{4.0f, 2.5f}, 0.0f, 0);
    world.TakeEvents();
    world.Step(kExactStep);
    TESSERA_CHECK(world.FindSnake(2) != nullptr && world.FindSnake(2)->body.size() == 1);
    TESSERA_CHECK(!Alive(world, 1) && Alive(world, 2));
    const auto death = TakeDeath(world, 1);
    TESSERA_CHECK(death.has_value() && death->cause == DeathCause::Body);
}

TESSERA_TEST(the_body_has_no_hole_between_two_segments) {
    // This is about the body, not about how fast a head goes: with the exact rules a snake moves exactly one
    // spacing a step, so after the step the segments of B are on the same marks as before, a meter apart. A
    // head that sits at any height from one mark to the next, the middle between two segments included, is
    // within a meter of a segment and dies. (A head that goes through a body at the speed of the real game,
    // step by step, is `head_hitting_another_body_dies_and_the_other_lives`.)
    int survived = 0;
    for (int i = 0; i <= 16; ++i) {
        World world(ExactRules(), 9);
        world.PlaceSnake(2, Vec2{0.0f, 10.0f}, kHalfPi, 60);
        world.PlaceSnake(1, Vec2{-1.0f, 5.0f + 0.0625f * static_cast<float>(i)}, 0.0f, 0);
        world.TakeEvents();
        world.Step(kExactStep);
        const auto death = TakeDeath(world, 1);
        if (!death || death->cause != DeathCause::Body) {
            ++survived;
        }
    }
    TESSERA_CHECK(survived == 0);
}

TESSERA_TEST(a_dead_snake_no_longer_collides) {
    const auto run = [](bool kill_the_body) {
        World world(QuietRules(), 10);
        world.PlaceSnake(2, Vec2{0.0f, 10.0f}, kHalfPi, 60);
        world.PlaceSnake(1, Vec2{-3.0f, -4.0f}, 0.0f, 0);
        world.TakeEvents();
        if (kill_the_body) {
            TESSERA_CHECK(world.Kill(2));
        }
        for (int step = 0; step < 40; ++step) {
            world.Step(kTick);
        }
        return Alive(world, 1);
    };
    TESSERA_CHECK(!run(false)); // with the body in the way the head dies...
    TESSERA_CHECK(run(true));   // ...and without it, it does not
}

TESSERA_TEST(the_death_event_has_the_cause_and_the_score) {
    World world(ExactRules(), 11);
    world.PlaceSnake(1, Vec2{199.5f, 0.0f}, 0.0f, 12);
    world.PlaceSnake(2, Vec2{0.0f, 0.0f}, 0.0f, 5);
    world.TakeEvents();
    world.Step(kExactStep); // 1 is at 200.5 now: out
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.died.size() == 1);
    if (events.died.size() == 1) {
        TESSERA_CHECK(events.died[0].owner == 1);
        TESSERA_CHECK(events.died[0].cause == DeathCause::Border);
        TESSERA_CHECK(events.died[0].score == 12);
    }
    TESSERA_CHECK(world.IsWaiting(1));
    TESSERA_CHECK(!world.Kill(1)); // nothing to kill while it waits
    TESSERA_CHECK(!world.Kill(99));
    TESSERA_CHECK(world.Kill(2));
    const snake::Events killed = world.TakeEvents();
    TESSERA_CHECK(killed.died.size() == 1);
    if (killed.died.size() == 1) {
        TESSERA_CHECK(killed.died[0].owner == 2 && killed.died[0].cause == DeathCause::Killed);
        TESSERA_CHECK(killed.died[0].score == 5);
    }
}

TESSERA_TEST(a_head_put_beyond_the_border_dies_in_the_next_step) {
    World world(ExactRules(), 12);
    TESSERA_CHECK(!world.Teleport(1, Vec2{0.0f, 0.0f})); // nobody to move
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 3);
    world.TakeEvents();
    TESSERA_CHECK(world.Teleport(1, Vec2{250.0f, 0.0f}));
    TESSERA_CHECK(Alive(world, 1)); // nothing happens until the step
    world.Step(kExactStep);
    TESSERA_CHECK(!Alive(world, 1));
    const auto death = TakeDeath(world, 1);
    TESSERA_CHECK(death.has_value() && death->cause == DeathCause::Border && death->score == 3);
}
