// SPDX-License-Identifier: Apache-2.0
#include "server/tick_pace.hpp"

#include <algorithm>
#include <cstdio>

namespace snake {

namespace {

using Seconds = std::chrono::duration<double>;

// A tick that starts this many periods after the one before it is late.
constexpr double kLatePeriods = 1.5;

} // namespace

TickPace::TickPace(double period_seconds) : period_seconds_(period_seconds) {}

void TickPace::Record(Clock::time_point start, Clock::time_point end) {
    if (last_start_) {
        const double gap = Seconds(start - *last_start_).count();
        worst_gap_seconds_ = std::max(worst_gap_seconds_, gap);
        if (gap > kLatePeriods * period_seconds_) {
            ++late_;
        }
    }
    if (ticks_ == 0) {
        window_start_ = start;
    }
    ++ticks_;
    last_start_ = start;
    worst_sim_seconds_ = std::max(worst_sim_seconds_, Seconds(end - start).count());
}

std::optional<std::string> TickPace::TakeLine(Clock::time_point now, std::chrono::seconds interval) {
    if (interval.count() <= 0 || ticks_ < 2 || now - window_start_ < interval) {
        return std::nullopt;
    }
    const double span = Seconds(*last_start_ - window_start_).count();
    const double ticks_per_second = span > 0.0 ? static_cast<double>(ticks_ - 1) / span : 0.0;
    char text[96];
    std::snprintf(text, sizeof text, "pace tps=%.2f worst_gap_ms=%.1f worst_sim_ms=%.1f late=%u",
                  ticks_per_second, worst_gap_seconds_ * 1000.0, worst_sim_seconds_ * 1000.0, late_);
    // A new window: the last start stays, so that the gap to the next tick is counted in the new one.
    ticks_ = 0;
    worst_gap_seconds_ = 0.0;
    worst_sim_seconds_ = 0.0;
    late_ = 0;
    return std::string(text);
}

} // namespace snake
