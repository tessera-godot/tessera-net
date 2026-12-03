// SPDX-License-Identifier: Apache-2.0
// How far a player sees: a snake that has grown sees a bigger part of the world, through several observers.
#include "arena.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

using namespace snake;
using namespace snake::test;
using tessera::net::ClientReplica;

namespace {

// Snakes that grow, and see 1.5 times as much when they are at full size.
GameOptions GrowingOptions() {
    GameOptions options = QuietOptions();
    options.rules.max_radius_scale = 4.0f;
    options.rules.radius_full_score = 1024;
    options.rules.max_view_scale = 1.5f;
    return options;
}

// How many of the given points does a client with one snake of this score see, when each point is a piece of
// food?
std::size_t PiecesSeen(uint32_t score, const std::vector<Vec2>& places) {
    Arena arena(GrowingOptions());
    ClientReplica& client = arena.AddClient();
    arena.Join(client);
    arena.GetWorld().PlaceSnake(client.ConnectionId(), Vec2{0.0f, 0.0f}, 0.0f, score);
    for (const Vec2& place : places) {
        arena.GetWorld().AddFood(place, 1);
    }
    arena.Step(8);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
    return arena.CountSeen(client, schema::kFoodType);
}

// True when every point of the window of this scale, on a grid of half a meter, is within the range that is
// guaranteed of one of the observers.
bool WindowIsCovered(Vec2 head, float scale) {
    const Game::ViewObservers view = Game::ObserversFor(head, scale);
    if (view.count < 1 || view.count > Game::kMaxObservers) {
        return false;
    }
    const float half_width = Game::kWindowHalfWidth * scale;
    const float half_height = Game::kWindowHalfHeight * scale;
    for (float dx = -half_width; dx <= half_width + 1e-3f; dx += 0.5f) {
        for (float dz = -half_height; dz <= half_height + 1e-3f; dz += 0.5f) {
            float nearest = 1e9f;
            for (std::size_t i = 0; i < view.count; ++i) {
                nearest = std::min(nearest,
                                   std::hypot(head.x + dx - view.items[i].x, head.z + dz - view.items[i].z));
            }
            if (!(nearest <= Game::kGuaranteedRange + 1e-3f)) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

TESSERA_TEST(the_observers_cover_the_largest_view_the_rules_allow) {
    // The rules refuse a view above 2 (see `Rules::Validate`): up to there, and not only at 1.5, the four
    // observers cover the window, and no observer is at a place that is not a number.
    Rules widest;
    widest.max_view_scale = 2.0f;
    TESSERA_CHECK(widest.Validate().empty());
    for (float scale = 1.0f; scale <= 2.0f + 1e-4f; scale += 0.01f) {
        TESSERA_CHECK(WindowIsCovered(Vec2{3.0f, -4.0f}, scale));
    }
    TESSERA_CHECK(WindowIsCovered(Vec2{3.0f, -4.0f}, 2.0f));
}

TESSERA_TEST(the_observers_cover_the_view_of_every_score) {
    const Rules rules = GrowingOptions().rules;
    const Vec2 head{10.0f, -7.0f};
    for (uint32_t score = 0; score <= 2048; ++score) {
        const float scale = rules.ViewScaleFor(score);
        const Game::ViewObservers view = Game::ObserversFor(head, scale);
        TESSERA_CHECK(view.count >= 1 && view.count <= 4);
        // The window of the camera is 46 m by 26 m times the scale, around the head. Every point of it, on a
        // grid of half a meter, is within what the server guarantees (the range minus the lag) of some
        // observer.
        const float half_width = Game::kWindowHalfWidth * scale;
        const float half_height = Game::kWindowHalfHeight * scale;
        bool covered = true;
        for (float dx = -half_width; dx <= half_width + 1e-3f && covered; dx += 0.5f) {
            for (float dz = -half_height; dz <= half_height + 1e-3f; dz += 0.5f) {
                float nearest = 1e9f;
                for (std::size_t i = 0; i < view.count; ++i) {
                    nearest = std::min(
                        nearest, std::hypot(head.x + dx - view.items[i].x, head.z + dz - view.items[i].z));
                }
                if (nearest > Game::kGuaranteedRange + 1e-3f) {
                    covered = false;
                    break;
                }
            }
        }
        TESSERA_CHECK(covered);
        if (!covered) {
            break; // one line is enough to say which score
        }
    }
}

TESSERA_TEST(a_thin_snake_keeps_a_single_observer) {
    const Rules rules = GrowingOptions().rules;
    const Vec2 head{-30.0f, 12.5f};
    const Game::ViewObservers view = Game::ObserversFor(head, rules.ViewScaleFor(0));
    TESSERA_CHECK(view.count == 1);
    TESSERA_CHECK(view.items[0].x == head.x && view.items[0].y == 0.0f && view.items[0].z == head.z);
    // ...and so does a game where nobody sees more than the window.
    const Game::ViewObservers same = Game::ObserversFor(head, 1.0f);
    TESSERA_CHECK(same.count == 1);
}

TESSERA_TEST(a_wide_snake_sees_further_than_a_thin_one) {
    // Four pieces in the corners of the window of a full-size snake, 37 to 38 m from the head and so beyond
    // the 32 m that one observer on the head reaches, and four at 20 m, which everybody sees.
    const std::vector<Vec2> corners{{33.0f, 18.0f}, {-33.0f, 18.0f}, {33.0f, -18.0f}, {-33.0f, -18.0f}};
    const std::vector<Vec2> near_ones{{20.0f, 0.0f}, {-20.0f, 0.0f}, {0.0f, 10.0f}, {0.0f, -10.0f}};
    std::vector<Vec2> all = corners;
    all.insert(all.end(), near_ones.begin(), near_ones.end());
    TESSERA_CHECK(PiecesSeen(0, near_ones) == 4);
    TESSERA_CHECK(PiecesSeen(0, all) == 4); // the corners are out of sight of the thin snake
    TESSERA_CHECK(PiecesSeen(1024, all) ==
                  8); // the full-size snake sees all eight, through its four observers
    TESSERA_CHECK(PiecesSeen(1024, near_ones) == 4);
}
