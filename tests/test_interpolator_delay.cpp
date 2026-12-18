// SPDX-License-Identifier: Apache-2.0
// An interpolator with a longest delay chooses its delay from how late the buffers arrive: it goes up at
// once, holds, and comes down a tick at a time, and never below what the last second asks for.
#include "allocation_counter.hpp"
#include "interpolation_test_support.hpp"
#include "tessera/net/interpolator.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

using namespace tessera::net;
using namespace interpolation_test;

namespace {

bool Near(double a, double b, double tolerance = 1e-9) {
    return std::fabs(a - b) <= tolerance;
}

constexpr double kTickMs = 1000.0 / 30.0;

// A stream of buffers at 30 Hz: every step is one tick of time and one buffer. Time is counted in ticks, so
// a steady stream measures a lateness of exactly 0.
struct Rig {
    ReplicationSchema schema = MakeTestSchema();
    Interpolator interpolator;
    uint64_t tick = 1000;

    Rig(uint32_t delay, uint32_t max_delay, uint32_t hz = 30) : interpolator(schema) {
        InterpolationConfig config;
        config.delay_ticks = delay;
        config.max_delay_ticks = max_delay;
        interpolator.Configure(config, nullptr);
        interpolator.Reset(8);
        interpolator.SetTickRate(hz);
    }

    void Step() {
        interpolator.Advance(1.0);
        interpolator.OnBuffer(++tick);
    }
    void Regular(int count) {
        for (int i = 0; i < count; ++i) {
            Step();
        }
    }
    // Nothing arrives for `ticks` ticks.
    void Pause(double ticks) {
        interpolator.Advance(ticks);
    }
    // The buffers of the ticks that were held back come together, `count` of them, after the tick that was
    // due anyway: the first is the latest of them.
    void Burst(int count) {
        interpolator.Advance(1.0);
        for (int i = 0; i < count; ++i) {
            interpolator.OnBuffer(++tick);
        }
    }
    uint32_t Delay() const {
        return interpolator.DelayTicks();
    }
    const InterpolationStats& Stats() const {
        return interpolator.Stats();
    }
};

// The pause of the story: 90 steady steps, 9 ticks with nothing, and the 9 buffers that were held back.
void PauseOfNine(Rig& rig) {
    rig.Regular(90);
    rig.Pause(9.0);
    rig.Burst(9);
}

} // namespace

TESSERA_TEST(the_longest_delay_is_checked) {
    ReplicationSchema schema = MakeTestSchema();
    Interpolator interpolator(schema);
    InterpolationConfig good;
    good.delay_ticks = 4;
    good.max_delay_ticks = 9;
    TESSERA_CHECK(interpolator.Configure(good, nullptr));
    const uint32_t refused[] = {1, 31, 0xFFFFFFFFu};
    for (const uint32_t longest : refused) {
        InterpolationConfig config;
        config.delay_ticks = 2;
        config.max_delay_ticks = longest;
        std::string error;
        TESSERA_CHECK(!interpolator.Configure(config, &error));
        TESSERA_CHECK(!error.empty());
        TESSERA_CHECK(interpolator.Enabled() && interpolator.Config().delay_ticks == 4 &&
                      interpolator.Config().max_delay_ticks == 9);
    }
    const uint32_t allowed[] = {0, 2, 30};
    for (const uint32_t longest : allowed) {
        InterpolationConfig config;
        config.delay_ticks = 2;
        config.max_delay_ticks = longest;
        TESSERA_CHECK(interpolator.Configure(config, nullptr));
    }
    InterpolationConfig zero;
    zero.delay_ticks = 0;
    zero.max_delay_ticks = 1;
    TESSERA_CHECK(interpolator.Configure(zero, nullptr));
    InterpolationConfig top;
    top.delay_ticks = 30;
    top.max_delay_ticks = 30;
    TESSERA_CHECK(interpolator.Configure(top, nullptr));
    TESSERA_CHECK(InterpolationConfig{}.max_delay_ticks == 0);
    const InterpolationConfig three{2, 2.5, 8};
    TESSERA_CHECK(three.max_delay_ticks == 0 && three.max_gap_ticks == 8);
}

TESSERA_TEST(the_history_holds_room_for_the_longest_delay) {
    ReplicationSchema schema = MakeTestSchema();
    auto capacity = [&schema](uint32_t delay, uint32_t longest) {
        Interpolator interpolator(schema);
        InterpolationConfig config;
        config.delay_ticks = delay;
        config.max_delay_ticks = longest;
        interpolator.Configure(config, nullptr);
        return interpolator.Capacity();
    };
    TESSERA_CHECK(capacity(2, 0) == 8);
    TESSERA_CHECK(capacity(2, 8) == 14);
    TESSERA_CHECK(capacity(10, 0) == 16);
    TESSERA_CHECK(capacity(3, 3) == 9);

    size_t bytes[2] = {0, 0};
    const uint32_t longest[2] = {8, 0};
    for (int which = 0; which < 2; ++which) {
        Interpolator interpolator(schema);
        InterpolationConfig config;
        config.delay_ticks = 2;
        config.max_delay_ticks = longest[which];
        interpolator.Configure(config, nullptr);
        interpolator.Reset(8);
        interpolator.OnEnter(0, kMobType);
        for (uint64_t t = 1; t <= 30; ++t) {
            const std::vector<uint32_t> words = MobState(schema, static_cast<double>(t));
            interpolator.OnRecord(0, t, words.data());
        }
        TESSERA_CHECK(interpolator.StateCount(0) == (which == 0 ? 14u : 8u));
        bytes[which] = interpolator.MemoryBytes();
    }
    TESSERA_CHECK(bytes[0] > bytes[1]);
}

TESSERA_TEST(a_fixed_delay_reports_its_delay_and_measures_nothing) {
    Rig rig(3, 0);
    TESSERA_CHECK(rig.Stats().delay_target_ticks == 3 && rig.Delay() == 3);
    rig.interpolator.Reset(8);
    TESSERA_CHECK(rig.Stats().delay_target_ticks == 3 && rig.Delay() == 3);
    PauseOfNine(rig);
    rig.Regular(100);
    TESSERA_CHECK(rig.Delay() == 3 && rig.Stats().delay_target_ticks == 3);
    TESSERA_CHECK(rig.Stats().lateness_ms == 0.0 && rig.Stats().delay_changes == 0);
    rig.interpolator.Clear();
    TESSERA_CHECK(rig.Stats().delay_target_ticks == 0);
}

TESSERA_TEST(a_regular_stream_keeps_the_delay_at_its_smallest) {
    Rig rig(2, 8);
    bool smallest = true;
    for (int i = 0; i < 600; ++i) {
        rig.Step();
        smallest = smallest && rig.Delay() == 2;
    }
    TESSERA_CHECK(smallest);
    TESSERA_CHECK(Near(rig.Stats().lateness_ms, 0.0, 1e-9));
    TESSERA_CHECK(rig.Stats().delay_changes == 0 && rig.Stats().delay_target_ticks == 2);
}

TESSERA_TEST(a_lateness_that_lands_on_a_whole_tick_with_the_margin_is_not_rounded_up) {
    // At 30 ticks a second 0.4 ticks late plus the margin of 0.6 ticks is exactly 1 tick, and so on up: the
    // arithmetic must not push it to the next tick. The shortest delay is 0 so that the answer shows.
    const uint32_t rates[] = {10, 20, 25, 30, 40, 50, 60, 100, 120};
    for (const uint32_t rate : rates) {
        const double margin = Interpolator::kMarginMs / 1000.0 * static_cast<double>(rate);
        for (int whole = 1; whole <= 9; ++whole) {
            if (static_cast<double>(whole) < margin) {
                continue; // that would be a buffer before its time
            }
            Rig rig(0, 12, rate);
            rig.Regular(90);
            rig.interpolator.Advance(1.0 + (static_cast<double>(whole) - margin));
            rig.interpolator.OnBuffer(++rig.tick);
            TESSERA_CHECK(rig.Delay() == static_cast<uint32_t>(whole));
        }
    }
}

TESSERA_TEST(without_a_tick_rate_the_delay_stays_at_the_smallest_and_nothing_is_measured) {
    // An interpolator that was never told the rate, and one that was told 0.
    ReplicationSchema schema = MakeTestSchema();
    for (int told = 0; told < 2; ++told) {
        Interpolator interpolator(schema);
        InterpolationConfig config;
        config.delay_ticks = 2;
        config.max_delay_ticks = 8;
        interpolator.Configure(config, nullptr);
        interpolator.Reset(8);
        if (told == 1) {
            interpolator.SetTickRate(0);
        }
        uint64_t tick = 1000;
        for (int i = 0; i < 60; ++i) {
            interpolator.Advance(1.0);
            interpolator.OnBuffer(++tick);
        }
        interpolator.Advance(10.0);
        for (int i = 0; i < 9; ++i) {
            interpolator.OnBuffer(++tick);
        }
        TESSERA_CHECK(interpolator.DelayTicks() == 2);
        TESSERA_CHECK(interpolator.Stats().lateness_ms == 0.0 && interpolator.Stats().delay_changes == 0);
        TESSERA_CHECK(interpolator.TickRate() == 0);
    }
    Rig rig(2, 8);
    rig.interpolator.SetTickRate(0);
    rig.Regular(60);
    rig.interpolator.SetTickRate(30); // from now on it measures
    rig.Regular(60);
    rig.Pause(9.0);
    rig.Burst(9);
    TESSERA_CHECK(rig.Delay() > 2);
    rig.interpolator.SetTickRate(Interpolator::kMaxTickRate + 1);
    TESSERA_CHECK(rig.interpolator.TickRate() == 0);
}

TESSERA_TEST(a_pause_raises_the_delay_at_once_to_cover_it) {
    Rig rig(2, 12);
    rig.Regular(90);
    rig.Pause(9.0);
    rig.interpolator.Advance(1.0);
    rig.interpolator.OnBuffer(++rig.tick); // the first buffer of the rush
    TESSERA_CHECK(rig.Delay() == 10);      // ceil(9 + 0.6)
    TESSERA_CHECK(rig.Stats().delay_changes == 1);
    TESSERA_CHECK(Near(rig.Stats().lateness_ms, 9.0 * kTickMs, 0.01));
    for (int i = 0; i < 8; ++i) {
        rig.interpolator.OnBuffer(++rig.tick);
    }
    TESSERA_CHECK(rig.Delay() == 10 && rig.Stats().delay_changes == 1);
    TESSERA_CHECK(Near(rig.Stats().lateness_ms, kTickMs, 0.01));

    Rig capped(2, 8);
    PauseOfNine(capped);
    TESSERA_CHECK(capped.Delay() == 8 && capped.Stats().delay_changes == 1);
}

TESSERA_TEST(the_delay_holds_for_two_seconds_and_then_comes_down_a_tick_every_second) {
    Rig rig(2, 12);
    PauseOfNine(rig);
    TESSERA_CHECK(rig.Delay() == 10);
    bool as_expected = true;
    for (int step = 1; step <= 400; ++step) {
        rig.Step();
        uint32_t want = 10;
        if (step >= 60) {
            const int fallen = 1 + (step - 60) / 30;
            want = fallen >= 8 ? 2u : static_cast<uint32_t>(10 - fallen);
        }
        if (rig.Delay() != want) {
            as_expected = false;
        }
    }
    TESSERA_CHECK(as_expected);
    TESSERA_CHECK(rig.Delay() == 2);
    TESSERA_CHECK(rig.Stats().delay_changes == 1 + 8);
}

TESSERA_TEST(the_delay_never_comes_down_below_what_the_last_second_needs) {
    Rig rig(2, 12);
    rig.Regular(90);
    rig.Pause(9.0);
    rig.Burst(10);
    TESSERA_CHECK(rig.Delay() == 10);
    uint32_t lowest = 99;
    uint64_t due = rig.tick;
    uint32_t seen_falls = 0;
    uint32_t previous = rig.Delay();
    for (int step = 1; step <= 600; ++step) {
        rig.interpolator.Advance(1.0);
        ++due;
        if (due % 10 != 0) {
            rig.interpolator.OnBuffer(due);
        }
        if (due >= 3 && (due - 3) % 10 == 0) {
            rig.interpolator.OnBuffer(due - 3); // the late one, after three that came after it
        }
        const uint32_t now = rig.Delay();
        if (now < previous) {
            ++seen_falls;
        }
        previous = now;
        lowest = std::min(lowest, now);
    }
    TESSERA_CHECK(lowest == 4);
    TESSERA_CHECK(rig.Delay() == 4);
    TESSERA_CHECK(seen_falls == 6); // 10 down to 4, a tick at a time
    TESSERA_CHECK(rig.Stats().delay_changes == 1 + 6);
}

TESSERA_TEST(a_late_older_buffer_counts_as_lateness_but_does_not_move_the_clock) {
    Rig rig(2, 12);
    rig.Regular(120);
    const uint64_t newest = rig.tick;
    rig.Step(); // newest + 1, on time
    const double display = rig.interpolator.DisplayTick();
    const uint64_t latest = rig.interpolator.LatestTick();
    const double lateness_before = rig.Stats().lateness_ms;
    TESSERA_CHECK(Near(lateness_before, 0.0, 1e-9));
    rig.interpolator.OnBuffer(newest - 3); // arrives now, four ticks after its turn
    TESSERA_CHECK(rig.interpolator.LatestTick() == latest);
    TESSERA_CHECK(rig.interpolator.DisplayTick() == display);
    TESSERA_CHECK(Near(rig.Stats().lateness_ms, 4.0 * kTickMs, 0.01));
    TESSERA_CHECK(rig.Delay() == 5); // ceil(4 + 0.6)
}

TESSERA_TEST(a_second_rise_during_the_hold_goes_up_again_and_starts_the_hold_again) {
    Rig rig(2, 14);
    rig.Regular(90);
    rig.Pause(5.0);
    rig.Burst(5); // the first is 5 ticks late: ceil(5.6) = 6
    TESSERA_CHECK(rig.Delay() == 6);
    rig.Regular(20);
    rig.Pause(7.0);
    rig.Burst(
        8); // 8 ticks late over the floor (the first rush left every buffer a tick later): ceil(8.6) = 9
    TESSERA_CHECK(rig.Delay() == 9);
    bool held = true;
    for (int step = 1; step <= 59; ++step) {
        rig.Step();
        held = held && rig.Delay() == 9;
    }
    TESSERA_CHECK(held);
    rig.Step();
    TESSERA_CHECK(rig.Delay() == 8);
}

TESSERA_TEST(the_floor_is_made_again_after_the_route_changes_for_good) {
    Rig rig(2, 12);
    rig.Regular(100);
    rig.Pause(4.0);                  // from here on every buffer is 4 ticks later than it was
    rig.Step();                      // the first of them: step 0
    TESSERA_CHECK(rig.Delay() == 5); // ceil(4 + 0.6)
    TESSERA_CHECK(Near(rig.Stats().lateness_ms, 4.0 * kTickMs, 0.01));
    // The last buffer of the old way arrived 5 ticks before step 0, so the old floor is 300 ticks old at step
    // 295.
    bool kept = true;
    for (int step = 1; step <= 295; ++step) {
        rig.Step();
        kept = kept && Near(rig.Stats().lateness_ms, 4.0 * kTickMs, 0.01) && rig.Delay() == 5;
    }
    TESSERA_CHECK(kept);
    rig.Step(); // step 296: the window has forgotten the old floor
    TESSERA_CHECK(Near(rig.Stats().lateness_ms, 0.0, 0.01));
    TESSERA_CHECK(rig.Delay() == 4);
    for (int step = 297; step <= 326; ++step) {
        rig.Step();
    }
    TESSERA_CHECK(rig.Delay() == 3); // a tick a second
    for (int step = 327; step <= 356; ++step) {
        rig.Step();
    }
    TESSERA_CHECK(rig.Delay() == 2);
    rig.Regular(100);
    TESSERA_CHECK(rig.Delay() == 2);
}

TESSERA_TEST(the_delay_that_goes_up_is_used_for_the_jump_of_the_same_buffer) {
    Rig rig(2, 12);
    rig.Regular(60);
    rig.Pause(60.0); // the network stops for a long time...
    rig.interpolator.Advance(1.0);
    rig.tick += 31; // ...and what comes next is 31 ticks further on
    rig.interpolator.OnBuffer(rig.tick);
    TESSERA_CHECK(rig.Delay() == 12); // 60 ticks late, limited
    TESSERA_CHECK(Near(rig.interpolator.LagTicks(), 12.0));
    TESSERA_CHECK(rig.Stats().resyncs == 1);
}

TESSERA_TEST(the_clock_goes_on_after_the_delay_changes_and_never_goes_back) {
    Rig rig(2, 12);
    PauseOfNine(rig);
    double shown = rig.interpolator.DisplayTick();
    bool forward = true;
    for (int step = 0; step < 300; ++step) {
        rig.Step();
        forward = forward && rig.interpolator.DisplayTick() >= shown;
        shown = rig.interpolator.DisplayTick();
    }
    TESSERA_CHECK(forward);
    TESSERA_CHECK(rig.interpolator.LagTicks() >= 2.0 && rig.interpolator.LagTicks() <= 11.0);
    TESSERA_CHECK(rig.Stats().stalls < 1000 && rig.Stats().resyncs < 1000);
}

TESSERA_TEST(a_longest_delay_equal_to_the_delay_only_measures) {
    Rig fixed(3, 0);
    Rig measuring(3, 3);
    bool same = true;
    auto compare = [&] {
        same = same && measuring.interpolator.DisplayTick() == fixed.interpolator.DisplayTick() &&
               measuring.interpolator.LatestTick() == fixed.interpolator.LatestTick() &&
               measuring.Stats().stalls == fixed.Stats().stalls &&
               measuring.Stats().resyncs == fixed.Stats().resyncs;
    };
    for (Rig* rig : {&fixed, &measuring}) {
        rig->Regular(90);
        rig->Pause(9.0);
    }
    compare();
    for (Rig* rig : {&fixed, &measuring}) {
        rig->Burst(9);
    }
    compare();
    for (int i = 0; i < 200; ++i) {
        fixed.Step();
        measuring.Step();
        compare();
    }
    TESSERA_CHECK(same);
    TESSERA_CHECK(measuring.Delay() == 3 && measuring.Stats().delay_changes == 0);
    TESSERA_CHECK(fixed.Stats().lateness_ms == 0.0);
    Rig again(3, 3);
    PauseOfNine(again);
    TESSERA_CHECK(Near(again.Stats().lateness_ms, kTickMs, 0.01));
}

TESSERA_TEST(the_margin_and_the_times_follow_the_tick_rate) {
    Rig rig(2, 20, 60);
    rig.Regular(200);
    rig.Pause(4.0);
    rig.Burst(5); // the first is 4 ticks late: ceil(4 + 1.2) = 6 (5 at 30 Hz)
    TESSERA_CHECK(rig.Delay() == 6);
    bool held = true;
    for (int step = 1; step <= 119; ++step) {
        rig.Step();
        held = held && rig.Delay() == 6;
    }
    TESSERA_CHECK(held);
    rig.Step(); // 120 ticks after the rise: two seconds
    TESSERA_CHECK(rig.Delay() == 5);
}

TESSERA_TEST(reset_goes_back_to_the_smallest_delay_and_forgets_what_was_learnt) {
    Rig rig(2, 12);
    PauseOfNine(rig);
    TESSERA_CHECK(rig.Delay() == 10);
    rig.interpolator.Reset(8);
    TESSERA_CHECK(rig.Delay() == 2 && rig.Stats().delay_target_ticks == 2);
    TESSERA_CHECK(rig.Stats().delay_changes == 0 && rig.Stats().lateness_ms == 0.0);
    TESSERA_CHECK(rig.interpolator.TickRate() == 30);
    rig.Regular(90);
    rig.Pause(9.0);
    rig.Burst(9);
    TESSERA_CHECK(rig.Delay() == 10);

    InterpolationConfig config;
    config.delay_ticks = 2;
    config.max_delay_ticks = 12;
    TESSERA_CHECK(rig.interpolator.Configure(config, nullptr));
    TESSERA_CHECK(rig.Delay() == 2 && rig.Stats().delay_changes == 0 && rig.interpolator.TickRate() == 30);
}

TESSERA_TEST(taking_in_a_buffer_and_a_state_and_showing_a_frame_allocate_nothing) {
    Rig rig(2, 12);
    rig.interpolator.OnEnter(0, kMobType);
    rig.Regular(60);
    std::vector<std::vector<uint32_t>> states;
    for (uint64_t t = 0; t < 64; ++t) {
        states.push_back(MobState(rig.schema, static_cast<double>(t) * 0.05));
    }
    double out[3];
    uint32_t highest = 0;
    uint64_t record_tick = rig.tick;
    {
        allocation_test::AllocationScope scope;
        for (int step = 0; step < 2000; ++step) {
            rig.interpolator.Advance(1.0);
            if (step % 250 == 100) {
                rig.interpolator.Advance(9.0);
                for (int k = 0; k < 9; ++k) {
                    rig.interpolator.OnBuffer(++rig.tick);
                }
            }
            rig.interpolator.OnBuffer(++rig.tick);
            const std::vector<uint32_t>& words = states[static_cast<size_t>(step) % states.size()];
            rig.interpolator.OnRecord(0, ++record_tick, words.data());
            (void)rig.interpolator.Read(0, kPosition, out);
            highest = std::max(highest, rig.Delay());
        }
        TESSERA_CHECK(scope.Count() == 0);
    }
    TESSERA_CHECK(highest > 2);
}

TESSERA_TEST(clear_forgets_the_tick_rate_and_the_highest_rate_is_taken) {
    Rig rig(2, 8);
    TESSERA_CHECK(rig.interpolator.TickRate() == 30);
    rig.interpolator.Clear();
    TESSERA_CHECK(rig.interpolator.TickRate() == 0);
    TESSERA_CHECK(!rig.interpolator.Enabled());
    // Set up again without giving a rate: nothing is measured, the old rate did not survive.
    InterpolationConfig config;
    config.delay_ticks = 2;
    config.max_delay_ticks = 8;
    TESSERA_CHECK(rig.interpolator.Configure(config, nullptr));
    TESSERA_CHECK(rig.interpolator.TickRate() == 0);
    rig.interpolator.Reset(8);
    rig.Regular(60);
    rig.Pause(9.0);
    rig.Burst(9);
    TESSERA_CHECK(rig.Delay() == 2 && rig.Stats().delay_changes == 0);

    rig.interpolator.SetTickRate(Interpolator::kMaxTickRate);
    TESSERA_CHECK(rig.interpolator.TickRate() == Interpolator::kMaxTickRate);
    rig.Regular(2000);
    rig.Pause(40.0);
    rig.Burst(2);
    TESSERA_CHECK(rig.Delay() > 2); // it measures at the highest rate
}

namespace {

// What a brute-force reading of every arrival of the last `span` ticks says, for the windows to be held
// against: nothing is dropped, nothing is a queue.
struct Oracle {
    struct Entry {
        double at;
        double transit;
    };
    std::vector<Entry> all;

    void Add(double at, double transit) {
        all.push_back({at, transit});
    }
    double Min(double now, double span) const {
        double low = std::numeric_limits<double>::infinity();
        for (const Entry& e : all) {
            if (e.at >= now - span) {
                low = std::min(low, e.transit);
            }
        }
        return low;
    }
    double Max(double now, double span) const {
        double high = -std::numeric_limits<double>::infinity();
        for (const Entry& e : all) {
            if (e.at >= now - span) {
                high = std::max(high, e.transit);
            }
        }
        return high;
    }
};

} // namespace

// Buffers that are kept for the minimum of the last 10 seconds come to more than a tick of time when they
// arrive late and out of order. The window has room for 64 more than one a tick, and a rate of 10 with 131
// buffers in 10 seconds uses 32 of them: with less room the oldest would be lost and the floor would be
// wrong.
TESSERA_TEST(the_floor_window_keeps_every_buffer_up_to_its_slack) {
    ReplicationSchema schema = MakeTestSchema();
    Interpolator interpolator(schema);
    InterpolationConfig config;
    config.delay_ticks = 1;
    config.max_delay_ticks = 30;
    interpolator.Configure(config, nullptr);
    interpolator.Reset(8);
    interpolator.SetTickRate(10);
    // Older and older ticks, so that each buffer is later than the last: the minimum keeps all of them.
    const double step = 100.0 / 131.0;
    Oracle oracle;
    double arrival = 0.0;
    uint64_t tick = 1000000;
    bool matched = true;
    for (int i = 0; i < 400; ++i) {
        interpolator.Advance(step);
        arrival += step;
        interpolator.OnBuffer(--tick);
        const double transit = arrival - static_cast<double>(tick);
        oracle.Add(arrival, transit);
        const double lateness = (transit - oracle.Min(arrival, 100.0)) * 1000.0 / 10.0;
        matched = matched && Near(interpolator.Stats().lateness_ms, lateness, 1e-6);
    }
    TESSERA_CHECK(matched);
}

// The same for the maximum of the last second: a stream that sends ticks a little faster than time goes keeps
// each buffer less late than the one before, and the maximum keeps all of them. At 100 a second, 115 buffers
// in a second use 15 of the 64 extra places.
TESSERA_TEST(the_peak_window_keeps_every_buffer_up_to_its_slack) {
    ReplicationSchema schema = MakeTestSchema();
    Interpolator interpolator(schema);
    InterpolationConfig config;
    config.delay_ticks = 1;
    config.max_delay_ticks = 30;
    interpolator.Configure(config, nullptr);
    interpolator.Reset(8);
    interpolator.SetTickRate(100);
    const double step = 100.0 / 115.0;
    Oracle oracle;
    double arrival = 0.0;
    uint64_t tick = 1000;
    bool matched = true;
    bool rose = false;
    for (int i = 0; i < 400; ++i) {
        interpolator.Advance(step);
        arrival += step;
        interpolator.OnBuffer(++tick);
        oracle.Add(arrival, arrival - static_cast<double>(tick));
        const double floor = oracle.Min(arrival, 1000.0);
        const double wanted = std::ceil(oracle.Max(arrival, 100.0) - floor + 0.02 * 100.0 - 1e-9);
        const uint32_t expected = static_cast<uint32_t>(std::min(std::max(wanted, 1.0), 30.0));
        matched = matched && interpolator.DelayTicks() == expected;
        rose = rose || expected > 10;
    }
    TESSERA_CHECK(rose); // the stream is one that asks for a long delay
    TESSERA_CHECK(matched);
}
