// SPDX-License-Identifier: Apache-2.0
#include "rules/rules.hpp"

#include <algorithm>
#include <cmath>

namespace snake {

float Rules::KillDistance() const {
    return KillDistanceFor(0, 0);
}

float Rules::HeadOnDistance() const {
    return HeadOnDistanceFor(0, 0);
}

float Rules::EatDistance() const {
    return EatDistanceFor(0);
}

float Rules::RadiusScale(uint32_t score) const {
    // The square root of the share of the way to the full score: only a square root, which every platform
    // gives the same (it is exact by the IEEE rules), and nothing that depends on the library of the system.
    const uint32_t counted = std::min(score, radius_full_score);
    const float share = static_cast<float>(counted) / static_cast<float>(radius_full_score);
    return 1.0f + (max_radius_scale - 1.0f) * std::sqrt(share);
}

float Rules::HeadRadiusFor(uint32_t score) const {
    return head_radius * RadiusScale(score);
}

float Rules::SegmentRadiusFor(uint32_t score) const {
    return segment_radius * RadiusScale(score);
}

float Rules::KillDistanceFor(uint32_t head_score, uint32_t body_score) const {
    return HeadRadiusFor(head_score) + SegmentRadiusFor(body_score);
}

float Rules::HeadOnDistanceFor(uint32_t score_a, uint32_t score_b) const {
    return HeadRadiusFor(score_a) + HeadRadiusFor(score_b);
}

float Rules::EatDistanceFor(uint32_t score) const {
    return HeadRadiusFor(score) + food_radius;
}

float Rules::ViewScaleFor(uint32_t score) const {
    if (!(max_radius_scale > 1.0f)) {
        return 1.0f; // nothing grows, so there is nothing to follow
    }
    const float grown = (RadiusScale(score) - 1.0f) / (max_radius_scale - 1.0f);
    return 1.0f + (max_view_scale - 1.0f) * grown;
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
    if (!(max_radius_scale >= 1.0f)) {
        return "max_radius_scale: must be at least 1 (1 for snakes that never grow)";
    }
    if (radius_full_score == 0) {
        return "radius_full_score: must be at least 1";
    }
    if (!(max_view_scale >= 1.0f)) {
        return "max_view_scale: must be at least 1 (1 for snakes that all see the same)";
    }
    // `Game::ObserversFor` puts four observers around the head, and they cover a window up to twice the one
    // of the camera (a little more than that, and there are gaps in the middle of the window).
    if (max_view_scale > 2.0f) {
        return "max_view_scale: must be at most 2 (the observers of a snake cover a window up to twice the "
               "camera's)";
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
