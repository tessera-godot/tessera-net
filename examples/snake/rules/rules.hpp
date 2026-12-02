// SPDX-License-Identifier: Apache-2.0
// The numbers of the game. Nothing here knows about the network, the clock or the engine: the same rules run
// in the server, in the tests and in the measuring program.
#pragma once

#include <cstdint>
#include <string>

namespace snake {

/// Who a snake belongs to. The server uses the id of the connection.
using PlayerId = uint32_t;
/// The schema keeps the owner in 16 bits.
inline constexpr PlayerId kMaxPlayerId = 65535;

/// A point on the ground, in meters. The game is flat: x and z are the ground, and y is always 0.
struct Vec2 {
    float x = 0.0f;
    float z = 0.0f;
};

/// What a player asks for each tick.
enum class Turn : int8_t { Left = -1, Straight = 0, Right = 1 };

/// Every number that shapes the game. Changing one of them does not change the schema (only the range and the
/// step of the positions do), so a game can be tuned here.
struct Rules {
    float half_size = 200.0f;    ///< The world is a square of 2 * half_size meters, centered on the origin.
    float speed = 6.0f;          ///< Meters per second.
    float turn_rate = 3.0f;      ///< Radians per second.
    float spacing = 1.0f;        ///< Meters between one segment and the next.
    float head_radius = 0.5f;    ///< Meters.
    float segment_radius = 0.5f; ///< Meters.
    float food_radius = 0.3f;    ///< Meters.
    uint32_t points_per_segment = 3; ///< Every this many points the body grows by a segment.
    uint32_t max_segments = 128;
    uint32_t max_score = 65535;        ///< The schema holds 16 bits; points above it are lost, and counted.
    uint32_t spawn_score = 0;          ///< The score a snake starts with.
    float spawn_margin = 24.0f;        ///< A snake appears at least this far from the border.
    float spawn_clearance = 8.0f;      ///< ...and, if it can, at least this far from every other snake.
    uint32_t spawn_tries = 16;         ///< Places tried before taking the best one.
    uint32_t respawn_ticks = 60;       ///< Ticks between a death and the next snake of the player.
    uint32_t input_timeout_ticks = 15; ///< A snake that gets no input for this many ticks goes straight.
    uint32_t food_target = 4000;       ///< The world keeps this many pieces of food lying around.
    uint32_t food_spawn_per_tick = 16; ///< ...and makes at most this many new pieces each tick.
    uint32_t food_value = 1;           ///< Points of a piece made by the world.
    uint32_t max_food_per_death = 32;  ///< A dead snake leaves at most this many pieces.
    /// The world never keeps more than this many pieces of food: when there are more, the oldest go first. A
    /// world that does not want a limit sets it to UINT32_MAX (0 is a limit like any other, not "no limit").
    uint32_t food_cap = 8000;

    /// A head closer than this to a segment of another snake dies.
    float KillDistance() const;
    /// Two heads closer than this to each other both die.
    float HeadOnDistance() const;
    /// A head this close to a piece of food, or closer, eats it.
    float EatDistance() const;
    /// Segments of a body with this score, the head not counted: one to begin with, then one for every
    /// `points_per_segment` points, up to `max_segments`.
    uint32_t SegmentsFor(uint32_t score) const;
    /// Meters from the first segment to the last one.
    float BodyLength(uint32_t score) const;
    /// The longest step of time, in seconds, for which a head cannot jump over a body without being near a
    /// segment: see the comment in rules.cpp.
    float MaxSafeStep() const;
    /// Empty when the rules can be played, otherwise "<field>: <what is wrong>" for the first field that is
    /// wrong.
    std::string Validate() const;
};

} // namespace snake
