// SPDX-License-Identifier: Apache-2.0
// Pins the display clock of an interpolator whose delay is fixed (a longest delay of 0, the default): a copy
// of the clock as it has always been runs next to the real one through the same long, random script, and the
// two must agree after every step. A longer delay that adapts to the network must never change what a fixed
// one does.
#include "interpolation_test_support.hpp"
#include "tessera/net/interpolator.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

using namespace tessera::net;
using namespace interpolation_test;

namespace {

// The clock as it was before the delay could change, with its numbers written out on purpose: if one of the
// numbers of the interpolator moves, this copy does not follow it.
struct FrozenClock {
    uint32_t delay = 0;
    bool running = false;
    double display = 0.0;
    uint64_t latest = 0;
    uint64_t stalls = 0;
    uint64_t resyncs = 0;

    double Target() const {
        return latest > delay ? static_cast<double>(latest - delay) : 0.0;
    }
    double Band() const {
        return std::min(2.0, std::max(0.25, static_cast<double>(delay) / 4.0));
    }
    void OnBuffer(uint64_t tick) {
        if (!running) {
            running = true;
            latest = tick;
            display = Target();
            return;
        }
        if (tick <= latest) {
            return;
        }
        latest = tick;
        const double target = Target();
        if (display - target < -4.0) {
            display = target;
            ++resyncs;
        }
    }
    void Advance(double ticks) {
        if (!running || !std::isfinite(ticks) || !(ticks > 0.0)) {
            return;
        }
        const double error = display - Target();
        const double band = Band();
        double rate = 1.0;
        if (error > 1.0 + band) {
            rate = 1.0 - 0.1;
        } else if (error < -band) {
            rate = 1.0 + 0.1;
        }
        display += ticks * rate;
        const double newest = static_cast<double>(latest);
        if (display > newest) {
            display = newest;
            ++stalls;
        }
    }
};

enum class Kind { Advance, Buffer, Record };

struct Step {
    Kind kind;
    double ticks;  // for Advance
    uint64_t tick; // for Buffer and Record
};

// The same steps for every run of one seed: time passing in odd amounts, buffers in order, in a rush,
// repeated, late and far ahead, and states of an entity.
std::vector<Step> Script(uint64_t seed) {
    std::mt19937_64 random(seed);
    const double amounts[] = {0.25,
                              0.5,
                              1.0,
                              1.7,
                              9.0,
                              0.0,
                              -1.0,
                              std::numeric_limits<double>::quiet_NaN(),
                              std::numeric_limits<double>::infinity()};
    std::vector<Step> steps;
    uint64_t newest = 1000;
    auto pick = [&random](uint64_t below) { return static_cast<uint64_t>(random() % below); };
    for (int i = 0; i < 6000; ++i) {
        switch (pick(8)) {
        case 0:
        case 1:
        case 2:
            steps.push_back({Kind::Advance, amounts[pick(9)], 0});
            break;
        case 3:
            steps.push_back({Kind::Buffer, 0.0, ++newest});
            break;
        case 4: {
            const uint64_t rush = 2 + pick(11);
            for (uint64_t k = 0; k < rush; ++k) {
                steps.push_back({Kind::Buffer, 0.0, ++newest});
            }
            break;
        }
        case 5:
            steps.push_back({Kind::Buffer, 0.0, newest});
            break;
        case 6:
            if (pick(2) == 0) {
                steps.push_back({Kind::Buffer, 0.0, newest > 70 ? newest - 1 - pick(70) : 1});
            } else if (pick(8) == 0) {
                newest += 30 + pick(371);
                steps.push_back({Kind::Buffer, 0.0, newest});
            } else {
                steps.push_back({Kind::Advance, 1.0, 0});
            }
            break;
        default:
            steps.push_back({Kind::Record, 0.0, newest});
            break;
        }
    }
    return steps;
}

struct Rig {
    ReplicationSchema schema = MakeTestSchema();
    Interpolator interpolator;
    FrozenClock frozen;

    Rig(uint32_t delay, uint32_t tick_rate = 0) : interpolator(schema) {
        InterpolationConfig config;
        config.delay_ticks = delay;
        interpolator.Configure(config, nullptr);
        interpolator.Reset(8);
        interpolator.SetTickRate(tick_rate);
        interpolator.OnEnter(0, kMobType);
        frozen.delay = delay;
    }

    void Apply(const Step& step) {
        switch (step.kind) {
        case Kind::Advance:
            interpolator.Advance(step.ticks);
            frozen.Advance(step.ticks);
            break;
        case Kind::Buffer:
            interpolator.OnBuffer(step.tick);
            frozen.OnBuffer(step.tick);
            break;
        case Kind::Record: {
            const std::vector<uint32_t> words = MobState(schema, static_cast<double>(step.tick % 50));
            interpolator.OnRecord(0, step.tick, words.data());
            break;
        }
        }
    }

    bool Agree() const {
        const InterpolationStats& stats = interpolator.Stats();
        return interpolator.Running() == frozen.running && interpolator.DisplayTick() == frozen.display &&
               interpolator.LatestTick() == frozen.latest &&
               interpolator.LagTicks() ==
                   (frozen.running ? static_cast<double>(frozen.latest) - frozen.display : 0.0) &&
               stats.stalls == frozen.stalls && stats.resyncs == frozen.resyncs;
    }
};

bool Near(double a, double b, double tolerance = 1e-9) {
    return std::fabs(a - b) <= tolerance;
}

} // namespace

TESSERA_TEST(a_fixed_delay_clock_follows_the_clock_it_always_had) {
    const uint32_t delays[] = {0, 1, 2, 4, 8, 30};
    // Told the tick rate or not, a delay that is fixed is the same delay.
    for (const uint32_t tick_rate : {0u, 30u}) {
        for (const uint32_t delay : delays) {
            for (uint64_t seed = 1; seed <= 3; ++seed) {
                Rig rig(delay, tick_rate);
                TESSERA_CHECK(rig.interpolator.Capacity() == delay + 6);
                bool agreed = true;
                const std::vector<Step> steps = Script(seed);
                for (const Step& step : steps) {
                    rig.Apply(step);
                    if (!rig.Agree() || rig.interpolator.Stats().delay_target_ticks != delay) {
                        agreed = false;
                        break;
                    }
                }
                TESSERA_CHECK(agreed);
                TESSERA_CHECK(rig.interpolator.Stats().stalls + rig.interpolator.Stats().resyncs > 0);
            }
        }
    }
}

TESSERA_TEST(a_fixed_delay_clock_gives_the_numbers_it_gave_before_the_change) {
    // display, latest, stalls and resyncs at twelve points of one short story told with a delay of 2.
    struct Point {
        double display;
        double latest;
        double stalls;
        double resyncs;
    };
    // Recorded from the clock as it was, before the delay could change.
    constexpr Point kRecorded[12] = {
        {498, 500, 0, 0},
        {558, 560, 0, 0},
        {560, 560, 1, 0},
        {560, 561, 1, 0},
        {565, 569, 1, 1},
        {566.10000000000002, 569, 1, 1},
        {596.50000000000011, 599, 1, 1},
        {626.50000000000011, 629, 1, 1},
        {727, 729, 1, 2},
        {727.5, 729, 1, 2},
        {737.5, 739, 1, 2},
        {797.5, 799, 1, 2},
    };
    ReplicationSchema schema = MakeTestSchema();
    Interpolator interpolator(schema);
    InterpolationConfig config;
    config.delay_ticks = 2;
    interpolator.Configure(config, nullptr);
    interpolator.Reset(8);
    uint64_t tick = 500;
    size_t point = 0;
    auto mark = [&] {
        const InterpolationStats& stats = interpolator.Stats();
        if (point < 12) {
            const Point& want = kRecorded[point];
            TESSERA_CHECK(Near(interpolator.DisplayTick(), want.display));
            TESSERA_CHECK(Near(static_cast<double>(interpolator.LatestTick()), want.latest));
            TESSERA_CHECK(Near(static_cast<double>(stats.stalls), want.stalls));
            TESSERA_CHECK(Near(static_cast<double>(stats.resyncs), want.resyncs));
        }
        ++point;
    };
    auto regular = [&](int count) {
        for (int i = 0; i < count; ++i) {
            interpolator.Advance(1.0);
            interpolator.OnBuffer(++tick);
        }
    };
    interpolator.OnBuffer(tick);
    mark(); // 1: the first buffer
    regular(60);
    mark(); // 2: a steady stream
    interpolator.Advance(9.0);
    mark(); // 3: after a pause of 9 ticks, nothing arrived
    interpolator.OnBuffer(++tick);
    mark(); // 4: the first buffer of the rush
    for (int i = 0; i < 8; ++i) {
        interpolator.OnBuffer(++tick);
    }
    mark(); // 5: the whole rush
    interpolator.Advance(1.0);
    mark(); // 6: a tick after the rush
    regular(30);
    mark(); // 7: back to steady
    regular(30);
    mark(); // 8
    tick += 99;
    interpolator.OnBuffer(++tick);
    mark(); // 9: a jump of 100 ticks
    interpolator.Advance(0.5);
    mark(); // 10
    regular(10);
    mark(); // 11
    regular(60);
    mark(); // 12
    TESSERA_CHECK(point == 12);
}
