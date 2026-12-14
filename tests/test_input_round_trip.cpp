// SPDX-License-Identifier: Apache-2.0
#include "tessera/net/input_round_trip.hpp"
#include "test_support.hpp"

#include <cstdint>

using namespace tessera::net;

namespace {

// Sends the input `sequence` at `at_ms` and confirms it `round_trip_ms` later.
void Exchange(InputRoundTrip& rt, uint32_t sequence, int64_t at_ms, int64_t round_trip_ms) {
    rt.Sent(sequence, at_ms);
    rt.Confirmed(sequence, at_ms + round_trip_ms);
}

} // namespace

TESSERA_TEST(round_trip_starts_empty) {
    InputRoundTrip rt;
    const InputRoundTripStats stats = rt.Stats(1000);
    TESSERA_CHECK(stats.samples == 0);
    TESSERA_CHECK(stats.mean_ms == -1.0 && stats.worst_ms == -1.0 && stats.last_ms == -1.0);
    TESSERA_CHECK(stats.silent_ms == 0);
    TESSERA_CHECK(rt.Waiting() == 0);
}

TESSERA_TEST(round_trip_one_input) {
    InputRoundTrip rt;
    rt.Sent(1, 0);
    TESSERA_CHECK(rt.Confirmed(1, 50));
    const InputRoundTripStats stats = rt.Stats(60);
    TESSERA_CHECK(stats.samples == 1);
    TESSERA_CHECK(stats.mean_ms == 50.0 && stats.worst_ms == 50.0 && stats.last_ms == 50.0);
    TESSERA_CHECK(stats.silent_ms == 0); // nothing waits
}

TESSERA_TEST(round_trip_window_keeps_the_newest_120) {
    InputRoundTrip rt;
    uint32_t sequence = 0;
    int64_t at = 0;
    for (int i = 0; i < 10; ++i) {
        Exchange(rt, ++sequence, at += 10, 1000);
    }
    for (int i = 0; i < 120; ++i) {
        Exchange(rt, ++sequence, at += 10, 40);
    }
    InputRoundTripStats stats = rt.Stats(at + 100);
    TESSERA_CHECK(stats.samples == 120);
    TESSERA_CHECK(stats.mean_ms == 40.0);
    TESSERA_CHECK(stats.worst_ms == 40.0); // the slow ones left the window
    Exchange(rt, ++sequence, at += 10, 200);
    for (int i = 0; i < 119; ++i) {
        Exchange(rt, ++sequence, at += 10, 40);
    }
    stats = rt.Stats(at + 100);
    TESSERA_CHECK(stats.samples == 120 && stats.worst_ms == 200.0);
    for (int i = 0; i < 120; ++i) {
        Exchange(rt, ++sequence, at += 10, 40);
    }
    stats = rt.Stats(at + 100);
    TESSERA_CHECK(stats.samples == 120 && stats.worst_ms == 40.0 && stats.mean_ms == 40.0);
}

TESSERA_TEST(round_trip_goes_round_with_the_sequence_numbers) {
    InputRoundTrip rt;
    rt.Sent(0xFFFFFFFEu, 0);
    rt.Sent(0xFFFFFFFFu, 10);
    rt.Sent(1, 20); // after 0xFFFFFFFF comes 1
    rt.Sent(2, 30);
    TESSERA_CHECK(rt.Confirmed(0xFFFFFFFFu, 60));
    TESSERA_CHECK(rt.Stats(60).last_ms == 50.0);
    TESSERA_CHECK(rt.Confirmed(1, 80)); // newer, across the turn
    TESSERA_CHECK(rt.Stats(80).last_ms == 60.0);
    TESSERA_CHECK(!rt.Confirmed(0xFFFFFFFEu, 90));
    TESSERA_CHECK(rt.Stats(90).samples == 2);
}

TESSERA_TEST(round_trip_ignores_confirmations_that_are_not_news) {
    InputRoundTrip rt;
    for (uint32_t i = 1; i <= 5; ++i) {
        rt.Sent(i, static_cast<int64_t>(i - 1) * 10);
    }
    TESSERA_CHECK(rt.Confirmed(3, 100));
    TESSERA_CHECK(rt.Stats(100).last_ms == 80.0);
    TESSERA_CHECK(!rt.Confirmed(2, 110));
    TESSERA_CHECK(!rt.Confirmed(3, 120));
    TESSERA_CHECK(rt.Stats(120).samples == 1);
    TESSERA_CHECK(rt.Confirmed(5, 130));
    TESSERA_CHECK(rt.Stats(130).last_ms == 90.0);
    TESSERA_CHECK(rt.Stats(130).samples == 2);
}

TESSERA_TEST(round_trip_nothing_confirmed_is_silence_from_the_oldest_input) {
    InputRoundTrip rt;
    rt.Sent(1, 0);
    rt.Sent(2, 10);
    const InputRoundTripStats stats = rt.Stats(500);
    TESSERA_CHECK(stats.samples == 0);
    TESSERA_CHECK(stats.silent_ms == 500);
    TESSERA_CHECK(!rt.Confirmed(0, 600));
    TESSERA_CHECK(rt.Stats(600).samples == 0);
}

TESSERA_TEST(round_trip_several_inputs_confirmed_at_once_are_one_sample) {
    InputRoundTrip rt;
    rt.Sent(1, 0);
    rt.Sent(2, 10);
    rt.Sent(3, 20);
    TESSERA_CHECK(rt.Confirmed(3, 100));
    const InputRoundTripStats stats = rt.Stats(100);
    TESSERA_CHECK(stats.samples == 1 && stats.last_ms == 80.0);
    TESSERA_CHECK(rt.Waiting() == 0);
}

TESSERA_TEST(round_trip_silent_time_counts_from_the_later_of_news_and_sending) {
    InputRoundTrip rt;
    rt.Sent(1, 0);
    rt.Confirmed(1, 50);
    rt.Sent(2, 100);
    rt.Sent(3, 110);
    // The oldest input that waits was sent at 100, after the news at 50.
    TESSERA_CHECK(rt.Stats(400).silent_ms == 300);
    rt.Sent(4, 120);
    rt.Sent(5, 140);
    rt.Confirmed(4, 200);
    // Now the news (200) is later than the sending of the one that waits (140).
    TESSERA_CHECK(rt.Waiting() == 1);
    TESSERA_CHECK(rt.Stats(500).silent_ms == 300);
}

TESSERA_TEST(round_trip_a_full_ring_drops_the_oldest_input) {
    InputRoundTrip rt;
    for (uint32_t i = 1; i <= 300; ++i) {
        rt.Sent(i, static_cast<int64_t>(i));
    }
    TESSERA_CHECK(rt.Waiting() == 256);
    // The silence goes back to the first input that was never confirmed, the ones that left the ring too.
    TESSERA_CHECK(rt.Stats(1000).silent_ms == 999);
    // The input 10 left the ring: the confirmation is news, with no sample.
    TESSERA_CHECK(rt.Confirmed(10, 1000));
    TESSERA_CHECK(rt.Stats(1000).samples == 0);
    TESSERA_CHECK(rt.Waiting() == 256);
    TESSERA_CHECK(rt.Confirmed(100, 1100));
    TESSERA_CHECK(rt.Stats(1100).samples == 1 && rt.Stats(1100).last_ms == 1000.0);
    TESSERA_CHECK(rt.Waiting() == 200);
}

TESSERA_TEST(round_trip_silence_goes_on_growing_after_the_ring_is_full) {
    InputRoundTrip rt;
    // 300 inputs 10 ms apart and not one confirmation: the first 44 left the ring, and the silence is still
    // measured from the first of them.
    for (uint32_t i = 1; i <= 300; ++i) {
        rt.Sent(i, static_cast<int64_t>(i) * 10);
    }
    TESSERA_CHECK(rt.Waiting() == 256);
    TESSERA_CHECK(rt.Stats(3000).silent_ms == 2990);
    TESSERA_CHECK(rt.Stats(5000).silent_ms == 4990);
    TESSERA_CHECK(rt.Stats(60000).silent_ms == 59990);
    // News starts the count again, and what left the ring before it does not matter any more.
    TESSERA_CHECK(rt.Confirmed(100, 6000));
    TESSERA_CHECK(rt.Stats(6100).silent_ms == 100);
    TESSERA_CHECK(rt.Confirmed(300, 7000));
    TESSERA_CHECK(rt.Stats(7500).silent_ms == 0); // nothing waits
    rt.Sent(301, 8000);
    TESSERA_CHECK(rt.Stats(8500).silent_ms == 500);
}

TESSERA_TEST(round_trip_a_clock_that_goes_back_gives_zero_not_a_negative) {
    InputRoundTrip rt;
    rt.Sent(1, 100);
    TESSERA_CHECK(rt.Confirmed(1, 90));
    const InputRoundTripStats stats = rt.Stats(90);
    TESSERA_CHECK(stats.samples == 1 && stats.last_ms == 0.0 && stats.mean_ms == 0.0);
}

TESSERA_TEST(round_trip_reset_forgets_everything) {
    InputRoundTrip rt;
    rt.Sent(5, 0);
    rt.Confirmed(5, 10);
    rt.Sent(6, 20);
    rt.Reset();
    const InputRoundTripStats stats = rt.Stats(1000);
    TESSERA_CHECK(stats.samples == 0 && stats.mean_ms == -1.0 && stats.silent_ms == 0);
    TESSERA_CHECK(rt.Waiting() == 0);
    rt.Sent(1, 20);
    TESSERA_CHECK(rt.Confirmed(1, 50)); // a new connection counts from 1 again
    TESSERA_CHECK(rt.Stats(50).samples == 1 && rt.Stats(50).mean_ms == 30.0);
}

TESSERA_TEST(round_trip_ignores_sequence_0_and_an_input_sent_twice) {
    InputRoundTrip rt;
    rt.Sent(0, 0);
    TESSERA_CHECK(rt.Waiting() == 0);
    rt.Sent(1, 0);
    rt.Sent(1, 5);
    TESSERA_CHECK(rt.Waiting() == 1);
    TESSERA_CHECK(rt.Confirmed(1, 40));
    TESSERA_CHECK(rt.Stats(40).last_ms == 40.0); // from the first sending
}
