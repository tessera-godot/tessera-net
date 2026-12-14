// SPDX-License-Identifier: Apache-2.0
#include "tessera/net/input_round_trip.hpp"

#include <algorithm>

namespace tessera::net {

namespace {

// How far `a` is after `b` in sequence numbers, which go round after 0xFFFFFFFF: positive when `a` is newer.
int32_t After(uint32_t a, uint32_t b) noexcept {
    return static_cast<int32_t>(a - b);
}

} // namespace

void InputRoundTrip::Sent(uint32_t sequence, int64_t now_ms) noexcept {
    if (sequence == 0) {
        return;
    }
    for (uint32_t i = 0; i < count_; ++i) {
        if (waiting_[(head_ + i) % kMaxWaiting].sequence == sequence) {
            return;
        }
    }
    if (count_ == kMaxWaiting) {
        if (!any_dropped_) {
            dropped_sent_ms_ = waiting_[head_].sent_ms; // the silence still counts from it
            any_dropped_ = true;
        }
        head_ = (head_ + 1) % kMaxWaiting; // the oldest goes
        --count_;
    }
    waiting_[(head_ + count_) % kMaxWaiting] = Entry{sequence, now_ms};
    ++count_;
}

bool InputRoundTrip::Confirmed(uint32_t sequence, int64_t now_ms) noexcept {
    if (sequence == 0 || (last_confirmed_ != 0 && After(sequence, last_confirmed_) <= 0)) {
        return false;
    }
    // The inputs up to this one were used. The one that was confirmed gives the sample.
    while (count_ > 0 && After(waiting_[head_].sequence, sequence) <= 0) {
        if (waiting_[head_].sequence == sequence) {
            AddSample(std::max<int64_t>(0, now_ms - waiting_[head_].sent_ms));
        }
        head_ = (head_ + 1) % kMaxWaiting;
        --count_;
    }
    last_confirmed_ = sequence;
    last_news_ms_ = now_ms;
    any_news_ = true;
    any_dropped_ = false; // the news is later than anything that left the ring
    return true;
}

void InputRoundTrip::AddSample(int64_t round_trip_ms) noexcept {
    if (sample_count_ == kWindow) {
        sample_sum_ -= samples_[sample_head_];
        samples_[sample_head_] = round_trip_ms;
        sample_head_ = (sample_head_ + 1) % kWindow;
    } else {
        samples_[(sample_head_ + sample_count_) % kWindow] = round_trip_ms;
        ++sample_count_;
    }
    sample_sum_ += round_trip_ms;
}

InputRoundTripStats InputRoundTrip::Stats(int64_t now_ms) const noexcept {
    InputRoundTripStats stats;
    stats.samples = sample_count_;
    if (sample_count_ > 0) {
        int64_t worst = 0;
        for (uint32_t i = 0; i < sample_count_; ++i) {
            worst = std::max(worst, samples_[i]);
        }
        stats.mean_ms = static_cast<double>(sample_sum_) / static_cast<double>(sample_count_);
        stats.worst_ms = static_cast<double>(worst);
        stats.last_ms = static_cast<double>(samples_[(sample_head_ + sample_count_ - 1) % kWindow]);
    }
    if (count_ > 0) {
        int64_t since = any_dropped_ ? dropped_sent_ms_ : waiting_[head_].sent_ms;
        if (any_news_) {
            since = std::max(since, last_news_ms_);
        }
        stats.silent_ms = std::max<int64_t>(0, now_ms - since);
    }
    return stats;
}

uint32_t InputRoundTrip::Waiting() const noexcept {
    return count_;
}

void InputRoundTrip::Reset() noexcept {
    head_ = 0;
    count_ = 0;
    sample_head_ = 0;
    sample_count_ = 0;
    sample_sum_ = 0;
    last_confirmed_ = 0;
    last_news_ms_ = 0;
    any_news_ = false;
    dropped_sent_ms_ = 0;
    any_dropped_ = false;
}

} // namespace tessera::net
