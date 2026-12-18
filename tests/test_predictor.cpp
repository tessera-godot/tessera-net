// SPDX-License-Identifier: Apache-2.0
// The predictor on its own: the configuration, reading the state, applying the rule to the inputs and
// replaying the ones the server has not used yet.
#include "replication_test_support.hpp"
#include "tessera/net/predictor.hpp"
#include "tessera/net/replication/property_codecs.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

using namespace tessera::net;
using namespace replication_test;

namespace {

// Property indices of the test type: a position, an angle, an integer, a bit mask and an enum.
constexpr uint32_t kPosition = 0;
constexpr uint32_t kAngle = 1;
constexpr uint32_t kHealth = 2;
constexpr uint32_t kBits = 3;
constexpr uint32_t kEnum = 4;

constexpr double kStep = 0.01;

// The quantized state of one entity of the test type, as the server would have sent it.
struct Source {
    const ReplicationSchema& schema;
    std::unique_ptr<TestColumns> columns = std::make_unique<TestColumns>();
    std::vector<uint32_t> words;

    explicit Source(const ReplicationSchema& s) : schema(s), words(s.Find(kMobType)->words, 0) {}

    const uint32_t* Set(double x, double y, double z, float yaw = 0.0f, int32_t health = 0,
                        uint8_t state = 0) {
        columns->x[0] = static_cast<float>(x);
        columns->y[0] = static_cast<float>(y);
        columns->z[0] = static_cast<float>(z);
        columns->yaw[0] = yaw;
        columns->health[0] = health;
        columns->state[0] = state;
        columns->flags[0] = 0;
        const TypeSchema* type = schema.Find(kMobType);
        for (const PropertyDescriptor& property : type->properties) {
            QuantizeProperty(property, reinterpret_cast<const std::byte*>(columns.get()), 0,
                             words.data() + property.word_offset);
        }
        return words.data();
    }
};

// What a test rule saw.
struct Seen {
    std::vector<uint8_t> first_bytes; // the first byte of each input, in the order of the calls
    std::vector<size_t> sizes;
    std::vector<double> dts;
    std::vector<size_t> state_sizes;
};

// A rule that moves x by `input[0]` times `scale` (so 1 unit per input byte with the default).
PredictionRule MoveXByInput(std::shared_ptr<Seen> seen = nullptr, double scale = 1.0) {
    return [seen, scale](std::span<double> state, std::span<const uint8_t> input, double dt) {
        if (seen) {
            seen->first_bytes.push_back(input.empty() ? 0 : input[0]);
            seen->sizes.push_back(input.size());
            seen->dts.push_back(dt);
            seen->state_sizes.push_back(state.size());
        }
        state[0] += (input.empty() ? 0.0 : static_cast<double>(input[0])) * scale;
        return true;
    };
}

PredictionConfig Config(PredictionRule rule, std::vector<uint32_t> properties = {kPosition}) {
    PredictionConfig config;
    config.entity = MakeEntity(kMobType, 1);
    config.properties = std::move(properties);
    config.rule = std::move(rule);
    config.smoothing_seconds = 0.0; // these tests look at the corrected state, not at the slide
    return config;
}

std::vector<uint8_t> Byte(uint32_t value) {
    return {static_cast<uint8_t>(value & 0xFF)};
}

bool Near(double a, double b, double tolerance) {
    return std::fabs(a - b) <= tolerance;
}

} // namespace

TESSERA_TEST(a_config_without_a_rule_an_entity_or_properties_is_refused) {
    const ReplicationSchema schema = MakeTestSchema();
    Predictor predictor(schema);
    std::string error;

    PredictionConfig no_rule = Config(nullptr);
    TESSERA_CHECK(!predictor.Configure(no_rule, &error) && !error.empty());
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Off);

    error.clear();
    PredictionConfig no_entity = Config(MoveXByInput());
    no_entity.entity = EntityId::Null();
    TESSERA_CHECK(!predictor.Configure(no_entity, &error) && !error.empty());

    error.clear();
    PredictionConfig no_properties = Config(MoveXByInput(), {});
    TESSERA_CHECK(!predictor.Configure(no_properties, &error) && !error.empty());
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Off);

    // Without somewhere to put the reason it is still refused.
    TESSERA_CHECK(!predictor.Configure(no_rule, nullptr));
    TESSERA_CHECK(predictor.Configure(Config(MoveXByInput()), nullptr));
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Waiting);
}

TESSERA_TEST(a_config_with_an_unknown_repeated_or_bits_property_is_refused) {
    const ReplicationSchema schema = MakeTestSchema();
    Predictor predictor(schema);
    std::string error;

    PredictionConfig unknown_type = Config(MoveXByInput());
    unknown_type.entity = MakeEntity(kUnknownType, 1);
    TESSERA_CHECK(!predictor.Configure(unknown_type, &error) && !error.empty());

    error.clear();
    TESSERA_CHECK(!predictor.Configure(Config(MoveXByInput(), {9}), &error) && !error.empty());
    error.clear();
    TESSERA_CHECK(!predictor.Configure(Config(MoveXByInput(), {kPosition, kPosition}), &error) &&
                  !error.empty());
    error.clear();
    TESSERA_CHECK(!predictor.Configure(Config(MoveXByInput(), {kPosition, kBits}), &error) && !error.empty());
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Off);

    // A refused configuration leaves the one that worked in place.
    TESSERA_CHECK(predictor.Configure(Config(MoveXByInput()), nullptr));
    TESSERA_CHECK(!predictor.Configure(Config(MoveXByInput(), {kBits}), &error));
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Waiting && predictor.Components() == 3);
}

TESSERA_TEST(smoothing_and_snap_outside_their_range_are_refused) {
    const ReplicationSchema schema = MakeTestSchema();
    Predictor predictor(schema);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    for (const double smoothing : {-1.0, 5.1, nan, inf, -inf}) {
        PredictionConfig config = Config(MoveXByInput());
        config.smoothing_seconds = smoothing;
        std::string error;
        TESSERA_CHECK(!predictor.Configure(config, &error) && !error.empty());
    }
    for (const double snap : {0.0, -1.0, nan, inf}) {
        PredictionConfig config = Config(MoveXByInput());
        config.snap_distance = snap;
        std::string error;
        TESSERA_CHECK(!predictor.Configure(config, &error) && !error.empty());
    }
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Off);
    for (const double smoothing : {0.0, 0.1, 5.0}) {
        PredictionConfig config = Config(MoveXByInput());
        config.smoothing_seconds = smoothing;
        TESSERA_CHECK(predictor.Configure(config, nullptr));
    }
}

TESSERA_TEST(components_are_read_from_the_quantized_words) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    const uint32_t* words = source.Set(12.345, -1.5, 987.65, 1.25f, -37, 5);
    {
        Predictor predictor(schema);
        TESSERA_CHECK(
            predictor.Configure(Config(MoveXByInput(), {kPosition, kAngle, kHealth, kEnum}), nullptr));
        TESSERA_CHECK(predictor.Components() == 6);
        TESSERA_CHECK(predictor.Reconcile(1, words, 0, 1.0 / 30.0));
        TESSERA_CHECK(predictor.Status() == PredictionStatus::Active);
        double out[6] = {};
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Near(out[0], 12.345, kStep / 2 + 1e-6) && Near(out[1], -1.5, kStep / 2 + 1e-6) &&
                      Near(out[2], 987.65, kStep / 2 + 1e-6));
        TESSERA_CHECK(Near(out[3], 1.25, 2 * 3.14159265358979 / 1024.0)); // 10 bits around the circle
        TESSERA_CHECK(out[4] == -37.0 && out[5] == 5.0);
    }
    {
        // The order of the numbers follows the order of the properties, not the order of the schema.
        Predictor predictor(schema);
        TESSERA_CHECK(predictor.Configure(Config(MoveXByInput(), {kEnum, kPosition}), nullptr));
        TESSERA_CHECK(predictor.Components() == 4);
        TESSERA_CHECK(predictor.Reconcile(1, words, 0, 1.0 / 30.0));
        double out[4] = {};
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(out[0] == 5.0 && Near(out[1], 12.345, kStep / 2 + 1e-6) &&
                      Near(out[3], 987.65, kStep / 2 + 1e-6));
    }
}

TESSERA_TEST(predict_applies_the_rule_once_with_the_input_bytes_and_dt) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    auto seen = std::make_shared<Seen>();
    TESSERA_CHECK(predictor.Configure(Config(MoveXByInput(seen)), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(10.0, 0.0, 0.0), 0, 1.0 / 30.0));
    const std::vector<uint8_t> input = {7, 9};
    TESSERA_CHECK(predictor.Predict(1, input, 0.125));
    TESSERA_CHECK(seen->first_bytes == std::vector<uint8_t>{7} && seen->sizes == std::vector<size_t>{2});
    TESSERA_CHECK(seen->dts == std::vector<double>{0.125} && seen->state_sizes == std::vector<size_t>{3});
    double out[3] = {};
    TESSERA_CHECK(predictor.Displayed(out) && Near(out[0], 17.0, kStep) && Near(out[1], 0.0, kStep));
    TESSERA_CHECK(predictor.Pending() == 1);
}

TESSERA_TEST(predict_before_the_first_state_does_nothing) {
    const ReplicationSchema schema = MakeTestSchema();
    Predictor predictor(schema);
    auto seen = std::make_shared<Seen>();
    TESSERA_CHECK(!predictor.Predict(1, Byte(1), 0.1)); // not configured
    TESSERA_CHECK(predictor.Configure(Config(MoveXByInput(seen)), nullptr));
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Waiting);
    TESSERA_CHECK(!predictor.Predict(1, Byte(1), 0.1));
    TESSERA_CHECK(seen->first_bytes.empty() && predictor.Pending() == 0);
    double out[3] = {};
    TESSERA_CHECK(!predictor.Displayed(out));
}

TESSERA_TEST(reconcile_replays_only_the_inputs_after_the_confirmed_one) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    auto seen = std::make_shared<Seen>();
    TESSERA_CHECK(predictor.Configure(Config(MoveXByInput(seen)), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(100.0, 0.0, 0.0), 0, 0.1));
    for (uint32_t sequence = 1; sequence <= 5; ++sequence) {
        TESSERA_CHECK(predictor.Predict(sequence, Byte(sequence), 0.1));
    }
    TESSERA_CHECK(predictor.Pending() == 5);
    seen->first_bytes.clear();
    // The server says its state of tick 2 has the inputs up to 3: only 4 and 5 are applied again.
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(100.0, 0.0, 0.0), 3, 0.1));
    TESSERA_CHECK((seen->first_bytes == std::vector<uint8_t>{4, 5}));
    TESSERA_CHECK(predictor.Pending() == 2);
    double out[3] = {};
    TESSERA_CHECK(predictor.Displayed(out) && Near(out[0], 109.0, kStep));
    // The same tick again is not used a second time.
    seen->first_bytes.clear();
    TESSERA_CHECK(!predictor.Reconcile(2, source.Set(500.0, 0.0, 0.0), 5, 0.1));
    TESSERA_CHECK(seen->first_bytes.empty() && predictor.Displayed(out) && Near(out[0], 109.0, kStep));
}

TESSERA_TEST(reconcile_with_confirmed_0_confirms_nothing) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    auto seen = std::make_shared<Seen>();
    TESSERA_CHECK(predictor.Configure(Config(MoveXByInput(seen)), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(100.0, 0.0, 0.0), 0, 0.1));
    for (uint32_t sequence = 1; sequence <= 5; ++sequence) {
        TESSERA_CHECK(predictor.Predict(sequence, Byte(sequence), 0.1));
    }
    seen->first_bytes.clear();
    // The server has not used any input yet: all five are applied again.
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(100.0, 0.0, 0.0), 0, 0.1));
    TESSERA_CHECK((seen->first_bytes == std::vector<uint8_t>{1, 2, 3, 4, 5}));
    TESSERA_CHECK(predictor.Pending() == 5);
    double out[3] = {};
    TESSERA_CHECK(predictor.Displayed(out) && Near(out[0], 115.0, kStep));
}

TESSERA_TEST(with_the_same_rule_the_reconciled_value_is_within_a_quantization_step) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    // One input moves x by a number that has no short binary form, like a speed times a tick.
    const double per_input = 8.0 / 30.0 * 0.9137;
    PredictionRule rule = [per_input](std::span<double> state, std::span<const uint8_t> input, double) {
        state[0] += static_cast<double>(input[0]) * per_input;
        return true;
    };
    TESSERA_CHECK(predictor.Configure(Config(rule), nullptr));
    const double start = 3.0;
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(start, 0.0, 0.0), 0, 1.0 / 30.0));
    double worst = 0.0;
    for (uint32_t sequence = 1; sequence <= 200; ++sequence) {
        TESSERA_CHECK(predictor.Predict(sequence, std::vector<uint8_t>{1}, 1.0 / 30.0));
        // The server is two inputs behind the player. Its own number is not quantized; the state it sends is.
        const uint32_t used = sequence > 2 ? sequence - 2 : 0;
        const double server_x = start + used * per_input;
        TESSERA_CHECK(predictor.Reconcile(sequence + 1, source.Set(server_x, 0.0, 0.0), used, 1.0 / 30.0));
        double out[3] = {};
        TESSERA_CHECK(predictor.Displayed(out));
        worst = std::max(worst, std::fabs(out[0] - (start + sequence * per_input)));
    }
    TESSERA_CHECK(worst < kStep);
}

TESSERA_TEST(a_confirmed_sequence_that_wraps_past_uint32_is_applied_in_order) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    auto seen = std::make_shared<Seen>();
    TESSERA_CHECK(predictor.Configure(Config(MoveXByInput(seen)), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(0.0, 0.0, 0.0), 0, 0.1));
    for (const uint32_t sequence : {0xFFFFFFFEu, 0xFFFFFFFFu, 1u, 2u}) {
        TESSERA_CHECK(predictor.Predict(sequence, Byte(sequence), 0.1));
    }
    seen->first_bytes.clear();
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(0.0, 0.0, 0.0), 0xFFFFFFFFu, 0.1));
    TESSERA_CHECK((seen->first_bytes == std::vector<uint8_t>{1, 2}));
    TESSERA_CHECK(predictor.Pending() == 2);
}

TESSERA_TEST(reset_discards_the_state_but_keeps_the_configuration) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    TESSERA_CHECK(predictor.Configure(Config(MoveXByInput()), nullptr));
    TESSERA_CHECK(predictor.Reconcile(5, source.Set(10.0, 0.0, 0.0), 0, 0.1));
    TESSERA_CHECK(predictor.Predict(1, Byte(1), 0.1));
    predictor.Reset();
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Waiting && predictor.Pending() == 0);
    double out[3] = {};
    TESSERA_CHECK(!predictor.Displayed(out) && !predictor.Predict(2, Byte(1), 0.1));
    TESSERA_CHECK(predictor.Config().entity == MakeEntity(kMobType, 1) && predictor.Components() == 3);
    // A connection that starts over has smaller ticks again: the old mark is gone as well.
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(20.0, 0.0, 0.0), 0, 0.1));
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Active);
    TESSERA_CHECK(predictor.Displayed(out) && Near(out[0], 20.0, kStep));
    predictor.Clear();
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Off);
}

namespace {

// A rule for the properties {position, angle}: the state is x, y, z and the angle. The first three bytes of
// an input move x, z and the angle by that many times a scale.
PredictionRule Scaled(double x_scale, double z_scale, double angle_scale) {
    return [=](std::span<double> state, std::span<const uint8_t> input, double) {
        const auto at = [&input](size_t i) { return i < input.size() ? static_cast<double>(input[i]) : 0.0; };
        state[0] += at(0) * x_scale;
        state[2] += at(1) * z_scale;
        state[3] += at(2) * angle_scale;
        return true;
    };
}

PredictionConfig PositionAndAngle(PredictionRule rule, double smoothing, double snap = 2.0,
                                  double longest = 0.0) {
    PredictionConfig config = Config(std::move(rule), {kPosition, kAngle});
    config.smoothing_seconds = smoothing;
    config.smoothing_max_seconds = longest;
    config.snap_distance = snap;
    return config;
}

constexpr double kDt = 1.0 / 30.0;

// The player's rule moves x by half of what the server's does. The server's state after the first input is 1
// unit further than the player's, so the error of that correction is 0.5.
struct Slide {
    Source source;
    Predictor predictor;

    explicit Slide(const ReplicationSchema& schema, double smoothing = 0.1, double snap = 2.0,
                   double longest = 0.0)
        : source(schema), predictor(schema) {
        TESSERA_CHECK(
            predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), smoothing, snap, longest), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(100.0, 0.0, 50.0), 0, kDt));
    }
    double X() const {
        double out[4] = {};
        TESSERA_CHECK(predictor.Displayed(out));
        return out[0];
    }
};

} // namespace

TESSERA_TEST(a_different_rule_gives_an_error_that_slides_to_zero_over_the_smoothing_time) {
    const ReplicationSchema schema = MakeTestSchema();
    {
        Slide slide(schema);
        TESSERA_CHECK(slide.predictor.Predict(1, std::vector<uint8_t>{1}, kDt));
        TESSERA_CHECK(Near(slide.X(), 100.5, kStep));
        TESSERA_CHECK(slide.predictor.Reconcile(2, slide.source.Set(101.0, 0.0, 50.0), 1, kDt));
        TESSERA_CHECK(Near(slide.predictor.Stats().last_error, 0.5, 0.001));
        TESSERA_CHECK(slide.predictor.Stats().reconciliations == 2 && slide.predictor.Stats().snaps == 0);
        // What was shown does not jump: the correction starts from it.
        TESSERA_CHECK(Near(slide.X(), 100.5, 0.002));
        const double expected[] = {100.625, 100.75, 100.875, 101.0};
        double previous = slide.X();
        for (const double want : expected) {
            slide.predictor.Advance(0.025);
            const double now = slide.X();
            TESSERA_CHECK(Near(now, want, 0.002));
            TESSERA_CHECK(now >= previous - 1e-9 && now <= 101.0 + 0.002); // never past the corrected value
            previous = now;
        }
        slide.predictor.Advance(0.025); // and it stays there
        TESSERA_CHECK(Near(slide.X(), 101.0, 0.002));
    }
    {
        // A correction that arrives in the middle of a slide starts from what is being shown.
        Slide slide(schema);
        TESSERA_CHECK(slide.predictor.Predict(1, std::vector<uint8_t>{1}, kDt));
        TESSERA_CHECK(slide.predictor.Reconcile(2, slide.source.Set(101.0, 0.0, 50.0), 1, kDt));
        slide.predictor.Advance(0.05); // half way: 100.75
        TESSERA_CHECK(Near(slide.X(), 100.75, 0.002));
        TESSERA_CHECK(slide.predictor.Predict(2, std::vector<uint8_t>{1}, kDt)); // 101.5, less what is left
        TESSERA_CHECK(Near(slide.X(), 101.25, 0.002));
        TESSERA_CHECK(slide.predictor.Reconcile(3, slide.source.Set(102.0, 0.0, 50.0), 2, kDt));
        TESSERA_CHECK(Near(slide.predictor.Stats().last_error, 0.75, 0.001));
        TESSERA_CHECK(Near(slide.X(), 101.25, 0.002)); // no jump
        slide.predictor.Advance(0.1);
        TESSERA_CHECK(Near(slide.X(), 102.0, 0.002));
    }
}

TESSERA_TEST(an_error_above_the_snap_distance_is_zeroed_at_once_and_counted) {
    const ReplicationSchema schema = MakeTestSchema();
    struct Outcome {
        double error;
        uint64_t snaps;
        double x;
        double z;
    };
    const auto run = [&schema](double snap, uint8_t x_input, uint8_t z_input) {
        Source source(schema);
        Predictor predictor(schema);
        TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 1.0), 0.1, snap), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(100.0, 0.0, 50.0), 0, kDt));
        TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{x_input, z_input, 1}, kDt));
        // The server moved x and z by the full input and did not turn at all.
        TESSERA_CHECK(predictor.Reconcile(2, source.Set(100.0 + x_input, 0.0, 50.0 + z_input, 0.0f), 1, kDt));
        double shown[4] = {};
        TESSERA_CHECK(predictor.Displayed(shown));
        return Outcome{predictor.Stats().last_error, predictor.Stats().snaps, shown[0], shown[2]};
    };
    // Half of (3, 4) is (1.5, 2): the error is 2.5, above 2. The angle is wrong by a whole radian, which is
    // not a distance and does not count.
    {
        const Outcome far = run(2.0, 3, 4);
        TESSERA_CHECK(Near(far.error, 2.5, 0.01));
        TESSERA_CHECK(far.snaps == 1);
        // Already at the corrected value.
        TESSERA_CHECK(Near(far.x, 103.0, 0.002) && Near(far.z, 54.0, 0.002));
    }
    // Half of (1, 1) is (0.5, 0.5): 0.71 slides.
    {
        const Outcome near = run(2.0, 1, 1);
        TESSERA_CHECK(Near(near.error, std::sqrt(0.5), 0.01));
        TESSERA_CHECK(near.snaps == 0);
        TESSERA_CHECK(Near(near.x, 100.5, 0.002) && Near(near.z, 50.5, 0.002)); // still where it was shown
    }
    // The limit itself slides; anything a little under it jumps. The error is read first, with room to spare.
    const double measured = run(100.0, 3, 4).error;
    TESSERA_CHECK(run(measured, 3, 4).snaps == 0);
    TESSERA_CHECK(run(std::nextafter(measured, 0.0), 3, 4).snaps == 1);
}

TESSERA_TEST(smoothing_of_zero_seconds_corrects_at_once) {
    const ReplicationSchema schema = MakeTestSchema();
    Slide slide(schema, 0.0);
    TESSERA_CHECK(slide.predictor.Predict(1, std::vector<uint8_t>{1}, kDt));
    TESSERA_CHECK(Near(slide.X(), 100.5, kStep));
    TESSERA_CHECK(slide.predictor.Reconcile(2, slide.source.Set(101.0, 0.0, 50.0), 1, kDt));
    TESSERA_CHECK(Near(slide.X(), 101.0, 0.002));
    TESSERA_CHECK(Near(slide.predictor.Stats().last_error, 0.5, 0.001) && slide.predictor.Stats().snaps == 0);
}

TESSERA_TEST(a_slide_ends_exactly_at_the_predicted_value) {
    const ReplicationSchema schema = MakeTestSchema();
    Slide slide(schema);
    Slide twin(schema, 0.0); // the same inputs, corrected at once: the value the slide has to end at
    for (Slide* s : {&slide, &twin}) {
        TESSERA_CHECK(s->predictor.Predict(1, std::vector<uint8_t>{1}, kDt));
        TESSERA_CHECK(s->predictor.Reconcile(2, s->source.Set(101.0, 0.0, 50.0), 1, kDt));
    }
    slide.predictor.Advance(0.04);
    const double middle = slide.X();
    TESSERA_CHECK(middle > 100.5 && middle < 101.0);
    // Time that does not make sense changes nothing.
    slide.predictor.Advance(-1.0);
    slide.predictor.Advance(std::numeric_limits<double>::quiet_NaN());
    slide.predictor.Advance(-std::numeric_limits<double>::infinity());
    TESSERA_CHECK(slide.X() == middle);
    slide.predictor.Advance(10.0);
    TESSERA_CHECK(slide.X() == twin.X());
    slide.predictor.Advance(1e9);
    TESSERA_CHECK(slide.X() == twin.X());
}

TESSERA_TEST(a_full_history_pauses_jumps_and_resumes_at_the_next_reconcile) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    auto seen = std::make_shared<Seen>();
    PredictionConfig config = Config(MoveXByInput(seen));
    config.smoothing_seconds = 0.1;
    TESSERA_CHECK(predictor.Configure(config, nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(10.0, 0.0, 0.0), 0, kDt));
    for (uint32_t sequence = 1; sequence <= Predictor::kHistoryCapacity; ++sequence) {
        TESSERA_CHECK(predictor.Predict(sequence, Byte(1), kDt));
    }
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Active);
    TESSERA_CHECK(predictor.Pending() == Predictor::kHistoryCapacity);
    const size_t calls = seen->first_bytes.size();
    // One more with nothing confirmed does not fit.
    TESSERA_CHECK(!predictor.Predict(Predictor::kHistoryCapacity + 1, Byte(1), kDt));
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Paused);
    TESSERA_CHECK(predictor.Stats().history_overflows == 1);
    TESSERA_CHECK(predictor.Pending() == 0 && seen->first_bytes.size() == calls); // the rule did not run
    double out[3] = {};
    TESSERA_CHECK(!predictor.Displayed(out)); // the game falls back to what the server says
    for (uint32_t i = 0; i < 1000; ++i) {
        TESSERA_CHECK(!predictor.Predict(100 + i, Byte(1), kDt));
        TESSERA_CHECK(predictor.Pending() <= Predictor::kHistoryCapacity);
    }
    TESSERA_CHECK(predictor.Stats().history_overflows == 1 && seen->first_bytes.size() == calls);
    // A state that is not newer than the last one seen does not start it again.
    TESSERA_CHECK(!predictor.Reconcile(1, source.Set(40.0, 0.0, 0.0), 0, kDt));
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Paused);
    // The next state of the server starts it again, from that state.
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(55.0, 0.0, 0.0), 1000, kDt));
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Active && predictor.Pending() == 0);
    TESSERA_CHECK(predictor.Displayed(out) && Near(out[0], 55.0, kStep));
    TESSERA_CHECK(predictor.Predict(2000, Byte(2), kDt));
    TESSERA_CHECK(predictor.Displayed(out) && Near(out[0], 57.0, kStep));
}

TESSERA_TEST(a_rule_that_returns_false_stops_the_prediction) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    {
        Predictor predictor(schema);
        PredictionRule refuses = [](std::span<double>, std::span<const uint8_t>, double) { return false; };
        TESSERA_CHECK(predictor.Configure(Config(refuses), nullptr));
        // No inputs yet: nothing to refuse.
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(1.0, 0.0, 0.0), 0, kDt));
        TESSERA_CHECK(!predictor.Predict(1, Byte(1), kDt));
        TESSERA_CHECK(predictor.Status() == PredictionStatus::Failed && predictor.Stats().rule_failures == 1);
        double out[3] = {};
        TESSERA_CHECK(!predictor.Displayed(out));
        TESSERA_CHECK(!predictor.Predict(2, Byte(1), kDt));
        TESSERA_CHECK(!predictor.Reconcile(2, source.Set(2.0, 0.0, 0.0), 0, kDt));
        TESSERA_CHECK(predictor.Stats().rule_failures == 1); // counted once
        predictor.Reset();                                   // a new connection does not bring it back
        TESSERA_CHECK(predictor.Status() == PredictionStatus::Failed);
        // Only configuring again does.
        TESSERA_CHECK(predictor.Configure(Config(MoveXByInput()), nullptr));
        TESSERA_CHECK(predictor.Status() == PredictionStatus::Waiting &&
                      predictor.Stats().rule_failures == 0);
    }
    {
        // A rule that works for the input and fails when a reconciliation applies it again.
        Predictor predictor(schema);
        auto calls = std::make_shared<int>(0);
        PredictionRule second_time_fails = [calls](std::span<double> state, std::span<const uint8_t>,
                                                   double) {
            state[0] += 1.0;
            return ++*calls < 2;
        };
        TESSERA_CHECK(predictor.Configure(Config(second_time_fails), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(1.0, 0.0, 0.0), 0, kDt));
        TESSERA_CHECK(predictor.Predict(1, Byte(1), kDt));
        TESSERA_CHECK(!predictor.Reconcile(2, source.Set(1.0, 0.0, 0.0), 0, kDt));
        TESSERA_CHECK(predictor.Status() == PredictionStatus::Failed && predictor.Stats().rule_failures == 1);
    }
}

TESSERA_TEST(a_rule_that_throws_is_caught_and_stops_the_prediction) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    for (const int kind : {0, 1}) {
        Predictor predictor(schema);
        PredictionRule throws = [kind](std::span<double>, std::span<const uint8_t>, double) -> bool {
            if (kind == 0) {
                throw std::runtime_error("the rule broke");
            }
            throw 42;
        };
        TESSERA_CHECK(predictor.Configure(Config(throws), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(1.0, 0.0, 0.0), 0, kDt));
        bool escaped = false;
        try {
            TESSERA_CHECK(!predictor.Predict(1, Byte(1), kDt));
        } catch (...) {
            escaped = true;
        }
        TESSERA_CHECK(!escaped);
        TESSERA_CHECK(predictor.Status() == PredictionStatus::Failed && predictor.Stats().rule_failures == 1);
    }
    // And during a reconciliation.
    Predictor predictor(schema);
    auto calls = std::make_shared<int>(0);
    PredictionRule later = [calls](std::span<double>, std::span<const uint8_t>, double) -> bool {
        if (++*calls > 1) {
            throw std::runtime_error("the rule broke");
        }
        return true;
    };
    TESSERA_CHECK(predictor.Configure(Config(later), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(1.0, 0.0, 0.0), 0, kDt));
    TESSERA_CHECK(predictor.Predict(1, Byte(1), kDt));
    bool escaped = false;
    try {
        TESSERA_CHECK(!predictor.Reconcile(2, source.Set(1.0, 0.0, 0.0), 0, kDt));
    } catch (...) {
        escaped = true;
    }
    TESSERA_CHECK(!escaped && predictor.Status() == PredictionStatus::Failed);
}

TESSERA_TEST(a_rule_that_leaves_a_number_that_is_not_finite_stops_the_prediction) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    const double inf = std::numeric_limits<double>::infinity();
    for (const double bad : {std::numeric_limits<double>::quiet_NaN(), inf, -inf}) {
        Predictor predictor(schema);
        PredictionRule rule = [bad](std::span<double> state, std::span<const uint8_t>, double) {
            state[1] = bad; // the y component, not the one a test would look at first
            return true;    // and it says all is well
        };
        TESSERA_CHECK(predictor.Configure(Config(rule), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(1.0, 0.0, 0.0), 0, kDt));
        TESSERA_CHECK(!predictor.Predict(1, Byte(1), kDt));
        TESSERA_CHECK(predictor.Status() == PredictionStatus::Failed && predictor.Stats().rule_failures == 1);
        double out[3] = {};
        TESSERA_CHECK(!predictor.Displayed(out));
    }
    // The same during a reconciliation: a rule that turns bad on its second call.
    Predictor predictor(schema);
    auto calls = std::make_shared<int>(0);
    PredictionRule later = [calls](std::span<double> state, std::span<const uint8_t>, double) {
        if (++*calls > 1) {
            state[0] = std::numeric_limits<double>::quiet_NaN();
        }
        return true;
    };
    TESSERA_CHECK(predictor.Configure(Config(later), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(1.0, 0.0, 0.0), 0, kDt));
    TESSERA_CHECK(predictor.Predict(1, Byte(1), kDt));
    TESSERA_CHECK(!predictor.Reconcile(2, source.Set(1.0, 0.0, 0.0), 0, kDt));
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Failed);
}

TESSERA_TEST(the_settings_can_change_without_restarting_the_prediction) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    TESSERA_CHECK(!predictor.SetSettings(0.2, 1.0, nullptr)); // nothing is set yet
    TESSERA_CHECK(predictor.Configure(Config(MoveXByInput()), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(10.0, 0.0, 0.0), 0, kDt));
    TESSERA_CHECK(predictor.Predict(1, Byte(3), kDt));
    std::string error;
    TESSERA_CHECK(!predictor.SetSettings(-1.0, 1.0, &error) && !error.empty());
    TESSERA_CHECK(!predictor.SetSettings(0.2, 0.0, nullptr));
    TESSERA_CHECK(predictor.Config().smoothing_seconds == 0.0 && predictor.Config().snap_distance == 2.0);
    TESSERA_CHECK(predictor.SetSettings(0.2, 1.0, nullptr));
    TESSERA_CHECK(predictor.Config().smoothing_seconds == 0.2 && predictor.Config().snap_distance == 1.0);
    // The state and the history are as they were.
    TESSERA_CHECK(predictor.Status() == PredictionStatus::Active && predictor.Pending() == 1);
    double out[3] = {};
    TESSERA_CHECK(predictor.Displayed(out) && Near(out[0], 13.0, kStep));
}

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kAngleStep = 2.0 * kPi / 1024.0; // the angle of the test type has 10 bits

// How far apart two angles are around the circle (0 to pi), whatever turns they are written with.
double Circular(double a, double b) {
    return std::fabs(std::remainder(a - b, 2.0 * kPi));
}

} // namespace

TESSERA_TEST(an_angle_error_slides_instead_of_jumping) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.1), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(0.0, 0.0, 0.0, 1.0f), 0, kDt));
    TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{0, 0, 0}, kDt));
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(0.0, 0.0, 0.0, 1.2f), 1, kDt));
    double out[4] = {};
    TESSERA_CHECK(predictor.Displayed(out));
    TESSERA_CHECK(Circular(out[3], 1.0) <= kAngleStep); // what was shown does not jump
    double previous = out[3];
    const double expected[] = {1.05, 1.1, 1.15, 1.2};
    for (const double want : expected) {
        predictor.Advance(0.025);
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Near(out[3], want, kAngleStep));
        TESSERA_CHECK(out[3] >= previous - 1e-9); // it only goes towards the corrected angle
        previous = out[3];
    }
    predictor.Advance(0.025); // and it stays there
    TESSERA_CHECK(predictor.Displayed(out));
    TESSERA_CHECK(Near(out[3], 1.2, kAngleStep));
}

TESSERA_TEST(an_angle_goes_the_short_way_round_across_the_wrap) {
    const ReplicationSchema schema = MakeTestSchema();
    // From just under a whole turn to just over zero is 0.18 radians on, not 6.1 back.
    const struct {
        float from;
        float to;
    } cases[] = {{6.2f, 0.1f}, {0.1f, 6.2f}};
    for (const auto& turn : cases) {
        Source source(schema);
        Predictor predictor(schema);
        TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.1), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(0.0, 0.0, 0.0, turn.from), 0, kDt));
        TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{0, 0, 0}, kDt));
        TESSERA_CHECK(predictor.Reconcile(2, source.Set(0.0, 0.0, 0.0, turn.to), 1, kDt));
        double out[4] = {};
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Circular(out[3], turn.from) <= kAngleStep);
        double distance = Circular(out[3], turn.to);
        for (int i = 0; i < 10; ++i) {
            predictor.Advance(0.01);
            TESSERA_CHECK(predictor.Displayed(out));
            TESSERA_CHECK(Circular(out[3], turn.to) <= distance + 1e-9); // it never gets further
            distance = Circular(out[3], turn.to);
            // The long way would pass through the middle of the circle.
            TESSERA_CHECK(out[3] < 1.0 || out[3] > 5.0);
        }
        TESSERA_CHECK(Circular(out[3], turn.to) <= kAngleStep);
    }
}

TESSERA_TEST(the_step_at_the_end_of_a_turn_is_bounded) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    // The player's rule turns 0.05 radians for each input; the server turned 0.12 more than that by the time
    // it used all of them: what is left of a turn that was still on its way.
    TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.05), 0.1), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(0.0, 0.0, 0.0, 1.0f), 0, kDt));
    for (uint32_t sequence = 1; sequence <= 10; ++sequence) {
        TESSERA_CHECK(predictor.Predict(sequence, std::vector<uint8_t>{0, 0, 1}, kDt));
    }
    double out[4] = {};
    TESSERA_CHECK(predictor.Displayed(out));
    const double first = out[3];
    TESSERA_CHECK(Near(first, 1.5, kAngleStep));
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(0.0, 0.0, 0.0, 1.62f), 10, kDt));
    TESSERA_CHECK(predictor.Displayed(out));
    double previous = out[3];
    double largest = Circular(out[3], first);
    double travelled = largest;
    for (int frame = 0; frame < 10; ++frame) {
        predictor.Advance(1.0 / 60.0);
        TESSERA_CHECK(predictor.Displayed(out));
        const double step = Circular(out[3], previous);
        largest = std::max(largest, step);
        travelled += step;
        previous = out[3];
    }
    // 0.12 radians over 0.1 seconds, shown 60 times a second: 0.02 a frame, and not 0.12 at once.
    TESSERA_CHECK(largest <= 0.12 * (1.0 / 60.0) / 0.1 + kAngleStep);
    TESSERA_CHECK(Near(travelled, 0.12, kAngleStep));
    TESSERA_CHECK(Near(out[3], 1.62, kAngleStep));
}

TESSERA_TEST(smoothing_an_angle_does_not_change_the_positions) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor with_angle(schema);
    Predictor without(schema);
    TESSERA_CHECK(with_angle.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.05), 0.1), nullptr));
    PredictionConfig only_positions = Config(
        [](std::span<double> state, std::span<const uint8_t> input, double) {
            state[0] += static_cast<double>(input[0]) * 0.5;
            state[2] += static_cast<double>(input[1]) * 0.5;
            return true;
        },
        {kPosition});
    only_positions.smoothing_seconds = 0.1;
    TESSERA_CHECK(without.Configure(only_positions, nullptr));
    const uint32_t* first = source.Set(10.0, 0.0, 20.0, 1.0f);
    TESSERA_CHECK(with_angle.Reconcile(1, first, 0, kDt));
    TESSERA_CHECK(without.Reconcile(1, first, 0, kDt));
    uint64_t tick = 1;
    for (uint32_t step = 1; step <= 30; ++step) {
        const std::vector<uint8_t> input = {static_cast<uint8_t>(step % 5), static_cast<uint8_t>(step % 3),
                                            static_cast<uint8_t>(step % 2)};
        TESSERA_CHECK(with_angle.Predict(step, input, kDt));
        TESSERA_CHECK(without.Predict(step, input, kDt));
        if (step % 3 == 0) {
            // A server that disagrees by different amounts, once by far more than the snap distance.
            const double extra = step == 21 ? 4.0 : 0.3 * static_cast<double>(step % 4);
            const uint32_t* state = source.Set(10.0 + 0.8 * step + extra, 0.0, 20.0 + 0.4 * step,
                                               0.2f * static_cast<float>(step % 7));
            ++tick;
            TESSERA_CHECK(with_angle.Reconcile(tick, state, step - 1, kDt));
            TESSERA_CHECK(without.Reconcile(tick, state, step - 1, kDt));
        }
        with_angle.Advance(0.017);
        without.Advance(0.017);
        double a[4] = {};
        double b[3] = {};
        TESSERA_CHECK(with_angle.Displayed(a) && without.Displayed(b));
        TESSERA_CHECK(a[0] == b[0] && a[1] == b[1] && a[2] == b[2]);
        TESSERA_CHECK(with_angle.Stats().last_error == without.Stats().last_error);
        TESSERA_CHECK(with_angle.Stats().snaps == without.Stats().snaps);
    }
    TESSERA_CHECK(with_angle.Stats().snaps >= 1 &&
                  with_angle.Stats().snaps < with_angle.Stats().reconciliations);
}

TESSERA_TEST(a_snap_jumps_the_angle_too_and_an_angle_alone_never_snaps) {
    const ReplicationSchema schema = MakeTestSchema();
    {
        Source source(schema);
        Predictor predictor(schema);
        TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.1, 2.0), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(100.0, 0.0, 50.0, 1.0f), 0, kDt));
        TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{5, 0, 0}, kDt));
        // The position is 2.5 off, and the angle a whole radian: both are at the server's value at once.
        TESSERA_CHECK(predictor.Reconcile(2, source.Set(105.0, 0.0, 50.0, 2.0f), 1, kDt));
        TESSERA_CHECK(predictor.Stats().snaps == 1);
        double out[4] = {};
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Near(out[0], 105.0, 0.002));
        TESSERA_CHECK(Circular(out[3], 2.0) <= kAngleStep);
    }
    {
        // An angle that is far off, with the position right, slides: it is never a reason to jump.
        Source source(schema);
        Predictor predictor(schema);
        TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.1, 2.0), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(100.0, 0.0, 50.0, 0.5f), 0, kDt));
        TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{0, 0, 0}, kDt));
        TESSERA_CHECK(predictor.Reconcile(2, source.Set(100.0, 0.0, 50.0, 3.5f), 1, kDt));
        TESSERA_CHECK(predictor.Stats().snaps == 0);
        double out[4] = {};
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Circular(out[3], 0.5) <= kAngleStep);
        predictor.Advance(0.05);
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Near(out[3], 2.0, kAngleStep));
    }
}

TESSERA_TEST(integers_and_enums_still_change_at_once_while_an_angle_slides) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    PredictionConfig config = PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.1);
    config.properties = {kPosition, kAngle, kHealth, kEnum};
    TESSERA_CHECK(predictor.Configure(config, nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(0.0, 0.0, 0.0, 1.0f, 10, 1), 0, kDt));
    TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{0, 0, 0}, kDt));
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(0.0, 0.0, 0.0, 1.5f, 20, 3), 1, kDt));
    double out[6] = {};
    TESSERA_CHECK(predictor.Displayed(out));
    TESSERA_CHECK(out[4] == 20.0 && out[5] == 3.0);
    TESSERA_CHECK(Circular(out[3], 1.0) <= kAngleStep);
    predictor.Advance(0.05);
    TESSERA_CHECK(predictor.Displayed(out));
    TESSERA_CHECK(out[4] == 20.0 && out[5] == 3.0);
    TESSERA_CHECK(Near(out[3], 1.25, kAngleStep)); // still in the middle
}

TESSERA_TEST(a_correction_in_the_middle_of_an_angle_slide_starts_from_what_is_shown) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.1), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(0.0, 0.0, 0.0, 3.0f), 0, kDt));
    TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{0, 0, 0}, kDt));
    // The corrected angle is past half a turn.
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(0.0, 0.0, 0.0, 3.4f), 1, kDt));
    predictor.Advance(0.05);
    double out[4] = {};
    TESSERA_CHECK(predictor.Displayed(out));
    TESSERA_CHECK(Near(out[3], 3.2, kAngleStep));
    const double before = out[3];
    TESSERA_CHECK(predictor.Predict(2, std::vector<uint8_t>{0, 0, 0}, kDt));
    TESSERA_CHECK(predictor.Reconcile(3, source.Set(0.0, 0.0, 0.0, 3.8f), 2, kDt));
    TESSERA_CHECK(predictor.Displayed(out));
    TESSERA_CHECK(Circular(out[3], before) <= kAngleStep); // no jump
    predictor.Advance(1.0);
    TESSERA_CHECK(predictor.Displayed(out));
    TESSERA_CHECK(Circular(out[3], 3.8) <= kAngleStep);
}

TESSERA_TEST(smoothing_of_zero_seconds_corrects_the_angle_at_once) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.0), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(0.0, 0.0, 0.0, 1.0f), 0, kDt));
    TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{0, 0, 0}, kDt));
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(0.0, 0.0, 0.0, 1.2f), 1, kDt));
    double out[4] = {};
    TESSERA_CHECK(predictor.Displayed(out));
    TESSERA_CHECK(Near(out[3], 1.2, kAngleStep));
}

namespace {

// What the correction of an x that is `gap` off (the player's rule goes half of what the server does) shows
// `seconds` after it began, and where it ends.
struct Fade {
    Slide slide;
    double from = 0.0;
    double to = 0.0;
    double error = 0.0;

    Fade(const ReplicationSchema& schema, double smoothing, double longest, double snap, uint8_t input)
        : slide(schema, smoothing, snap, longest) {
        TESSERA_CHECK(slide.predictor.Predict(1, std::vector<uint8_t>{input}, kDt));
        from = slide.X();
        TESSERA_CHECK(slide.predictor.Reconcile(2, slide.source.Set(100.0 + input, 0.0, 50.0), 1, kDt));
        to = 100.0 + input;
        error = slide.predictor.Stats().last_error;
    }
    // Where the correction is when `fraction` of the way: what is shown there if the time is the one
    // expected.
    double At(double fraction) const {
        return from + (to - from) * fraction;
    }
};

// The time a correction takes for an error, by the formula of the settings.
double ExpectedSeconds(double smoothing, double longest, double snap, double error) {
    return smoothing + (longest - smoothing) * std::min(1.0, error / snap);
}

} // namespace

TESSERA_TEST(the_longest_smoothing_time_is_checked) {
    const ReplicationSchema schema = MakeTestSchema();
    TESSERA_CHECK(PredictionConfig{}.smoothing_max_seconds == 0.0);
    const double inf = std::numeric_limits<double>::infinity();
    {
        Predictor predictor(schema);
        for (const double bad : {-1.0, 5.1, std::numeric_limits<double>::quiet_NaN(), inf, -inf, 0.3}) {
            PredictionConfig config = Config(MoveXByInput());
            config.smoothing_seconds = 0.4;
            config.smoothing_max_seconds = bad; // 0.3 is below the smoothing time
            std::string error;
            TESSERA_CHECK(!predictor.Configure(config, &error) && !error.empty());
            TESSERA_CHECK(predictor.Status() == PredictionStatus::Off);
        }
        for (const double good : {0.0, 0.4, 5.0}) {
            PredictionConfig config = Config(MoveXByInput());
            config.smoothing_seconds = 0.4;
            config.smoothing_max_seconds = good;
            TESSERA_CHECK(predictor.Configure(config, nullptr));
            TESSERA_CHECK(predictor.Config().smoothing_max_seconds == good);
        }
    }
    {
        Predictor predictor(schema);
        TESSERA_CHECK(!predictor.SetSettings(0.1, 0.5, 2.0, nullptr)); // nothing is set yet
        PredictionConfig config = Config(MoveXByInput());
        config.smoothing_seconds = 0.1;
        config.smoothing_max_seconds = 0.5;
        TESSERA_CHECK(predictor.Configure(config, nullptr));
        for (const double bad : {-1.0, 5.1, std::numeric_limits<double>::quiet_NaN(), inf, -inf}) {
            std::string error;
            TESSERA_CHECK(!predictor.SetSettings(0.1, bad, 2.0, &error) && !error.empty());
        }
        std::string error;
        TESSERA_CHECK(!predictor.SetSettings(0.4, 0.3, 2.0, &error) &&
                      !error.empty()); // below the smoothing time
        TESSERA_CHECK(predictor.Config().smoothing_seconds == 0.1 &&
                      predictor.Config().smoothing_max_seconds == 0.5 &&
                      predictor.Config().snap_distance == 2.0);
        TESSERA_CHECK(predictor.SetSettings(0.2, 3.0, 1.5, nullptr));
        TESSERA_CHECK(predictor.Config().smoothing_seconds == 0.2 &&
                      predictor.Config().smoothing_max_seconds == 3.0 &&
                      predictor.Config().snap_distance == 1.5);
        TESSERA_CHECK(
            predictor.SetSettings(3.0, 3.0, 1.5, nullptr)); // as long as the smoothing time is allowed
        TESSERA_CHECK(predictor.SetSettings(0.2, 3.0, 1.5, nullptr));
        // The settings of three numbers keep the longest time that is set.
        TESSERA_CHECK(predictor.SetSettings(0.25, 1.0, nullptr));
        TESSERA_CHECK(predictor.Config().smoothing_seconds == 0.25 &&
                      predictor.Config().smoothing_max_seconds == 3.0 &&
                      predictor.Config().snap_distance == 1.0);
        // ...and refuse a smoothing time above it, saying why.
        error.clear();
        TESSERA_CHECK(!predictor.SetSettings(3.5, 1.0, &error) && !error.empty());
        TESSERA_CHECK(predictor.Config().smoothing_seconds == 0.25);
        // The default, 0, means the same as the smoothing time, so any smoothing time goes with it.
        TESSERA_CHECK(predictor.SetSettings(0.1, 0.0, 1.0, nullptr));
        TESSERA_CHECK(predictor.SetSettings(4.0, 1.0, nullptr));
        TESSERA_CHECK(predictor.Config().smoothing_max_seconds == 0.0);
    }
}

TESSERA_TEST(with_the_default_the_corrections_are_the_ones_they_were) {
    const ReplicationSchema schema = MakeTestSchema();
    // The numbers of a slide of 0.1 seconds, with the longest time the same as the smoothing time.
    {
        Slide slide(schema, 0.1, 2.0, 0.1);
        TESSERA_CHECK(slide.predictor.Predict(1, std::vector<uint8_t>{1}, kDt));
        TESSERA_CHECK(slide.predictor.Reconcile(2, slide.source.Set(101.0, 0.0, 50.0), 1, kDt));
        const double expected[] = {100.625, 100.75, 100.875, 101.0};
        for (const double want : expected) {
            slide.predictor.Advance(0.025);
            TESSERA_CHECK(Near(slide.X(), want, 0.002));
        }
    }
    // The same corrections with 0 and with the smoothing time as the longest: the same numbers to the last
    // bit, and what a plain slide from what was shown to what is corrected gives.
    for (const double longest : {0.0, 0.1}) {
        Fade fade(schema, 0.1, longest, 2.0, 2);
        Fade twin(schema, 0.0, 0.0, 2.0, 2); // corrected at once
        double elapsed = 0.0;
        for (const double step : {0.02, 0.03, 0.03, 0.02, 0.05}) {
            fade.slide.predictor.Advance(step);
            elapsed += step;
            TESSERA_CHECK(Near(fade.slide.X(),
                               fade.from + (twin.slide.X() - fade.from) * std::min(1.0, elapsed / 0.1),
                               1e-9));
        }
    }
    // Two predictors that differ only in the longest time (0 and the smoothing time) show the same numbers at
    // every step of a long run of corrections that arrive before the last has faded.
    Source source(schema);
    Predictor by_default(schema);
    Predictor explicit_time(schema);
    PredictionConfig config = PositionAndAngle(Scaled(0.5, 0.5, 0.05), 0.1);
    TESSERA_CHECK(by_default.Configure(config, nullptr));
    config.smoothing_max_seconds = 0.1;
    TESSERA_CHECK(explicit_time.Configure(config, nullptr));
    const uint32_t* first = source.Set(10.0, 0.0, 20.0, 1.0f);
    TESSERA_CHECK(by_default.Reconcile(1, first, 0, kDt));
    TESSERA_CHECK(explicit_time.Reconcile(1, first, 0, kDt));
    uint64_t tick = 1;
    for (uint32_t step = 1; step <= 40; ++step) {
        const std::vector<uint8_t> input = {static_cast<uint8_t>(step % 5), static_cast<uint8_t>(step % 3),
                                            static_cast<uint8_t>(step % 2)};
        TESSERA_CHECK(by_default.Predict(step, input, kDt));
        TESSERA_CHECK(explicit_time.Predict(step, input, kDt));
        if (step % 2 == 0) {
            const double extra = step == 30 ? 4.0 : 0.2 * static_cast<double>(step % 5);
            const uint32_t* state = source.Set(10.0 + 0.8 * step + extra, 0.0, 20.0 + 0.4 * step,
                                               0.3f * static_cast<float>(step % 5));
            ++tick;
            TESSERA_CHECK(by_default.Reconcile(tick, state, step - 1, kDt));
            TESSERA_CHECK(explicit_time.Reconcile(tick, state, step - 1, kDt));
        }
        const double advance = 0.004 * static_cast<double>(1 + step % 7);
        by_default.Advance(advance);
        explicit_time.Advance(advance);
        double a[4] = {};
        double b[4] = {};
        TESSERA_CHECK(by_default.Displayed(a) && explicit_time.Displayed(b));
        TESSERA_CHECK(a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3]);
    }
}

TESSERA_TEST(a_bigger_error_takes_longer_to_fade) {
    const ReplicationSchema schema = MakeTestSchema();
    // 0.1 seconds for an error of 0, 0.5 for one as big as the snap distance (2), in proportion.
    for (const int input : {1, 2, 3}) {
        Fade fade(schema, 0.1, 0.5, 2.0, static_cast<uint8_t>(input));
        const double seconds = ExpectedSeconds(0.1, 0.5, 2.0, fade.error);
        TESSERA_CHECK(Near(fade.error, 0.5 * input, 0.01));
        TESSERA_CHECK(fade.slide.predictor.Stats().snaps == 0);
        fade.slide.predictor.Advance(seconds / 2.0);
        TESSERA_CHECK(Near(fade.slide.X(), fade.At(0.5), 0.003)); // half way: it fades in a straight line
        fade.slide.predictor.Advance(seconds / 2.0 - 0.02);
        TESSERA_CHECK(std::fabs(fade.slide.X() - fade.to) > 0.01); // and it is not over yet
        fade.slide.predictor.Advance(0.021);
        TESSERA_CHECK(Near(fade.slide.X(), fade.to, 0.002));
    }
    // An error as big as the snap distance takes the longest time and still slides.
    const double limit = Fade(schema, 0.1, 0.5, 100.0, 4).error;
    {
        Fade fade(schema, 0.1, 0.5, limit, 4);
        TESSERA_CHECK(fade.slide.predictor.Stats().snaps == 0);
        fade.slide.predictor.Advance(0.48);
        TESSERA_CHECK(std::fabs(fade.slide.X() - fade.to) > 0.01);
        fade.slide.predictor.Advance(0.021);
        TESSERA_CHECK(Near(fade.slide.X(), fade.to, 0.002));
    }
    // Above it, the position jumps and there is nothing to fade.
    {
        Fade fade(schema, 0.1, 0.5, 2.0, 5);
        TESSERA_CHECK(fade.slide.predictor.Stats().snaps == 1);
        TESSERA_CHECK(Near(fade.slide.X(), fade.to, 0.002));
    }
}

TESSERA_TEST(a_small_error_stays_as_quick_as_the_smoothing_time) {
    const ReplicationSchema schema = MakeTestSchema();
    Slide slide(schema, 0.1, 2.0, 0.5);
    TESSERA_CHECK(slide.predictor.Predict(1, std::vector<uint8_t>{0}, kDt));
    const double from = slide.X();
    TESSERA_CHECK(slide.predictor.Reconcile(2, slide.source.Set(100.02, 0.0, 50.0), 1, kDt));
    const double error = slide.predictor.Stats().last_error;
    TESSERA_CHECK(Near(error, 0.02, 0.005));
    const double seconds = ExpectedSeconds(0.1, 0.5, 2.0, error); // about 0.104
    TESSERA_CHECK(seconds > 0.1 && seconds < 0.106);
    slide.predictor.Advance(seconds - 0.015);
    TESSERA_CHECK(std::fabs(slide.X() - (from + error)) > 1e-4 && slide.X() > from);
    // Past the smoothing time and short of the time of this error: a tiny part is still to go.
    slide.predictor.Advance(0.013);
    TESSERA_CHECK(std::fabs(slide.X() - (from + error)) > 1e-4);
    slide.predictor.Advance(0.005);
    TESSERA_CHECK(Near(slide.X(), from + error, 1e-9));
}

TESSERA_TEST(a_correction_in_the_middle_of_a_slide_takes_its_time_from_the_new_error) {
    const ReplicationSchema schema = MakeTestSchema();
    // The first correction is of 1.0 and takes 0.3 seconds. A tenth of a second into it another one arrives.
    // 101.5, 102.5 and 103.0 are errors of 0.17, 1.17 and 1.67 against what is shown then.
    for (const double server : {101.5, 102.5, 103.0}) {
        Fade fade(schema, 0.1, 0.5, 2.0, 2);
        TESSERA_CHECK(Near(fade.error, 1.0, 0.01));
        fade.slide.predictor.Advance(0.1);
        const double shown = fade.slide.X();
        TESSERA_CHECK(Near(shown, fade.At(1.0 / 3.0), 0.003));
        TESSERA_CHECK(fade.slide.predictor.Predict(2, std::vector<uint8_t>{0}, kDt));
        TESSERA_CHECK(fade.slide.predictor.Reconcile(3, fade.slide.source.Set(server, 0.0, 50.0), 2, kDt));
        TESSERA_CHECK(Near(fade.slide.X(), shown, 0.002)); // no jump
        // The error is measured against what is shown, not against what was predicted.
        const double error = fade.slide.predictor.Stats().last_error;
        TESSERA_CHECK(Near(error, server - shown, 0.01));
        const double seconds = ExpectedSeconds(0.1, 0.5, 2.0, error);
        fade.slide.predictor.Advance(seconds - 0.01);
        TESSERA_CHECK(std::fabs(fade.slide.X() - server) > 0.003); // not over a moment before that time
        fade.slide.predictor.Advance(0.011);
        TESSERA_CHECK(
            Near(fade.slide.X(), server, 0.002)); // and over at it: not after the 0.2 that were left
    }
}

TESSERA_TEST(a_zero_base_with_a_longest_time_slides_only_what_is_not_small) {
    const ReplicationSchema schema = MakeTestSchema();
    {
        // An error of 0.5 is a quarter of the way to the snap distance: a quarter of 0.4 seconds.
        Fade fade(schema, 0.0, 0.4, 2.0, 1);
        TESSERA_CHECK(Near(fade.slide.X(), fade.from, 0.002)); // not corrected at once
        fade.slide.predictor.Advance(0.05);
        TESSERA_CHECK(Near(fade.slide.X(), fade.At(0.5), 0.003));
        fade.slide.predictor.Advance(0.051);
        TESSERA_CHECK(Near(fade.slide.X(), fade.to, 0.002));
    }
    {
        // Nothing at all is as it was: both zero corrects at once.
        Fade fade(schema, 0.0, 0.0, 2.0, 1);
        TESSERA_CHECK(Near(fade.slide.X(), fade.to, 0.002));
    }
}

TESSERA_TEST(the_settings_can_change_in_the_middle_of_a_slide) {
    const ReplicationSchema schema = MakeTestSchema();
    Fade fade(schema, 0.1, 0.5, 2.0, 2);
    fade.slide.predictor.Advance(0.05);
    const PredictionStatus status = fade.slide.predictor.Status();
    const uint32_t pending = fade.slide.predictor.Pending();
    const double before = fade.slide.X();
    TESSERA_CHECK(fade.slide.predictor.SetSettings(0.1, 0.5, 2.0, nullptr));
    TESSERA_CHECK(Near(fade.slide.X(), before, 1e-9));
    TESSERA_CHECK(fade.slide.predictor.SetSettings(0.05, 0.05, 2.0, nullptr));
    double out[4] = {};
    TESSERA_CHECK(fade.slide.predictor.Displayed(out));
    TESSERA_CHECK(std::isfinite(out[0]) && out[0] >= fade.from - 1e-9 && out[0] <= fade.to + 1e-9);
    TESSERA_CHECK(fade.slide.predictor.Status() == status && fade.slide.predictor.Pending() == pending);
    fade.slide.predictor.Advance(10.0);
    TESSERA_CHECK(Near(fade.slide.X(), fade.to, 0.002));
}

TESSERA_TEST(the_angle_slides_with_the_time_of_the_position_error) {
    const ReplicationSchema schema = MakeTestSchema();
    {
        // A position that is 1.0 off (0.3 seconds) and an angle that is 0.3 radians off: the angle takes the
        // time of the position.
        Source source(schema);
        Predictor predictor(schema);
        TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.1, 2.0, 0.5), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(100.0, 0.0, 50.0, 1.0f), 0, kDt));
        TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{2, 0, 0}, kDt));
        TESSERA_CHECK(predictor.Reconcile(2, source.Set(102.0, 0.0, 50.0, 1.3f), 1, kDt));
        const double seconds = ExpectedSeconds(0.1, 0.5, 2.0, predictor.Stats().last_error);
        TESSERA_CHECK(Near(seconds, 0.3, 0.01));
        predictor.Advance(seconds / 2.0);
        double out[4] = {};
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Near(out[0], 101.5, 0.01) && Near(out[3], 1.15, kAngleStep));
        predictor.Advance(seconds / 2.0 - 0.02);
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Circular(out[3], 1.3) > 0.005);
        predictor.Advance(0.021);
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Near(out[0], 102.0, 0.002) && Circular(out[3], 1.3) <= kAngleStep);
    }
    {
        // An angle off with the position right: the smoothing time, as quick as a small error.
        Source source(schema);
        Predictor predictor(schema);
        TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.1, 2.0, 0.5), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(100.0, 0.0, 50.0, 1.0f), 0, kDt));
        TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{0, 0, 0}, kDt));
        TESSERA_CHECK(predictor.Reconcile(2, source.Set(100.0, 0.0, 50.0, 1.3f), 1, kDt));
        predictor.Advance(0.05);
        double out[4] = {};
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Near(out[3], 1.15, kAngleStep));
        predictor.Advance(0.051);
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Circular(out[3], 1.3) <= kAngleStep);
    }
}

TESSERA_TEST(the_last_angle_error_is_the_short_way_round_in_radians) {
    const ReplicationSchema schema = MakeTestSchema();
    const auto correct = [](Predictor& predictor, Source& source, float from, float to) {
        TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.1), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, source.Set(0.0, 0.0, 0.0, from), 0, kDt));
        TESSERA_CHECK(predictor.Stats().last_angle_error == 0.0); // nothing was shown before the first state
        TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{0, 0, 0}, kDt));
        TESSERA_CHECK(predictor.Reconcile(2, source.Set(0.0, 0.0, 0.0, to), 1, kDt));
    };
    Source source(schema);
    Predictor predictor(schema);
    // From just under a whole turn to just over zero is 0.18 radians, not 6.1.
    correct(predictor, source, 6.2f, 0.1f);
    TESSERA_CHECK(Near(predictor.Stats().last_angle_error, 0.183, kAngleStep));
    // An angle that is a radian off is not a distance: the error of the positions does not move.
    correct(predictor, source, 1.0f, 2.0f);
    TESSERA_CHECK(Near(predictor.Stats().last_angle_error, 1.0, kAngleStep));
    TESSERA_CHECK(predictor.Stats().last_error < 0.005);
    correct(predictor, source, 1.0f, 1.2f);
    TESSERA_CHECK(Near(predictor.Stats().last_angle_error, 0.2, kAngleStep));
    // Forgetting what was predicted, or configuring again, starts the numbers over.
    predictor.Reset();
    TESSERA_CHECK(predictor.Reconcile(3, source.Set(0.0, 0.0, 0.0, 1.0f), 0, kDt));
    TESSERA_CHECK(predictor.Stats().last_angle_error == 0.0);
    predictor.Clear();
    TESSERA_CHECK(predictor.Stats().last_angle_error == 0.0);
    // The biggest of the angles that are predicted: here only one, and a prediction of positions alone has
    // none.
    Predictor positions(schema);
    TESSERA_CHECK(positions.Configure(Config(MoveXByInput()), nullptr));
    TESSERA_CHECK(positions.Reconcile(1, source.Set(1.0, 0.0, 0.0, 1.0f), 0, kDt));
    TESSERA_CHECK(positions.Predict(1, Byte(1), kDt));
    TESSERA_CHECK(positions.Reconcile(2, source.Set(5.0, 0.0, 0.0, 3.0f), 1, kDt));
    TESSERA_CHECK(positions.Stats().last_angle_error == 0.0);
}

TESSERA_TEST(the_stats_keep_the_last_angle_error_until_the_next_reconcile) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.1), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(0.0, 0.0, 0.0, 1.0f), 0, kDt));
    TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{0, 0, 0}, kDt));
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(0.0, 0.0, 0.0, 1.4f), 1, kDt));
    const double error = predictor.Stats().last_angle_error;
    TESSERA_CHECK(Near(error, 0.4, kAngleStep));
    predictor.Advance(0.05);
    predictor.Advance(1.0);
    TESSERA_CHECK(predictor.Stats().last_angle_error == error);
    // The next state is measured against what is shown, which is by now the corrected angle.
    TESSERA_CHECK(predictor.Predict(2, std::vector<uint8_t>{0, 0, 0}, kDt));
    TESSERA_CHECK(predictor.Reconcile(3, source.Set(0.0, 0.0, 0.0, 1.5f), 2, kDt));
    TESSERA_CHECK(Near(predictor.Stats().last_angle_error, 0.1, kAngleStep));
}

TESSERA_TEST(raising_the_smoothing_time_after_a_slide_is_over_does_not_bring_the_old_value_back) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.1), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(100.0, 0.0, 50.0, 1.0f), 0, kDt));
    TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{2, 0, 0}, kDt));
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(102.0, 0.0, 50.0, 1.3f), 1, kDt));
    predictor.Advance(0.5); // the slide is over
    double over[4] = {};
    TESSERA_CHECK(predictor.Displayed(over));
    TESSERA_CHECK(Near(over[0], 102.0, 0.002) && Circular(over[3], 1.3) <= kAngleStep);
    TESSERA_CHECK(predictor.SetSettings(0.8, 0.0, 2.0, nullptr));
    double after[4] = {};
    TESSERA_CHECK(predictor.Displayed(after));
    for (int i = 0; i < 4; ++i) {
        TESSERA_CHECK(Near(after[i], over[i], 1e-9)); // nothing moved
    }
    predictor.Advance(0.3);
    TESSERA_CHECK(predictor.Displayed(after));
    TESSERA_CHECK(Near(after[0], over[0], 1e-9) && Near(after[3], over[3], 1e-9));
}

TESSERA_TEST(raising_the_smoothing_time_in_the_middle_of_a_slide_keeps_what_is_shown) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.2), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(100.0, 0.0, 50.0, 1.0f), 0, kDt));
    TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{2, 0, 0}, kDt));
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(102.0, 0.0, 50.0, 1.3f), 1, kDt));
    predictor.Advance(0.1);
    double before[4] = {};
    TESSERA_CHECK(predictor.Displayed(before));
    TESSERA_CHECK(before[0] > 101.0 && before[0] < 101.9); // half way
    TESSERA_CHECK(predictor.SetSettings(0.6, 0.0, 2.0, nullptr));
    double after[4] = {};
    TESSERA_CHECK(predictor.Displayed(after));
    TESSERA_CHECK(Near(after[0], before[0], 1e-9) && Near(after[3], before[3], 1e-9));
    predictor.Advance(1.0);
    TESSERA_CHECK(predictor.Displayed(after));
    TESSERA_CHECK(Near(after[0], 102.0, 0.002) && Circular(after[3], 1.3) <= kAngleStep);
}

TESSERA_TEST(a_longest_time_set_after_the_slide_with_no_position_error_does_not_bring_the_angle_back) {
    const ReplicationSchema schema = MakeTestSchema();
    Source source(schema);
    Predictor predictor(schema);
    // The time is 0 for an error of the position of 0, so the angle is corrected at once.
    TESSERA_CHECK(predictor.Configure(PositionAndAngle(Scaled(0.5, 0.5, 0.0), 0.0, 2.0, 0.5), nullptr));
    TESSERA_CHECK(predictor.Reconcile(1, source.Set(100.0, 0.0, 50.0, 1.0f), 0, kDt));
    TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{0, 0, 0}, kDt));
    TESSERA_CHECK(predictor.Reconcile(2, source.Set(100.0, 0.0, 50.0, 1.3f), 1, kDt));
    double over[4] = {};
    TESSERA_CHECK(predictor.Displayed(over));
    TESSERA_CHECK(Circular(over[3], 1.3) <= kAngleStep);
    TESSERA_CHECK(predictor.SetSettings(0.2, 0.5, 2.0, nullptr));
    double after[4] = {};
    TESSERA_CHECK(predictor.Displayed(after));
    TESSERA_CHECK(Circular(after[3], 1.3) <= kAngleStep);
}

namespace {

// A type of its own with two angles, so that the error of the angles can be told from one angle.
constexpr uint32_t kTwoAnglesType = 5;

struct TwoAngles {
    ReplicationSchema schema;
    TestColumns columns{};
    std::vector<uint32_t> words;

    TwoAngles() {
        schema.AddType(kTwoAnglesType, {PropertyDescriptor::Angle(TESSERA_COLUMN(TestColumns, yaw), 10),
                                        PropertyDescriptor::Angle(TESSERA_COLUMN(TestColumns, x), 10)});
        words.assign(schema.Find(kTwoAnglesType)->words, 0);
    }

    const uint32_t* Set(float first, float second) {
        columns.yaw[0] = first;
        columns.x[0] = second;
        for (const PropertyDescriptor& property : schema.Find(kTwoAnglesType)->properties) {
            QuantizeProperty(property, reinterpret_cast<const std::byte*>(&columns), 0,
                             words.data() + property.word_offset);
        }
        return words.data();
    }
};

PredictionConfig TwoAnglesConfig(double smoothing) {
    PredictionConfig config;
    config.entity = MakeEntity(kTwoAnglesType, 1);
    config.properties = {0, 1};
    config.rule = [](std::span<double>, std::span<const uint8_t>, double) { return true; };
    config.smoothing_seconds = smoothing;
    return config;
}

} // namespace

TESSERA_TEST(the_angle_error_is_the_largest_of_the_angles_whichever_comes_first) {
    for (const bool second_is_larger : {false, true}) {
        TwoAngles angles;
        Predictor predictor(angles.schema);
        TESSERA_CHECK(predictor.Configure(TwoAnglesConfig(0.1), nullptr));
        TESSERA_CHECK(predictor.Reconcile(1, angles.Set(1.0f, 2.0f), 0, kDt));
        TESSERA_CHECK(predictor.Predict(1, std::vector<uint8_t>{0}, kDt));
        const float first_error = second_is_larger ? 0.1f : 0.5f;
        const float second_error = second_is_larger ? 0.5f : 0.1f;
        TESSERA_CHECK(predictor.Reconcile(2, angles.Set(1.0f + first_error, 2.0f + second_error), 1, kDt));
        // Not the last one, not the sum (0.6): the largest.
        TESSERA_CHECK(Near(predictor.Stats().last_angle_error, 0.5, kAngleStep));
        // Each angle slides from where it was shown, from its own place in the state.
        double out[2] = {};
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Circular(out[0], 1.0) <= kAngleStep && Circular(out[1], 2.0) <= kAngleStep);
        predictor.Advance(1.0);
        TESSERA_CHECK(predictor.Displayed(out));
        TESSERA_CHECK(Circular(out[0], 1.0 + first_error) <= kAngleStep);
        TESSERA_CHECK(Circular(out[1], 2.0 + second_error) <= kAngleStep);
    }
}
