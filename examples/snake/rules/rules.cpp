// SPDX-License-Identifier: Apache-2.0
#include "rules/rules.hpp"

#include <algorithm>
#include <cmath>

namespace snake {

float Rules::KillDistance() const {
    return head_radius + segment_radius;
}

float Rules::HeadOnDistance() const {
    return head_radius + head_radius;
}

float Rules::EatDistance() const {
    return head_radius + food_radius;
}

uint32_t Rules::SegmentsFor(uint32_t score) const {
    if (points_per_segment == 0) {
        return 1;
    }
    return std::min(max_segments, 1 + score / points_per_segment);
}

float Rules::BodyLength(uint32_t score) const {
    return static_cast<float>(SegmentsFor(score) - 1) * spacing;
}

float Rules::MaxSafeStep() const {
    // Two bodies that come at each other close in by 2 * speed * dt in a step. That has to stay under the
    // distance that kills, and also under the part of the way across the body that the discs of two segments
    // cover at the point half way between them: 2 * sqrt(K^2 - (spacing / 2)^2), which is the smaller one
    // when the segments are far apart. (`Validate` keeps the spacing under 2 * K, or there would be no such
    // part at all.)
    const float k = KillDistance();
    const float half_gap = spacing * 0.5f;
    const float covered = 2.0f * std::sqrt(std::max(0.0f, k * k - half_gap * half_gap));
    return std::min(k, covered) / (2.0f * speed);
}

std::string Rules::Validate() const {
    if (!(half_size > 0.0f)) {
        return "half_size: must be above zero";
    }
    if (!(speed > 0.0f)) {
        return "speed: must be above zero";
    }
    if (!(turn_rate > 0.0f)) {
        return "turn_rate: must be above zero";
    }
    if (!(spacing > 0.0f)) {
        return "spacing: must be above zero";
    }
    if (!(head_radius > 0.0f)) {
        return "head_radius: must be above zero";
    }
    if (!(segment_radius > 0.0f)) {
        return "segment_radius: must be above zero";
    }
    if (!(food_radius > 0.0f)) {
        return "food_radius: must be above zero";
    }
    if (spacing >= 2.0f * KillDistance()) {
        return "spacing: must be less than twice the distance that kills, or a head could pass between two "
               "segments";
    }
    if (points_per_segment == 0) {
        return "points_per_segment: must be at least 1";
    }
    if (max_segments == 0) {
        return "max_segments: must be at least 1";
    }
    if (max_score == 0) {
        return "max_score: must be at least 1";
    }
    if (!(spawn_margin > 0.0f)) {
        return "spawn_margin: must be above zero";
    }
    if (!(spawn_margin < half_size)) {
        return "half_size: must be larger than spawn_margin";
    }
    // The body of a new snake lies straight behind its head, and all of it has to be inside the world.
    if (spawn_margin <= BodyLength(spawn_score) + spacing) {
        return "spawn_margin: must be larger than the body of a new snake";
    }
    if (spawn_tries == 0) {
        return "spawn_tries: must be at least 1";
    }
    if (food_value == 0) {
        return "food_value: must be at least 1";
    }
    if (max_food_per_death == 0) {
        return "max_food_per_death: must be at least 1";
    }
    if (food_cap < food_target) {
        return "food_cap: must not be below food_target";
    }
    return std::string();
}

} // namespace snake
