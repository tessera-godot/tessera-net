// SPDX-License-Identifier: Apache-2.0
#include "rules/rules.hpp"

#include <algorithm>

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
    return KillDistance() / (2.0f * speed);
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
    return std::string();
}

} // namespace snake
