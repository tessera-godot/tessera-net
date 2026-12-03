// SPDX-License-Identifier: Apache-2.0
// How wide a snake is, how far it sees and how far apart things have to be to touch, as its score grows.
#include "rules/rules.hpp"
#include "test_support.hpp"

#include <cmath>
#include <cstdint>
#include <string>

using snake::Rules;

namespace {

bool Near(float a, float b, float tolerance = 1e-5f) {
    return std::fabs(a - b) <= tolerance;
}

} // namespace

TESSERA_TEST(radius_scale_starts_at_one_and_stops_at_the_maximum) {
    const Rules rules;
    TESSERA_CHECK(rules.RadiusScale(0) == 1.0f);
    TESSERA_CHECK(Near(rules.RadiusScale(rules.radius_full_score), rules.max_radius_scale));
    TESSERA_CHECK(Near(rules.RadiusScale(65535), rules.max_radius_scale));
    // The head of a new snake is the base radius, and the biggest one is the maximum times that.
    TESSERA_CHECK(Near(rules.HeadRadiusFor(0), 0.5f));
    TESSERA_CHECK(Near(rules.HeadRadiusFor(1024), 2.0f));
    TESSERA_CHECK(Near(rules.SegmentRadiusFor(1024), 2.0f));
}

TESSERA_TEST(radius_never_shrinks_and_grows_with_every_point_below_the_top) {
    const Rules rules;
    float before = rules.RadiusScale(0);
    for (uint32_t score = 1; score <= 2048; ++score) {
        const float now = rules.RadiusScale(score);
        TESSERA_CHECK(now >= before);
        TESSERA_CHECK(now <= rules.max_radius_scale);
        if (score <= rules.radius_full_score) {
            TESSERA_CHECK(now > before);
        }
        before = now;
    }
}

TESSERA_TEST(radius_follows_the_square_root) {
    // A quarter of the way to the full score is half of the way to the full size: the first points count
    // most.
    const Rules rules;
    const float expected = 1.0f + 0.5f * (rules.max_radius_scale - 1.0f);
    TESSERA_CHECK(Near(rules.RadiusScale(rules.radius_full_score / 4), expected));
    // The numbers the game starts with: 0.50 m with no points, 0.66 m with 12, 1.07 m with 150.
    TESSERA_CHECK(Near(rules.HeadRadiusFor(12), 0.66f, 0.005f));
    TESSERA_CHECK(Near(rules.HeadRadiusFor(150), 1.07f, 0.005f));
}

TESSERA_TEST(view_scale_follows_the_radius_up_to_its_maximum) {
    Rules rules;
    rules.max_view_scale = 1.5f; // the rules of the game start at 1: nobody sees further
    TESSERA_CHECK(rules.ViewScaleFor(0) == 1.0f);
    TESSERA_CHECK(Near(rules.ViewScaleFor(rules.radius_full_score), rules.max_view_scale));
    TESSERA_CHECK(Near(rules.ViewScaleFor(65535), rules.max_view_scale));
    float before = rules.ViewScaleFor(0);
    for (uint32_t score = 1; score <= 2048; ++score) {
        const float now = rules.ViewScaleFor(score);
        TESSERA_CHECK(now >= before);
        before = now;
    }
    // Half way up the size is half way up the view.
    const uint32_t halfway = 256;
    const float share = (rules.RadiusScale(halfway) - 1.0f) / (rules.max_radius_scale - 1.0f);
    TESSERA_CHECK(Near(rules.ViewScaleFor(halfway), 1.0f + (rules.max_view_scale - 1.0f) * share));
    // A game where every snake sees the same (the rules start like that) says so with a maximum of one.
    Rules same;
    TESSERA_CHECK(same.max_view_scale == 1.0f);
    for (const uint32_t score : {0u, 60u, 1024u, 65535u}) {
        TESSERA_CHECK(same.ViewScaleFor(score) == 1.0f);
    }
    // ...and so does a game where nothing grows.
    Rules flat;
    flat.max_radius_scale = 1.0f;
    TESSERA_CHECK(flat.ViewScaleFor(1024) == 1.0f && flat.RadiusScale(1024) == 1.0f);
}

TESSERA_TEST(distances_use_the_radius_of_each_snake) {
    const Rules rules;
    TESSERA_CHECK(Near(rules.KillDistanceFor(0, 0), 1.0f));
    TESSERA_CHECK(Near(rules.KillDistanceFor(1024, 0), 2.5f));
    TESSERA_CHECK(Near(rules.KillDistanceFor(0, 1024), 2.5f));
    TESSERA_CHECK(Near(rules.HeadOnDistanceFor(0, 0), 1.0f));
    TESSERA_CHECK(Near(rules.HeadOnDistanceFor(1024, 1024), 4.0f));
    TESSERA_CHECK(Near(rules.HeadOnDistanceFor(1024, 0), 2.5f));
    TESSERA_CHECK(Near(rules.HeadOnDistanceFor(0, 1024), 2.5f));
    TESSERA_CHECK(Near(rules.EatDistanceFor(0), 0.8f));
    TESSERA_CHECK(Near(rules.EatDistanceFor(1024), 2.3f));
}

TESSERA_TEST(rules_refuse_a_radius_that_cannot_work) {
    struct Case {
        const char* field;
        void (*spoil)(Rules&);
    };
    const Case cases[] = {
        {"max_radius_scale", [](Rules& r) { r.max_radius_scale = 0.5f; }},
        {"radius_full_score", [](Rules& r) { r.radius_full_score = 0; }},
        {"max_view_scale", [](Rules& r) { r.max_view_scale = 0.9f; }},
        // The observers of a snake cover a window up to twice the one of the camera, and no more.
        {"max_view_scale", [](Rules& r) { r.max_view_scale = 2.01f; }},
        {"max_view_scale", [](Rules& r) { r.max_view_scale = 5.0f; }},
    };
    for (const Case& test : cases) {
        Rules rules;
        test.spoil(rules);
        const std::string message = rules.Validate();
        const std::string field = test.field;
        TESSERA_CHECK(!message.empty() && message.compare(0, field.size() + 1, field + ":") == 0);
    }
    // One is the smallest scale that is allowed: a snake that never changes.
    Rules fixed;
    fixed.max_radius_scale = 1.0f;
    fixed.max_view_scale = 1.0f;
    TESSERA_CHECK(fixed.Validate().empty());
    Rules widest;
    widest.max_view_scale = 2.0f;
    TESSERA_CHECK(widest.Validate().empty());
    TESSERA_CHECK(Rules{}.Validate().empty());
}

TESSERA_TEST(distances_without_a_score_are_those_of_a_new_snake) {
    const Rules rules;
    TESSERA_CHECK(rules.KillDistance() == rules.KillDistanceFor(0, 0));
    TESSERA_CHECK(rules.HeadOnDistance() == rules.HeadOnDistanceFor(0, 0));
    TESSERA_CHECK(rules.EatDistance() == rules.EatDistanceFor(0));
    // The longest safe step is worked out for the smallest snakes, whatever the game lets them grow to.
    TESSERA_CHECK(Near(rules.MaxSafeStep(), 1.0f / 12.0f, 1e-6f));
    Rules flat;
    flat.max_radius_scale = 1.0f;
    TESSERA_CHECK(rules.MaxSafeStep() == flat.MaxSafeStep());
}

TESSERA_TEST(the_head_and_the_segments_grow_from_their_own_radii) {
    // With heads that are wider than segments to begin with, each keeps its own base radius at every size.
    Rules rules;
    rules.head_radius = 1.0f;
    rules.segment_radius = 0.5f;
    TESSERA_CHECK(rules.Validate().empty());
    TESSERA_CHECK(Near(rules.HeadRadiusFor(0), 1.0f) && Near(rules.SegmentRadiusFor(0), 0.5f));
    TESSERA_CHECK(Near(rules.HeadRadiusFor(1024), 4.0f) && Near(rules.SegmentRadiusFor(1024), 2.0f));
    TESSERA_CHECK(Near(rules.KillDistanceFor(1024, 0), 4.5f) && Near(rules.KillDistanceFor(0, 1024), 3.0f));
    TESSERA_CHECK(Near(rules.HeadOnDistanceFor(1024, 0), 5.0f));
}
