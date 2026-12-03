// SPDX-License-Identifier: Apache-2.0
// The world of the game: the snakes, the food and what happens to them each tick. Plain C++ with no network
// and no clock; the server and the tests give it the time that passed.
#pragma once

#include "rules/rng.hpp"
#include "rules/rules.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <span>
#include <utility>
#include <vector>

namespace snake {

/// A piece of food.
struct Food {
    uint32_t id = 0;
    Vec2 position;
    uint32_t value = 0; ///< Points.
    /// 0 for food like any other. For a piece left by a snake that died, and only for as long as it stands
    /// out
    /// (`Rules::dropped_food_ticks`), the owner of that snake plus one (so that the owner 0 is not "nobody").
    uint32_t dropped_by = 0;
    /// The tick at which the mark goes away. Only means something while `dropped_by` is not 0.
    uint64_t fades_at = 0;
};

/// A snake: the head, the segments of the body from the neck to the tail, and what the player asked for.
struct Snake {
    PlayerId owner = 0;
    Vec2 head;
    float heading = 0.0f; ///< Radians, from -pi to pi. Zero looks along +x; it grows from +x towards +z.
    uint32_t score = 0;
    std::vector<Vec2> body;
    /// Where the head has been, newest first (the first point is the head). The body is laid along this path,
    /// one segment each `spacing` meters, so that a snake that coils keeps every segment moving.
    std::deque<Vec2> trail;
    Turn turn = Turn::Straight;
    uint32_t idle_ticks = 0; ///< Ticks since the last `SetTurn`.
};

/// Why a snake died.
enum class DeathCause : uint8_t {
    Border,       ///< The head went beyond the edge of the world.
    Body,         ///< The head ran into the body of another snake.
    HeadOn,       ///< Two heads met; both die.
    Disconnected, ///< The player left.
    Killed        ///< `World::Kill`, for the server or a test to use.
};

/// A snake that died.
struct Death {
    PlayerId owner = 0;
    DeathCause cause = DeathCause::Killed;
    uint32_t score = 0;  ///< What it had when it died.
    uint32_t pieces = 0; ///< How many pieces of food it left.
};

/// What happened since the last `TakeEvents`, in the order the server has to apply it.
struct Events {
    std::vector<PlayerId> born;
    std::vector<Death> died;
    std::vector<Food> food_added;
    std::vector<uint32_t> food_removed;
    /// Pieces that stopped standing out: they are the same pieces, in the same places, without the mark.
    std::vector<uint32_t> food_faded;
};

/// Rules of the game, a seed, and everything that lives in the world.
class World {
public:
    /// Throws std::invalid_argument with the text of `Rules::Validate` when the rules cannot be played.
    World(const Rules& rules, uint64_t seed);

    const Rules& GetRules() const noexcept {
        return rules_;
    }

    /// Puts a piece of food in the world and returns its id. Food put here does not count as spawned by the
    /// game.
    uint32_t AddFood(Vec2 position, uint32_t value);
    std::span<const Food> Foods() const noexcept {
        return foods_;
    }

    /// Adds a player, who gets a snake at the start of the next `Step`. False when the id is too large or
    /// taken.
    bool AddPlayer(PlayerId player);
    /// Takes a player out. A player who waits for a new snake just goes.
    bool RemovePlayer(PlayerId player);
    /// What the player asks for from now on. Ignored for a player without a snake.
    void SetTurn(PlayerId player, Turn turn);
    /// Moves the world forward by `dt_seconds`.
    void Step(double dt_seconds);

    /// Kills the snake of the player, as if it had died on its own. False when the player has no snake.
    bool Kill(PlayerId player);

    /// Puts a snake of the player where the caller says, straight behind its head, and makes the player if it
    /// is new. Whatever snake the player had is gone, and its points count as lost. For setting up a scene.
    bool PlaceSnake(PlayerId player, Vec2 head, float heading, uint32_t score);
    /// Moves the head of the snake of the player to a point, leaving the body where it is (it follows in the
    /// next step). False when the player has no snake. For setting up a scene, such as a head beyond the
    /// border.
    bool Teleport(PlayerId player, Vec2 head);
    /// The snake of the player, or nothing if it has none.
    const Snake* FindSnake(PlayerId player) const;
    /// True when the player is waiting for a snake.
    bool IsWaiting(PlayerId player) const;
    /// Every player, snake or no snake, from the smallest id.
    std::vector<PlayerId> Players() const;
    /// How many snakes are alive.
    std::size_t SnakeCount() const noexcept {
        return snakes_.size();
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
    /// The points that the game itself made: the food it lays around, the first food included, and the score
    /// a snake is born with.
    uint64_t PointsSpawned() const noexcept {
        return points_spawned_;
    }
    /// The points that were left out because a score was already at its largest.
    uint64_t PointsLost() const noexcept {
        return points_lost_;
    }
    /// The points of the food that went because the world had more than `Rules::food_cap` pieces. What is
    /// in the world, what was lost and what decayed add up to what the game spawned.
    uint64_t PointsDecayed() const noexcept {
        return points_decayed_;
    }

private:
    void Spawn(PlayerId player);
    Snake MakeSnake(PlayerId player, Vec2 head, float heading, uint32_t score) const;
    void MoveSnakes(double dt_seconds);
    void LayBodyAlongTrail(Snake& snake) const;
    std::vector<std::pair<PlayerId, DeathCause>> FindCollisions() const;
    void EatFood(const std::vector<std::pair<PlayerId, DeathCause>>& dying);
    void KillSnake(PlayerId player, DeathCause cause);
    void MakeFood();
    void FadeFood();
    void TrimFood();
    uint32_t PushFood(Vec2 position, uint32_t value, uint32_t dropped_by, uint64_t fades_at);

    Rules rules_;
    Rng rng_;
    uint64_t tick_ = 0;
    /// Every piece that is alive, in order of id: the pieces are made with growing ids, the ones that are
    /// eaten leave and the rest keep their order, and the oldest ones go first when there is too much.
    std::vector<Food> foods_;
    /// The pieces that stand out, in the order their highlight ends. The highlight lasts the same for every
    /// piece and the clock only goes forward, so a piece made later always ends later.
    struct Highlight {
        uint64_t ends_at;
        uint32_t id;
    };
    std::deque<Highlight> highlights_;
    uint32_t next_food_id_ = 1;
    Events events_;
    std::map<PlayerId, Snake> snakes_;
    /// The players with no snake, and how many ticks they still wait.
    std::map<PlayerId, uint32_t> waiting_;
    uint64_t points_spawned_ = 0;
    uint64_t points_lost_ = 0;
    uint64_t points_decayed_ = 0;
};

} // namespace snake
