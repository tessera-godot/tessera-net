// SPDX-License-Identifier: Apache-2.0
// Players that join, snakes that spawn, move, turn and carry their body.
#include "rules/world.hpp"
#include "test_support.hpp"
#include "world_support.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <vector>

using snake::Rules;
using snake::Snake;
using snake::Turn;
using snake::Vec2;
using snake::World;
using snake::test::Distance;
using snake::test::kTick;
using snake::test::QuietRules;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

bool Near(float a, float b, float tolerance) {
    return std::fabs(a - b) <= tolerance;
}

} // namespace

TESSERA_TEST(add_player_waits_and_spawns_on_the_next_step) {
    World world(QuietRules(), 1);
    TESSERA_CHECK(world.AddPlayer(3));
    TESSERA_CHECK(world.IsWaiting(3));
    TESSERA_CHECK(world.FindSnake(3) == nullptr);
    world.Step(kTick);
    TESSERA_CHECK(!world.IsWaiting(3));
    TESSERA_CHECK(world.FindSnake(3) != nullptr);
    TESSERA_CHECK(world.SnakeCount() == 1);
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.born.size() == 1 && !events.born.empty() && events.born[0] == 3);
}

TESSERA_TEST(add_player_twice_or_above_the_limit_is_refused) {
    World world(QuietRules(), 1);
    TESSERA_CHECK(world.AddPlayer(snake::kMaxPlayerId));
    TESSERA_CHECK(!world.AddPlayer(snake::kMaxPlayerId + 1));
    TESSERA_CHECK(!world.AddPlayer(snake::kMaxPlayerId));
    TESSERA_CHECK(world.AddPlayer(0));
    TESSERA_CHECK(!world.AddPlayer(0));
    world.Step(kTick);
    TESSERA_CHECK(!world.AddPlayer(0)); // refused with a snake too
    TESSERA_CHECK(world.Players().size() == 2);
}

TESSERA_TEST(spawn_is_inside_the_margins) {
    const Rules rules = QuietRules();
    World world(rules, 11);
    for (snake::PlayerId player = 0; player < 100; ++player) {
        world.AddPlayer(player);
    }
    world.Step(0.0);
    TESSERA_CHECK(world.SnakeCount() == 100);
    const float limit = rules.half_size - rules.spawn_margin;
    bool inside = true;
    for (const snake::PlayerId player : world.Players()) {
        const Snake* snake = world.FindSnake(player);
        if (snake == nullptr) {
            inside = false;
            continue;
        }
        inside = inside && std::fabs(snake->head.x) <= limit && std::fabs(snake->head.z) <= limit;
        // The body lies straight behind the head, and a new body is short.
        for (const Vec2& segment : snake->body) {
            inside = inside && std::fabs(segment.x) <= limit + rules.spacing + 1e-3f &&
                     std::fabs(segment.z) <= limit + rules.spacing + 1e-3f;
        }
    }
    TESSERA_CHECK(inside);
}

TESSERA_TEST(spawn_keeps_its_distance_from_other_snakes) {
    const Rules rules = QuietRules();
    World world(rules, 12);
    // 81 snakes on a grid, 40 m apart: about a ninth of the ground is too close for a new one.
    snake::PlayerId next = 1000;
    for (int i = 0; i < 9; ++i) {
        for (int j = 0; j < 9; ++j) {
            world.PlaceSnake(
                next++,
                Vec2{-160.0f + 40.0f * static_cast<float>(i), -160.0f + 40.0f * static_cast<float>(j)}, 0.0f,
                0);
        }
    }
    int too_close = 0;
    for (snake::PlayerId player = 0; player < 60; ++player) {
        world.AddPlayer(player);
        world.Step(0.0);
        const Snake* snake = world.FindSnake(player);
        TESSERA_CHECK(snake != nullptr);
        if (snake == nullptr) {
            continue;
        }
        // Everything but the new snake itself.
        float smallest = 1.0e9f;
        for (const snake::PlayerId other : world.Players()) {
            const Snake* found = world.FindSnake(other);
            if (other == player || found == nullptr) {
                continue;
            }
            smallest = std::min(smallest, Distance(snake->head, found->head));
            for (const Vec2& segment : found->body) {
                smallest = std::min(smallest, Distance(snake->head, segment));
            }
        }
        too_close += smallest < rules.spawn_clearance ? 1 : 0;
    }
    TESSERA_CHECK(too_close == 0);
}

TESSERA_TEST(spawn_with_a_score_has_the_matching_body) {
    Rules rules = QuietRules();
    rules.spawn_score = 60;
    World world(rules, 14);
    world.AddPlayer(1);
    world.Step(0.0);
    const Snake* snake = world.FindSnake(1);
    TESSERA_CHECK(snake != nullptr);
    if (snake != nullptr) {
        TESSERA_CHECK(snake->score == 60);
        TESSERA_CHECK(snake->body.size() == 21);
    }
}

TESSERA_TEST(first_step_after_joining_spawns_and_moves_in_the_same_step) {
    World world(QuietRules(), 15);
    world.AddPlayer(7);
    world.Step(kTick);
    TESSERA_CHECK(world.TickCount() == 1);
    const Snake* snake = world.FindSnake(7);
    TESSERA_CHECK(snake != nullptr);
    if (snake != nullptr && !snake->body.empty()) {
        TESSERA_CHECK(Near(Distance(snake->head, snake->body[0]), 1.0f, 1e-4f));
        const float direction =
            std::atan2(snake->head.z - snake->body[0].z, snake->head.x - snake->body[0].x);
        float difference = std::fabs(direction - snake->heading);
        difference = std::min(difference, 2.0f * kPi - difference);
        TESSERA_CHECK(difference < 1e-3f);
    } else {
        TESSERA_CHECK(false);
    }
    TESSERA_CHECK(world.TakeEvents().born.size() == 1);
}

TESSERA_TEST(straight_ahead_moves_speed_times_dt) {
    World world(QuietRules(), 16);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
    world.Step(kTick);
    const Snake* snake = world.FindSnake(1);
    TESSERA_CHECK(snake != nullptr);
    if (snake != nullptr) {
        TESSERA_CHECK(Near(snake->head.x, 0.2f, 1e-5f));
        TESSERA_CHECK(snake->head.z == 0.0f);
    }
}

TESSERA_TEST(turning_changes_the_heading_by_turn_rate_times_dt) {
    World world(QuietRules(), 17);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
    world.PlaceSnake(2, Vec2{0.0f, 50.0f}, 0.0f, 0);
    for (int i = 0; i < 10; ++i) {
        world.SetTurn(1, Turn::Left);
        world.SetTurn(2, Turn::Right);
        world.Step(kTick);
        const Snake* left = world.FindSnake(1);
        const Snake* right = world.FindSnake(2);
        TESSERA_CHECK(left != nullptr && right != nullptr);
        if (left != nullptr && right != nullptr) {
            TESSERA_CHECK(Near(left->heading, -0.1f * static_cast<float>(i + 1), 1e-4f));
            TESSERA_CHECK(Near(right->heading, 0.1f * static_cast<float>(i + 1), 1e-4f));
        }
    }
}

TESSERA_TEST(heading_stays_in_minus_pi_to_pi) {
    World world(QuietRules(), 18);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
    world.PlaceSnake(2, Vec2{0.0f, 100.0f}, 0.0f, 0);
    bool inside = true;
    for (int i = 0; i < 200; ++i) {
        world.SetTurn(1, Turn::Right);
        world.SetTurn(2, Turn::Left);
        world.Step(kTick);
        for (const snake::PlayerId player : {1u, 2u}) {
            const Snake* snake = world.FindSnake(player);
            inside = inside && snake != nullptr && snake->heading >= -kPi && snake->heading <= kPi;
        }
    }
    TESSERA_CHECK(inside);
}

TESSERA_TEST(turn_times_out_to_straight_without_new_input) {
    const Rules rules = QuietRules();
    World world(rules, 19);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
    world.SetTurn(1, Turn::Right);
    for (uint32_t i = 0; i < rules.input_timeout_ticks + 1; ++i) {
        world.Step(kTick);
    }
    const Snake* snake = world.FindSnake(1);
    TESSERA_CHECK(snake != nullptr);
    if (snake != nullptr) {
        const float heading = snake->heading;
        // It turned for as many ticks as the timeout allows, and not one more.
        TESSERA_CHECK(Near(heading, 0.1f * static_cast<float>(rules.input_timeout_ticks), 1e-3f));
        world.Step(kTick);
        world.Step(kTick);
        TESSERA_CHECK(world.FindSnake(1)->heading == heading);
    }
}

TESSERA_TEST(set_turn_for_an_unknown_or_dead_player_is_ignored) {
    World world(QuietRules(), 20);
    world.SetTurn(99, Turn::Left);
    TESSERA_CHECK(world.Players().empty());
    TESSERA_CHECK(world.FindSnake(99) == nullptr);
    world.AddPlayer(5);
    world.SetTurn(5, Turn::Right); // waiting for its snake: nothing to turn yet
    world.Step(kTick);
    const Snake* snake = world.FindSnake(5);
    TESSERA_CHECK(snake != nullptr && snake->turn == Turn::Straight);
}

TESSERA_TEST(body_follows_the_head_at_the_spacing) {
    World world(QuietRules(), 21);
    world.PlaceSnake(1, Vec2{-100.0f, 0.0f}, 0.0f, 12);
    for (int i = 0; i < 50; ++i) {
        world.Step(kTick);
    }
    const Snake* snake = world.FindSnake(1);
    TESSERA_CHECK(snake != nullptr && snake->body.size() == 5);
    if (snake != nullptr && snake->body.size() == 5) {
        TESSERA_CHECK(Near(Distance(snake->head, snake->body[0]), 1.0f, 1e-3f));
        for (std::size_t i = 1; i < snake->body.size(); ++i) {
            TESSERA_CHECK(Near(Distance(snake->body[i - 1], snake->body[i]), 1.0f, 1e-3f));
        }
    }
}

TESSERA_TEST(body_never_stretches_beyond_the_spacing_in_a_tight_turn) {
    World world(QuietRules(), 22);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 60);
    bool never_longer = true;
    for (int i = 0; i < 200; ++i) {
        world.SetTurn(1, Turn::Right);
        world.Step(kTick);
        const Snake* snake = world.FindSnake(1);
        if (snake == nullptr) {
            never_longer = false;
            break;
        }
        never_longer = never_longer && Distance(snake->head, snake->body[0]) <= 1.0f + 1e-4f;
        for (std::size_t k = 1; k < snake->body.size(); ++k) {
            never_longer = never_longer && Distance(snake->body[k - 1], snake->body[k]) <= 1.0f + 1e-4f;
        }
    }
    TESSERA_CHECK(never_longer);
}

TESSERA_TEST(a_snake_of_one_segment_follows_its_head) {
    World world(QuietRules(), 23);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
    bool close = true;
    for (int i = 0; i < 100; ++i) {
        world.SetTurn(1, i % 20 < 10 ? Turn::Left : Turn::Right);
        world.Step(kTick);
        const Snake* snake = world.FindSnake(1);
        close = close && snake != nullptr && snake->body.size() == 1 &&
                Distance(snake->head, snake->body[0]) <= 1.0f + 1e-4f;
    }
    TESSERA_CHECK(close);
    const Snake* snake = world.FindSnake(1);
    // A meter along the path of the head, a little less in a straight line from it when the path bends.
    TESSERA_CHECK(snake != nullptr && Distance(snake->head, snake->body[0]) > 0.9f);
}

TESSERA_TEST(remove_player_forgets_a_waiting_player) {
    World world(QuietRules(), 24);
    world.AddPlayer(5);
    TESSERA_CHECK(world.RemovePlayer(5));
    TESSERA_CHECK(!world.IsWaiting(5));
    TESSERA_CHECK(world.Players().empty());
    TESSERA_CHECK(!world.RemovePlayer(5));
    TESSERA_CHECK(!world.RemovePlayer(77));
    world.Step(kTick);
    TESSERA_CHECK(world.SnakeCount() == 0);
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.born.empty() && events.food_added.empty());
}

TESSERA_TEST(events_born_are_listed_once_and_taken) {
    World world(QuietRules(), 25);
    world.AddPlayer(2);
    world.AddPlayer(1);
    world.Step(kTick);
    const snake::Events first = world.TakeEvents();
    TESSERA_CHECK(first.born.size() == 2);
    if (first.born.size() == 2) {
        TESSERA_CHECK(first.born[0] == 1 && first.born[1] == 2);
    }
    TESSERA_CHECK(world.TakeEvents().born.empty());
    world.Step(kTick);
    TESSERA_CHECK(world.TakeEvents().born.empty());
}

TESSERA_TEST(a_scripted_run_is_deterministic) {
    // The same run twice, the second time with the players joining in the opposite order.
    const auto turn_for = [](int tick, snake::PlayerId player) {
        const int phase = (tick / 7 + static_cast<int>(player)) % 3;
        return phase == 0 ? Turn::Left : (phase == 1 ? Turn::Straight : Turn::Right);
    };
    const auto run = [&](uint64_t seed, bool reversed, int extra_turn_at, std::vector<uint64_t>* digests) {
        World world(Rules{}, seed);
        if (reversed) {
            for (snake::PlayerId player = 4; player >= 1; --player) {
                world.AddPlayer(player);
            }
        } else {
            for (snake::PlayerId player = 1; player <= 4; ++player) {
                world.AddPlayer(player);
            }
        }
        for (int tick = 0; tick < 300; ++tick) {
            for (snake::PlayerId player = 1; player <= 4; ++player) {
                world.SetTurn(player, turn_for(tick, player));
            }
            if (tick == extra_turn_at) {
                world.SetTurn(1, Turn::Left);
            }
            world.Step(kTick);
            if ((tick + 1) % 50 == 0) {
                digests->push_back(world.Digest());
            }
        }
    };
    std::vector<uint64_t> forward;
    std::vector<uint64_t> backward;
    std::vector<uint64_t> other_seed;
    std::vector<uint64_t> one_more_turn;
    run(5, false, -1, &forward);
    run(5, true, -1, &backward);
    run(6, false, -1, &other_seed);
    run(5, false, 110, &one_more_turn);
    TESSERA_CHECK(forward.size() == 6);
    TESSERA_CHECK(forward == backward);
    TESSERA_CHECK(forward.back() != other_seed.back());
    TESSERA_CHECK(forward.back() != one_more_turn.back());
}

TESSERA_TEST(placing_a_snake_over_a_live_one_counts_the_points_of_the_old_one_as_lost) {
    World world(QuietRules(), 30);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 40);
    world.PlaceSnake(1, Vec2{50.0f, 50.0f}, 0.0f, 10);
    TESSERA_CHECK(world.FindSnake(1)->score == 10);
    TESSERA_CHECK(world.PointsLost() == 40);
    TESSERA_CHECK(world.TotalPoints() + world.PointsLost() + world.PointsDecayed() == world.PointsSpawned());
}

TESSERA_TEST(a_snake_that_turns_tightly_forever_keeps_its_whole_body_moving) {
    // The turn is as tight as it gets (a circle of 2 m, with a body of 1 m between segments), and the player
    // never lets go. Every segment has to keep following the one before it, the last ones included.
    World world(QuietRules(), 60);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 60);
    for (int tick = 0; tick < 600; ++tick) {
        world.SetTurn(1, Turn::Right);
        world.Step(kTick);
    }
    std::vector<Vec2> before = world.FindSnake(1)->body;
    std::vector<float> walked(before.size(), 0.0f);
    for (int tick = 0; tick < 60; ++tick) {
        world.SetTurn(1, Turn::Right);
        world.Step(kTick);
        const std::vector<Vec2>& now = world.FindSnake(1)->body;
        for (std::size_t i = 0; i < now.size(); ++i) {
            walked[i] += Distance(before[i], now[i]);
            before[i] = now[i];
        }
    }
    float least = 1.0e9f;
    for (const float meters : walked) {
        least = std::min(least, meters);
    }
    // Two seconds of a head at 6 m/s: every segment should have walked a good part of that.
    TESSERA_CHECK(least > 6.0f);
    if (least <= 6.0f) {
        std::printf("  (the segment that walked least went %.2f m in two seconds)\n", least);
    }
}
