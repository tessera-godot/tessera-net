// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace tessera::net {

/// The smallest or the largest of the values seen in the last stretch of time, kept as a monotonic queue in a
/// ring of fixed size: the memory is taken by `Configure`, and nothing allocates after that.
///
/// The time is a number of the caller's own (seconds, ticks, anything that only grows) and `span` is a
/// stretch of it. A value stays while it is no more than `span` older than the newest time seen.
class SlidingExtreme {
public:
    enum class Kind { Min, Max };

    /// Takes the memory for at most `capacity` entries and forgets everything. False, changing nothing, for a
    /// span that is not a number above 0, or a capacity of 0 (or one the memory cannot hold).
    bool Configure(Kind kind, double span, uint32_t capacity);

    /// A value seen at time `at`. Ignored: a value or a time that is not finite, a time before the newest one
    /// added, and anything before `Configure`. Entries older than `span` before `at` leave (one exactly
    /// `span` old stays). When the ring is full the oldest entry leaves to make room. Never allocates.
    void Add(double at, double value) noexcept;

    bool Empty() const noexcept {
        return size_ == 0;
    }
    /// The smallest (`Min`) or largest (`Max`) value kept; 0 while empty.
    double Extreme() const noexcept;
    /// How many entries are kept (the ones that can still become the extreme), not how many values were seen.
    uint32_t Size() const noexcept {
        return size_;
    }
    /// Forgets the values and keeps the kind, the span and the memory.
    void Clear() noexcept;
    size_t MemoryBytes() const noexcept {
        return (times_.capacity() + values_.capacity()) * sizeof(double);
    }

private:
    Kind kind_ = Kind::Min;
    double span_ = 0.0;
    std::vector<double> times_;
    std::vector<double> values_;
    uint32_t head_ = 0; // where the oldest entry is
    uint32_t size_ = 0;
    double newest_time_ = 0.0;
};

} // namespace tessera::net
