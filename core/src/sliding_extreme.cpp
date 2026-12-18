// SPDX-License-Identifier: Apache-2.0
#include "tessera/net/sliding_extreme.hpp"

#include <cmath>
#include <new>
#include <stdexcept>
#include <utility>

namespace tessera::net {

bool SlidingExtreme::Configure(Kind kind, double span, uint32_t capacity) {
    if (!std::isfinite(span) || !(span > 0.0) || capacity == 0) {
        return false;
    }
    try {
        std::vector<double> times(capacity);
        std::vector<double> values(capacity);
        times_ = std::move(times);
        values_ = std::move(values);
    } catch (const std::bad_alloc&) {
        return false;
    } catch (const std::length_error&) {
        return false;
    }
    kind_ = kind;
    span_ = span;
    Clear();
    return true;
}

void SlidingExtreme::Add(double at, double value) noexcept {
    const uint32_t capacity = static_cast<uint32_t>(times_.size());
    if (capacity == 0 || !std::isfinite(at) || !std::isfinite(value)) {
        return;
    }
    if (size_ > 0 && at < newest_time_) {
        return;
    }
    newest_time_ = at;
    // An entry that is no better than the new one, and older, can never be the extreme again.
    while (size_ > 0) {
        const uint32_t last = (head_ + size_ - 1) % capacity;
        const bool worse = kind_ == Kind::Min ? values_[last] >= value : values_[last] <= value;
        if (!worse) {
            break;
        }
        --size_;
    }
    if (size_ == capacity) {
        head_ = (head_ + 1) % capacity; // the oldest leaves to make room
        --size_;
    }
    const uint32_t slot = (head_ + size_) % capacity;
    times_[slot] = at;
    values_[slot] = value;
    ++size_;
    while (size_ > 1 && at - times_[head_] > span_) {
        head_ = (head_ + 1) % capacity;
        --size_;
    }
}

double SlidingExtreme::Extreme() const noexcept {
    return size_ == 0 ? 0.0 : values_[head_];
}

void SlidingExtreme::Clear() noexcept {
    head_ = 0;
    size_ = 0;
    newest_time_ = 0.0;
}

} // namespace tessera::net
