// SPDX-License-Identifier: Apache-2.0
// A world full of players, checked at every step.
#include "rules/world.hpp"
#include "test_support.hpp"
#include "world_support.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <set>
#include <vector>

using snake::Rules;
using snake::Snake;
using snake::Turn;
using snake::Vec2;
using snake::World;
using snake::test::Distance;
using snake::test::kTick;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

// A player that goes in a straight line, turns now and then, and heads for the middle when it is near the
// border.
class Bot {
public:
    explicit Bot(snake::PlayerId player) : rng_(player) {}

    Turn Decide(const Snake& snake, float half_size) {
        if (std::fabs(snake.head.x) > half_size - 25.0f || std::fabs(snake.head.z) > half_size - 25.0f) {
            float difference = std::atan2(-snake.head.z, -snake.head.x) - snake.heading;
            while (difference > kPi) {
                difference -= 2.0f * kPi;
            }
            while (difference < -kPi) {
                difference += 2.0f * kPi;
            }
            return difference > 0.05f ? Turn::Right : (difference < -0.05f ? Turn::Left : Turn::Straight);
        }
        if (ticks_left_ == 0) {
            const uint32_t pick = rng_.Below(3);
            turn_ = pick == 0 ? Turn::Left : (pick == 1 ? Turn::Straight : Turn::Right);
            ticks_left_ = 20 + rng_.Below(21);
        }
        --ticks_left_;
        return turn_;
    }

private:
    snake::Rng rng_;
    Turn turn_ = Turn::Straight;
    uint32_t ticks_left_ = 0;
};

// Runs a world of 128 players and checks what has to be true after every step. Returns the digests, every 50
// steps.
struct ScaleResult {
    bool invariants_hold = true;
    std::vector<uint64_t> digests;
    int deaths = 0;
    bool anyone_at_the_maximum_score = false;
};

ScaleResult RunScale(const Rules& rules, uint64_t seed, int steps, bool check) {
    ScaleResult result;
    World world(rules, seed);
    std::vector<Bot> bots;
    for (snake::PlayerId player = 0; player < 128; ++player) {
        world.AddPlayer(player);
        bots.emplace_back(player);
    }
    for (int step = 0; step < steps; ++step) {
        for (snake::PlayerId player = 0; player < 128; ++player) {
            const Snake* snake = world.FindSnake(player);
            if (snake != nullptr) {
                world.SetTurn(player, bots[player].Decide(*snake, rules.half_size));
            }
        }
        world.Step(kTick);
        result.deaths += static_cast<int>(world.TakeEvents().died.size());
        if ((step + 1) % 50 == 0) {
            result.digests.push_back(world.Digest());
        }
        if (!check) {
            continue;
        }
        bool ok = true;
        if (step % 10 == 0) { // the ids are looked at every tenth step: it is the dearest check
            std::set<uint32_t> food_ids;
            for (const snake::Food& food : world.Foods()) {
                food_ids.insert(food.id);
            }
            ok = food_ids.size() == world.Foods().size();
        }
        std::size_t waiting = 0;
        for (const snake::PlayerId player : world.Players()) {
            const Snake* snake = world.FindSnake(player);
            if (snake == nullptr) {
                waiting += world.IsWaiting(player) ? 1 : 0;
                continue;
            }
            ok = ok && std::fabs(snake->head.x) <= rules.half_size &&
                 std::fabs(snake->head.z) <= rules.half_size;
            ok = ok && Distance(snake->head, snake->body[0]) <= rules.spacing + 1e-3f;
            for (std::size_t i = 1; i < snake->body.size(); ++i) {
                ok = ok && Distance(snake->body[i - 1], snake->body[i]) <= rules.spacing + 1e-3f;
            }
            result.anyone_at_the_maximum_score =
                result.anyone_at_the_maximum_score || snake->score == rules.max_score;
        }
        ok = ok && world.TotalPoints() + world.PointsLost() + world.PointsDecayed() == world.PointsSpawned();
        ok = ok && world.Players().size() == 128;
        ok = ok && world.SnakeCount() + waiting == 128;
        result.invariants_hold = result.invariants_hold && ok;
    }
    return result;
}

} // namespace

TESSERA_TEST(one_hundred_twenty_eight_players_keep_the_invariants) {
    Rules rules;
    rules.food_target = 1000;
    const ScaleResult result = RunScale(rules, 1, 200, true);
    TESSERA_CHECK(result.invariants_hold);
    // The run is not a quiet one: snakes do die and come back.
    TESSERA_CHECK(result.deaths > 0);
}

TESSERA_TEST(one_hundred_twenty_eight_long_snakes_keep_the_invariants) {
    Rules rules;
    rules.food_target = 1000;
    rules.spawn_score = 150;
    rules.spawn_margin = 54.0f;
    const ScaleResult result = RunScale(rules, 2, 100, true);
    TESSERA_CHECK(result.invariants_hold);
}

TESSERA_TEST(the_scale_run_is_deterministic) {
    Rules rules;
    rules.food_target = 500;
    const ScaleResult first = RunScale(rules, 3, 200, false);
    const ScaleResult second = RunScale(rules, 3, 200, false);
    TESSERA_CHECK(first.digests.size() == 4);
    TESSERA_CHECK(first.digests == second.digests);
}

TESSERA_TEST(a_different_seed_changes_the_scale_run) {
    Rules rules;
    rules.food_target = 500;
    const ScaleResult first = RunScale(rules, 3, 200, false);
    const ScaleResult other = RunScale(rules, 4, 200, false);
    TESSERA_CHECK(first.digests.size() == 4 && other.digests.size() == 4);
    TESSERA_CHECK(first.digests != other.digests);
    TESSERA_CHECK(first.digests.back() != other.digests.back());
}

TESSERA_TEST(many_deaths_in_one_step_do_not_make_eating_slow) {
    // 128 heads just beyond the border die in the same step, with 12,600 pieces of food lying around. Eating
    // has to look at the snakes that stay, which here are none, and not at the list of the dead for every
    // piece and snake. (The time is the only way to see it; the limit is many times what a step takes, and
    // the best of five is used.)
    Rules rules;
    rules.food_target = 12600;
    rules.food_cap = rules.food_target;
    double best_ms = 1.0e9;
    for (int attempt = 0; attempt < 5; ++attempt) {
        World world(rules, 41);
        for (snake::PlayerId player = 0; player < 128; ++player) {
            world.PlaceSnake(
                player, Vec2{rules.half_size + 0.5f, -190.0f + 3.0f * static_cast<float>(player)}, 0.0f, 0);
        }
        world.TakeEvents();
        const auto begin = std::chrono::steady_clock::now();
        world.Step(kTick);
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
        best_ms = std::min(best_ms, ms);
        TESSERA_CHECK(world.SnakeCount() == 0);
        TESSERA_CHECK(world.TakeEvents().died.size() == 128);
    }
    std::printf("  (the step with 128 deaths took %.1f ms at best)\n", best_ms);
    TESSERA_CHECK(best_ms < 30.0);
}
