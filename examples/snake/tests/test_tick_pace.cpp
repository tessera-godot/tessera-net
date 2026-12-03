// SPDX-License-Identifier: Apache-2.0
// The line about the pace of the ticks: the instants are given by the test, never read from the clock.
#include "server/tick_pace.hpp"
#include "test_support.hpp"

#include <chrono>
#include <cstdint>
#include <string>

using snake::TickPace;
using std::chrono::microseconds;
using std::chrono::seconds;

namespace {

constexpr int64_t kTick = 33333; // a tick at 30 Hz, in microseconds

TickPace::Clock::time_point At(int64_t microseconds_from_start) {
    return TickPace::Clock::time_point{} + microseconds(microseconds_from_start);
}

// A tick that starts at `start` and takes `sim` microseconds.
void Tick(TickPace& pace, int64_t start, int64_t sim = 1000) {
    pace.Record(At(start), At(start + sim));
}

// `count` ticks one after the other from `start`, one `gap` after the one before. Returns where the next
// would start.
int64_t Run(TickPace& pace, int64_t start, int count, int64_t gap = kTick, int64_t sim = 1000) {
    for (int i = 0; i < count; ++i) {
        Tick(pace, start, sim);
        start += gap;
    }
    return start;
}

} // namespace

TESSERA_TEST(steady_ticks_give_thirty) {
    TickPace pace(1.0 / 30.0);
    Run(pace, 0, 31);
    const std::optional<std::string> line = pace.TakeLine(At(1'000'000), seconds(1));
    TESSERA_CHECK(line.has_value());
    TESSERA_CHECK(line.value_or("") == "pace tps=30.00 worst_gap_ms=33.3 worst_sim_ms=1.0 late=0");
}

TESSERA_TEST(a_slow_tick_is_not_late_yet) {
    TickPace pace(1.0 / 30.0);
    // 40 ms is 1.2 periods: slower than it should be, but the line only counts a tick as late past 1.5.
    Run(pace, 0, 26, 40'000);
    const std::optional<std::string> line = pace.TakeLine(At(1'000'000), seconds(1));
    TESSERA_CHECK(line.has_value());
    TESSERA_CHECK(line.value_or("") == "pace tps=25.00 worst_gap_ms=40.0 worst_sim_ms=1.0 late=0");
}

TESSERA_TEST(a_stall_is_the_worst_gap) {
    TickPace pace(1.0 / 30.0);
    // 20 gaps: 19 of a tick and one of 80 ms, 713327 us in all, so 20 / 0.713327 = 28.04 a second.
    int64_t next = Run(pace, 0, 10);
    next += 80'000 - kTick;
    Run(pace, next, 11);
    const std::optional<std::string> line = pace.TakeLine(At(1'000'000), seconds(1));
    TESSERA_CHECK(line.has_value());
    TESSERA_CHECK(line.value_or("") == "pace tps=28.04 worst_gap_ms=80.0 worst_sim_ms=1.0 late=1");
}

TESSERA_TEST(no_line_before_the_interval) {
    TickPace pace(1.0 / 30.0);
    Run(pace, 0, 15);
    TESSERA_CHECK(!pace.TakeLine(At(500'000), seconds(1)).has_value());
    // A window that is not due is not lost: it is still there when it is.
    TESSERA_CHECK(pace.TakeLine(At(1'000'000), seconds(1)).has_value());
    // With no interval there is never a line, however old the window.
    TickPace silent(1.0 / 30.0);
    Run(silent, 0, 100);
    TESSERA_CHECK(!silent.TakeLine(At(100'000'000), seconds(0)).has_value());
}

TESSERA_TEST(a_window_with_one_tick_gives_no_line) {
    TickPace pace(1.0 / 30.0);
    Tick(pace, 0);
    TESSERA_CHECK(!pace.TakeLine(At(10'000'000), seconds(1)).has_value());
    TickPace empty(1.0 / 30.0);
    TESSERA_CHECK(!empty.TakeLine(At(10'000'000), seconds(1)).has_value());
}

TESSERA_TEST(the_next_window_starts_clean) {
    TickPace pace(1.0 / 30.0);
    // The first window: 31 steady ticks, from 0 to 999990 us.
    int64_t next = Run(pace, 0, 31);
    TESSERA_CHECK(pace.TakeLine(At(1'000'000), seconds(1)).has_value());
    // The second: the first tick comes 90 ms after the last of the first window, and then 30 steady ones. That
    // gap is the stall at the turn, and it belongs to this window.
    next += 90'000 - kTick;
    next = Run(pace, next, 31);
    const std::optional<std::string> second = pace.TakeLine(At(next + 1'000'000), seconds(1));
    TESSERA_CHECK(second.has_value());
    // 31 gaps (the one at the turn and 30 steady ones) in 90000 + 30 * 33333 = 1089990 us: 28.44 a second.
    TESSERA_CHECK(second.value_or("") == "pace tps=28.44 worst_gap_ms=90.0 worst_sim_ms=1.0 late=1");
    // The third has nothing to carry over: the worst gap and the late ones are its own.
    next = Run(pace, next, 31);
    const std::optional<std::string> third = pace.TakeLine(At(next + 2'000'000), seconds(1));
    TESSERA_CHECK(third.has_value());
    TESSERA_CHECK(third.value_or("") == "pace tps=30.00 worst_gap_ms=33.3 worst_sim_ms=1.0 late=0");
}

TESSERA_TEST(a_stall_at_a_window_turn_lowers_the_rate) {
    TickPace pace(1.0 / 30.0);
    int64_t next = Run(pace, 0, 31);
    TESSERA_CHECK(pace.TakeLine(At(1'000'000), seconds(1)).has_value());
    // The server stops for 2 s between the last tick of the window and the first of the next. Those 2 s are
    // part of the second window: 31 gaps in 2000000 + 30 * 33333 = 2999990 us, 10.33 a second, not 30.
    next += 2'000'000 - kTick;
    next = Run(pace, next, 31);
    const std::optional<std::string> line = pace.TakeLine(At(next + 1'000'000), seconds(1));
    TESSERA_CHECK(line.has_value());
    TESSERA_CHECK(line.value_or("") == "pace tps=10.33 worst_gap_ms=2000.0 worst_sim_ms=1.0 late=1");
}

TESSERA_TEST(slow_simulation_shows) {
    TickPace pace(1.0 / 30.0);
    int64_t next = Run(pace, 0, 10);
    Tick(pace, next, 12'000);
    next += kTick;
    Run(pace, next, 20);
    const std::optional<std::string> line = pace.TakeLine(At(1'000'000), seconds(1));
    TESSERA_CHECK(line.has_value());
    TESSERA_CHECK(line.value_or("").find("worst_sim_ms=12.0") != std::string::npos);
}
