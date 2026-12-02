// SPDX-License-Identifier: Apache-2.0
// Helpers for the tests of the world.
#pragma once

#include "rules/rules.hpp"

#include <cmath>

namespace snake::test {

/// A step of time, and rules (with snakes that do not grow), that make every number of a head that looks
/// along +x exact in binary: the head moves 1.0 m a step, the distances are 0.5, 0.75, 1.0, and the tests can
/// put a head exactly on a limit. A heading of zero gives exact numbers. A heading of a quarter turn (the
/// cosine is off by 4e-8) is used too, but only where the test leaves a margin larger than that.
inline constexpr double kExactStep = 0.125;

inline Rules ExactRules() {
    Rules rules;
    rules.speed = 8.0f;
    rules.head_radius = 0.5f;
    rules.segment_radius = 0.5f;
    rules.food_radius = 0.25f;
    rules.spacing = 1.0f;
    rules.food_target = 0;
    rules.spawn_margin = 24.0f;
    rules.max_radius_scale = 1.0f;
    rules.max_view_scale = 1.0f;
    return rules;
}

/// The default rules without the food that lies around and without snakes that grow, for the tests that put
/// their own.
inline Rules QuietRules() {
    Rules rules;
    rules.food_target = 0;
    rules.max_radius_scale = 1.0f;
    rules.max_view_scale = 1.0f;
    return rules;
}

/// A tick of the server, in seconds.
inline constexpr double kTick = 1.0 / 30.0;

inline float Distance(Vec2 a, Vec2 b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}

} // namespace snake::test
