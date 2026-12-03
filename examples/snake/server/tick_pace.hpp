// SPDX-License-Identifier: Apache-2.0
// How fast the ticks of the server really run: the time between the start of one tick of the game and the
// start of the next, and what the game itself takes in one. It never reads the clock: the game gives it the
// instants, so a test can give it any.
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace snake {

class TickPace {
public:
    using Clock = std::chrono::steady_clock;

    /// `period_seconds` is the time a tick should take. A tick that starts more than one and a half periods
    /// after the one before it is counted as late.
    explicit TickPace(double period_seconds);

    /// One tick of the game: when it started and when it ended.
    void Record(Clock::time_point start, Clock::time_point end);

    /// The line for the window since the last one, and a new window starts, when `interval` is above zero and
    /// the window holds at least two ticks and is `interval` old (it started at its first tick). Otherwise
    /// nothing. The gap between the last tick of the window before and the first of the new one counts in
    /// the new window, so that a stall at the turn of a window is not lost.
    std::optional<std::string> TakeLine(Clock::time_point now, std::chrono::seconds interval);

private:
    double period_seconds_;
    std::optional<Clock::time_point> last_start_;
    Clock::time_point window_start_{};
    // Where the first gap of the window starts: the last tick of the window before.
    Clock::time_point origin_{};
    uint32_t ticks_ = 0;
    uint32_t gaps_ = 0;
    double worst_gap_seconds_ = 0.0;
    double worst_sim_seconds_ = 0.0;
    uint32_t late_ = 0;
};

} // namespace snake
