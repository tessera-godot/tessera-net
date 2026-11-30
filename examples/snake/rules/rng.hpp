// SPDX-License-Identifier: Apache-2.0
// The random numbers of the game: integers only, so that the same seed gives the same numbers on every platform
// and with every compiler.
#pragma once

#include <cstdint>

namespace snake {

/// SplitMix64: a small generator with a state of one number.
class Rng {
public:
    explicit Rng(uint64_t seed);

    /// The next 64 bits.
    uint64_t Next();
    /// A number from 0 up to, and not including, `bound`. Zero when `bound` is zero.
    uint32_t Below(uint32_t bound);
    /// A number from 0 up to, and not including, 1.
    float Unit();
    /// A number from `low` to `high`.
    float Between(float low, float high);

    /// Where the generator is. Two generators with the same state give the same numbers from here on.
    uint64_t State() const noexcept {
        return state_;
    }

private:
    uint64_t state_;
};

} // namespace snake
