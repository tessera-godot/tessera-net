// SPDX-License-Identifier: Apache-2.0
// The world of the game: the snakes, the food and what happens to them each tick. Plain C++ with no network and no
// clock; the server and the tests give it the time that passed.
#pragma once

#include "rules/rng.hpp"
#include "rules/rules.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace snake {

/// A piece of food.
struct Food {
    uint32_t id = 0;
    Vec2 position;
    uint32_t value = 0; ///< Points.
};

/// What happened since the last `TakeEvents`, in the order the server has to apply it.
struct Events {
    std::vector<Food> food_added;
    std::vector<uint32_t> food_removed;
};

/// Rules of the game, a seed, and everything that lives in the world.
class World {
public:
    /// Throws std::invalid_argument with the text of `Rules::Validate` when the rules cannot be played.
    World(const Rules& rules, uint64_t seed);

    const Rules& GetRules() const noexcept {
        return rules_;
    }

    /// Puts a piece of food in the world and returns its id. Food put here does not count as spawned by the game.
    uint32_t AddFood(Vec2 position, uint32_t value);
    std::span<const Food> Foods() const noexcept {
        return foods_;
    }

    /// What happened since the last call. The lists are emptied.
    Events TakeEvents();

    uint64_t TickCount() const noexcept {
        return tick_;
    }
    /// A number that changes when anything in the world does. Two runs that do the same give the same one.
    uint64_t Digest() const noexcept;
    /// The points that are in the world: the scores of the snakes and the values of the food.
    uint64_t TotalPoints() const noexcept;
    /// The points of the food that the game itself made, the first food included.
    uint64_t PointsSpawned() const noexcept {
        return points_spawned_;
    }
    /// The points that were left out because a score was already at its largest.
    uint64_t PointsLost() const noexcept {
        return points_lost_;
    }

private:
    Rules rules_;
    Rng rng_;
    uint64_t tick_ = 0;
    std::vector<Food> foods_;
    uint32_t next_food_id_ = 1;
    Events events_;
    uint64_t points_spawned_ = 0;
    uint64_t points_lost_ = 0;
};

} // namespace snake
