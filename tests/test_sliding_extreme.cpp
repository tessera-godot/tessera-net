// SPDX-License-Identifier: Apache-2.0
// The sliding minimum and maximum: the extreme of the values of the last stretch of time, in a ring that
// never grows.
#include "allocation_counter.hpp"
#include "tessera/net/sliding_extreme.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

using namespace tessera::net;

namespace {

bool Near(double a, double b, double tolerance = 1e-12) {
    return std::fabs(a - b) <= tolerance;
}

} // namespace

TESSERA_TEST(an_empty_window_has_no_extreme_and_a_bad_shape_is_refused) {
    SlidingExtreme window;
    window.Add(0.0, 5.0); // before Configure
    TESSERA_CHECK(window.Empty());
    TESSERA_CHECK(window.Extreme() == 0.0);
    TESSERA_CHECK(window.Size() == 0);

    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    TESSERA_CHECK(window.Configure(SlidingExtreme::Kind::Min, 10.0, 8));
    window.Add(1.0, 7.0);
    TESSERA_CHECK(window.Extreme() == 7.0);
    // A bad shape is refused and what was there stays.
    const double bad_spans[] = {0.0, -1.0, nan, inf};
    for (const double span : bad_spans) {
        TESSERA_CHECK(!window.Configure(SlidingExtreme::Kind::Max, span, 8));
    }
    TESSERA_CHECK(!window.Configure(SlidingExtreme::Kind::Max, 5.0, 0));
    TESSERA_CHECK(window.Size() == 1 && window.Extreme() == 7.0);
    TESSERA_CHECK(window.Configure(SlidingExtreme::Kind::Min, 0.001, 1));
    TESSERA_CHECK(window.Empty());
}

TESSERA_TEST(a_min_window_keeps_the_smallest_value_of_the_span) {
    SlidingExtreme window;
    TESSERA_CHECK(window.Configure(SlidingExtreme::Kind::Min, 10.0, 64));
    window.Add(0.0, 5.0);
    window.Add(1.0, 3.0);
    window.Add(2.0, 4.0);
    TESSERA_CHECK(window.Extreme() == 3.0);
    window.Add(11.5, 9.0); // the entries at 0 and 1 are more than 10 old now
    TESSERA_CHECK(window.Extreme() == 4.0);
    window.Add(12.1, 100.0); // and the one at 2
    TESSERA_CHECK(window.Extreme() == 9.0);
}

TESSERA_TEST(a_max_window_keeps_the_largest_value_of_the_span) {
    SlidingExtreme window;
    TESSERA_CHECK(window.Configure(SlidingExtreme::Kind::Max, 10.0, 64));
    window.Add(0.0, 5.0);
    window.Add(1.0, 8.0);
    window.Add(2.0, 6.0);
    TESSERA_CHECK(window.Extreme() == 8.0);
    window.Add(11.5, 1.0);
    TESSERA_CHECK(window.Extreme() == 6.0);
    window.Add(12.1, 0.0);
    TESSERA_CHECK(window.Extreme() == 1.0);
}

TESSERA_TEST(an_entry_exactly_the_span_old_stays_and_one_a_little_older_goes) {
    SlidingExtreme window;
    TESSERA_CHECK(window.Configure(SlidingExtreme::Kind::Min, 10.0, 8));
    window.Add(0.0, 1.0);
    window.Add(10.0, 5.0);
    TESSERA_CHECK(window.Extreme() == 1.0);
    window.Add(10.0001, 7.0);
    TESSERA_CHECK(window.Extreme() == 5.0);
}

TESSERA_TEST(equal_values_keep_the_newest_so_that_it_leaves_later) {
    SlidingExtreme window;
    TESSERA_CHECK(window.Configure(SlidingExtreme::Kind::Max, 5.0, 8));
    window.Add(0.0, 7.0);
    window.Add(3.0, 7.0);
    TESSERA_CHECK(window.Size() == 1); // the older equal value cannot be the extreme any longer
    window.Add(6.0, 1.0);              // the one at 0 is 6 old and goes; the one at 3 stays
    TESSERA_CHECK(window.Extreme() == 7.0);
    window.Add(8.5, 1.0); // the one at 3 is 5.5 old and goes
    TESSERA_CHECK(window.Extreme() == 1.0);
}

TESSERA_TEST(the_extreme_matches_a_scan_of_everything_seen) {
    SlidingExtreme smallest;
    SlidingExtreme largest;
    TESSERA_CHECK(smallest.Configure(SlidingExtreme::Kind::Min, 2.0, 4096));
    TESSERA_CHECK(largest.Configure(SlidingExtreme::Kind::Max, 0.5, 4096));
    std::mt19937 random(12345);
    std::uniform_real_distribution<double> step(0.0, 0.3);
    std::uniform_real_distribution<double> value(-50.0, 50.0);
    std::vector<double> times;
    std::vector<double> values;
    double now = 0.0;
    bool agreed = true;
    for (int i = 0; i < 20000; ++i) {
        now += step(random);
        const double v = value(random);
        times.push_back(now);
        values.push_back(v);
        smallest.Add(now, v);
        largest.Add(now, v);
        double low = std::numeric_limits<double>::infinity();
        double high = -std::numeric_limits<double>::infinity();
        for (size_t k = times.size(); k > 0; --k) {
            const size_t at = k - 1;
            if (now - times[at] > 2.0) {
                break;
            }
            low = std::min(low, values[at]);
        }
        for (size_t k = times.size(); k > 0; --k) {
            const size_t at = k - 1;
            if (now - times[at] > 0.5) {
                break;
            }
            high = std::max(high, values[at]);
        }
        if (smallest.Extreme() != low || largest.Extreme() != high) {
            agreed = false;
            break;
        }
    }
    TESSERA_CHECK(agreed);
}

TESSERA_TEST(a_full_ring_drops_the_oldest_entry_instead_of_growing) {
    SlidingExtreme window;
    TESSERA_CHECK(window.Configure(SlidingExtreme::Kind::Min, 1000.0, 4));
    window.Add(0.0, 1.0);
    window.Add(1.0, 2.0);
    window.Add(2.0, 3.0);
    window.Add(3.0, 4.0);
    TESSERA_CHECK(window.Size() == 4);
    TESSERA_CHECK(window.Extreme() == 1.0);
    window.Add(4.0, 5.0); // the 1 leaves to make room
    TESSERA_CHECK(window.Size() == 4);
    TESSERA_CHECK(window.Extreme() == 2.0);
    bool bounded = true;
    for (int i = 0; i < 1000; ++i) {
        window.Add(5.0 + i, 6.0 + i);
        bounded = bounded && window.Size() <= 4;
    }
    TESSERA_CHECK(bounded);
    TESSERA_CHECK(window.Size() == 4);
}

TESSERA_TEST(adding_to_a_window_never_allocates) {
    SlidingExtreme smallest;
    SlidingExtreme largest;
    TESSERA_CHECK(smallest.Configure(SlidingExtreme::Kind::Min, 5.0, 400));
    TESSERA_CHECK(largest.Configure(SlidingExtreme::Kind::Max, 5.0, 64));
    std::mt19937 random(7);
    std::uniform_real_distribution<double> value(-10.0, 10.0);
    double sum = 0.0;
    {
        allocation_test::AllocationScope scope;
        double now = 0.0;
        for (int i = 0; i < 10000; ++i) {
            now += 0.01;
            const double v = (i % 7 == 0) ? 3.0 : value(random); // peaks, equal values and the rest
            smallest.Add(now, v);
            largest.Add(now, v);
            sum += smallest.Extreme() + largest.Extreme() + smallest.Size() + largest.Size();
        }
        smallest.Clear();
        largest.Clear();
        smallest.Add(now + 1.0, 1.0);
        largest.Add(now + 1.0, 2.0);
        TESSERA_CHECK(scope.Count() == 0);
    }
    TESSERA_CHECK(smallest.Extreme() == 1.0 && largest.Extreme() == 2.0);
    TESSERA_CHECK(sum != 0.0);
}

TESSERA_TEST(clear_forgets_the_values_and_keeps_the_shape_and_bad_input_is_ignored) {
    SlidingExtreme window;
    TESSERA_CHECK(window.Configure(SlidingExtreme::Kind::Min, 3.0, 16));
    window.Add(0.0, 5.0);
    window.Add(1.0, 2.0);
    window.Clear();
    TESSERA_CHECK(window.Empty() && window.Extreme() == 0.0);
    window.Add(0.5, 9.0); // an earlier time than before the Clear is fine again
    window.Add(2.0, 4.0);
    TESSERA_CHECK(window.Extreme() == 4.0);
    window.Add(4.0, 8.0); // 0.5 is 3.5 old: gone; the span of 3 is still the one that was configured
    TESSERA_CHECK(window.Extreme() == 4.0 && window.Size() == 2);

    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const uint32_t size = window.Size();
    window.Add(nan, 1.0);
    window.Add(5.0, nan);
    window.Add(inf, 1.0);
    window.Add(5.0, inf);
    window.Add(3.0, -100.0); // before the newest time added
    TESSERA_CHECK(window.Size() == size && window.Extreme() == 4.0);
    TESSERA_CHECK(Near(window.Extreme(), 4.0));
}
