// SPDX-License-Identifier: Apache-2.0
// The numbers of the game and what is derived from them.
#include "rules/rules.hpp"
#include "test_support.hpp"

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using snake::Rules;

namespace {

bool Near(float a, float b, float tolerance = 1e-6f) {
    return std::fabs(a - b) <= tolerance;
}

} // namespace

TESSERA_TEST(rules_defaults_are_valid) {
    const Rules rules;
    TESSERA_CHECK(rules.Validate().empty());
    TESSERA_CHECK(rules.food_cap == 8000 && rules.food_cap >= rules.food_target);
}

TESSERA_TEST(rules_validate_names_the_field) {
    struct Case {
        const char* field;
        std::function<void(Rules&)> spoil;
    };
    const std::vector<Case> cases = {
        {"half_size", [](Rules& r) { r.half_size = 24.0f; }},
        {"speed", [](Rules& r) { r.speed = 0.0f; }},
        {"turn_rate", [](Rules& r) { r.turn_rate = 0.0f; }},
        {"spacing", [](Rules& r) { r.spacing = 0.0f; }},
        {"spacing",
         [](Rules& r) { r.spacing = 2.0f; }}, // as wide as the two radii: a head could pass between
        {"head_radius", [](Rules& r) { r.head_radius = 0.0f; }},
        {"segment_radius", [](Rules& r) { r.segment_radius = -1.0f; }},
        {"food_radius", [](Rules& r) { r.food_radius = 0.0f; }},
        {"points_per_segment", [](Rules& r) { r.points_per_segment = 0; }},
        {"max_segments", [](Rules& r) { r.max_segments = 0; }},
        {"max_score", [](Rules& r) { r.max_score = 0; }},
        {"spawn_margin",
         [](Rules& r) {
             r.spawn_margin = 10.0f;
             r.spawn_score = 60;
         }},
        {"spawn_tries", [](Rules& r) { r.spawn_tries = 0; }},
        {"food_value", [](Rules& r) { r.food_value = 0; }},
        {"max_food_per_death", [](Rules& r) { r.max_food_per_death = 0; }},
    };
    for (const Case& test : cases) {
        Rules rules;
        test.spoil(rules);
        const std::string message = rules.Validate();
        const std::string field = test.field;
        TESSERA_CHECK(!message.empty());
        TESSERA_CHECK(message.compare(0, field.size() + 1, field + ":") == 0);
        if (message.compare(0, field.size() + 1, field + ":") != 0) {
            std::printf("  (%s gave \"%s\")\n", test.field, message.c_str());
        }
    }
}

TESSERA_TEST(rules_distances_come_from_the_radii) {
    const Rules rules;
    TESSERA_CHECK(Near(rules.KillDistance(), 1.0f));
    TESSERA_CHECK(Near(rules.HeadOnDistance(), 1.0f));
    TESSERA_CHECK(Near(rules.EatDistance(), 0.8f));
}

TESSERA_TEST(rules_segments_follow_the_score) {
    const Rules rules;
    TESSERA_CHECK(rules.SegmentsFor(0) == 1);
    TESSERA_CHECK(rules.SegmentsFor(2) == 1);
    TESSERA_CHECK(rules.SegmentsFor(3) == 2);
    TESSERA_CHECK(rules.SegmentsFor(60) == 21);
}

TESSERA_TEST(rules_segments_are_capped) {
    const Rules rules;
    TESSERA_CHECK(rules.SegmentsFor(380) == 127);
    TESSERA_CHECK(rules.SegmentsFor(381) == 128);
    TESSERA_CHECK(rules.SegmentsFor(65535) == 128);
}

TESSERA_TEST(rules_body_length_follows_the_segments) {
    const Rules rules;
    TESSERA_CHECK(Near(rules.BodyLength(0), 0.0f));
    TESSERA_CHECK(Near(rules.BodyLength(60), 20.0f));
    TESSERA_CHECK(Near(rules.BodyLength(65535), 127.0f));
}

TESSERA_TEST(rules_max_safe_step_keeps_a_head_from_crossing_a_segment) {
    const Rules rules;
    TESSERA_CHECK(Near(rules.MaxSafeStep(), 1.0f / 12.0f, 1e-6f));
    TESSERA_CHECK(2.0f * rules.speed * rules.MaxSafeStep() <= rules.KillDistance() + 1e-6f);
}

TESSERA_TEST(rules_max_safe_step_follows_a_wide_spacing) {
    // With segments 1.95 m apart, a head that crosses the body half way between two segments is 0.975 m from
    // both, and a disc of 1.0 m covers only 0.447 m of its way there: the step has to be shorter than with a
    // close body.
    Rules rules;
    rules.spacing = 1.95f;
    TESSERA_CHECK(rules.Validate().empty());
    const float chord = 2.0f * std::sqrt(1.0f - 0.975f * 0.975f);
    TESSERA_CHECK(2.0f * rules.speed * rules.MaxSafeStep() <= chord + 1e-5f);
    TESSERA_CHECK(rules.MaxSafeStep() < Rules{}.MaxSafeStep());
}
