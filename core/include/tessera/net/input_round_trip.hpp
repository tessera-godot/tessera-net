// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <cstdint>

namespace tessera::net {

/// What `InputRoundTrip` knows at one moment.
struct InputRoundTripStats {
    uint32_t samples = 0;   ///< Round trips in the window, at most `InputRoundTrip::kWindow`.
    double mean_ms = -1.0;  ///< Their mean; -1 while there are no samples.
    double worst_ms = -1.0; ///< The longest of them; -1 while there are no samples.
    double last_ms = -1.0;  ///< The newest; -1 while there are no samples.
    int64_t silent_ms = 0;  ///< How long the server has been silent about inputs that wait; see `Stats`.
};

/// Measures how long the inputs of a client take to come back confirmed: the time from sending an input to
/// seeing that the server used it. The clock is not read here; the caller gives the time of each event in
/// whole milliseconds, from any clock that only goes forward, so the numbers are exact in a test and the
/// resolution is 1 ms.
///
/// Call `Sent` with the sequence number `ClientReplica::SendInput` returned, and `Confirmed` with
/// `ClientReplica::ConfirmedInputSequence()` whenever the client was polled. The round trip has a floor of
/// one to two ticks of the server: the confirmation comes in the next state buffer after the input was used.
/// Only the newest 120 round trips count, and nothing here allocates.
class InputRoundTrip {
public:
    static constexpr uint32_t kWindow = 120; ///< Round trips kept for the mean and the worst.
    /// Inputs that wait for a confirmation; the oldest is dropped (the silence still counts from it).
    static constexpr uint32_t kMaxWaiting = 256;

    /// An input with this sequence number was sent at `now_ms`. A sequence of 0, or one already waiting, is
    /// ignored.
    void Sent(uint32_t sequence, int64_t now_ms) noexcept;

    /// The server has confirmed inputs up to `sequence` (0 means none). Returns true when this is news: the
    /// sequence is newer than the last one confirmed (sequence numbers go round after 0xFFFFFFFF). Then the
    /// round trip of that input is measured, if it was waiting, and the older inputs that still wait are
    /// forgotten without a sample: the server used them, but a later input is the one that was seen.
    /// Otherwise returns false and changes nothing.
    bool Confirmed(uint32_t sequence, int64_t now_ms) noexcept;

    /// The numbers now. `silent_ms` is 0 when no input waits for a confirmation; otherwise it is the time
    /// from the later of the last news and the sending of the oldest input that was not confirmed (one that
    /// left a full ring counts too) until `now_ms`. A player who sends nothing has no input that waits, so
    /// the number stays 0 for them; it is also 0 when the server has nothing new to say about the inputs,
    /// which a quiet scene can look like, so read it only while inputs are going out.
    InputRoundTripStats Stats(int64_t now_ms) const noexcept;

    /// How many inputs wait for a confirmation.
    uint32_t Waiting() const noexcept;

    /// Forgets everything, the last confirmation included.
    void Reset() noexcept;

private:
    struct Entry {
        uint32_t sequence = 0;
        int64_t sent_ms = 0;
    };

    void AddSample(int64_t round_trip_ms) noexcept;

    std::array<Entry, kMaxWaiting> waiting_{}; // a ring, the oldest at head_
    uint32_t head_ = 0;
    uint32_t count_ = 0;
    std::array<int64_t, kWindow> samples_{}; // a ring of round trips
    uint32_t sample_head_ = 0;
    uint32_t sample_count_ = 0;
    int64_t sample_sum_ = 0;
    uint32_t last_confirmed_ = 0;
    int64_t last_news_ms_ = 0;
    bool any_news_ = false;
    int64_t dropped_sent_ms_ = 0; // when the first input that left a full ring was sent, while no news came
    bool any_dropped_ = false;
};

} // namespace tessera::net
