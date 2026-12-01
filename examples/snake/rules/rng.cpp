// SPDX-License-Identifier: Apache-2.0
#include "rules/rng.hpp"

namespace snake {

Rng::Rng(uint64_t seed) : state_(seed) {}

uint64_t Rng::Next() {
    state_ += 0x9E3779B97F4A7C15ull;
    uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

uint32_t Rng::Below(uint32_t bound) {
    // The high half of a 64 bit number, scaled to the bound: no division, and no bias worth the name.
    return static_cast<uint32_t>(((Next() >> 32) * bound) >> 32);
}

float Rng::Unit() {
    // 24 bits fit in a float exactly, so the largest result is just under 1.
    return static_cast<float>(Next() >> 40) / 16777216.0f;
}

float Rng::Between(float low, float high) {
    return low + Unit() * (high - low);
}

} // namespace snake
