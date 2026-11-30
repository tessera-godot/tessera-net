// SPDX-License-Identifier: Apache-2.0
// The random numbers of the game. The generator is made of integers, so the numbers written here are the same on
// every platform.
#include "rules/rng.hpp"
#include "test_support.hpp"

#include <cmath>
#include <cstdint>

using snake::Rng;

TESSERA_TEST(rng_first_numbers_are_the_known_ones) {
    Rng one(1);
    TESSERA_CHECK(one.Next() == 0x910a2dec89025cc1ull);
    TESSERA_CHECK(one.Next() == 0xbeeb8da1658eec67ull);
    TESSERA_CHECK(one.Next() == 0xf893a2eefb32555eull);
    Rng zero(0);
    TESSERA_CHECK(zero.Next() == 0xe220a8397b1dcdafull);
    TESSERA_CHECK(zero.Next() == 0x6e789e6aa1b965f4ull);
}

TESSERA_TEST(rng_same_seed_same_numbers) {
    Rng a(12345);
    Rng b(12345);
    for (int i = 0; i < 100; ++i) {
        TESSERA_CHECK(a.Next() == b.Next());
    }
    TESSERA_CHECK(a.State() == b.State());
}

TESSERA_TEST(rng_different_seeds_differ) {
    Rng a(1);
    Rng b(2);
    int same = 0;
    for (int i = 0; i < 100; ++i) {
        same += a.Next() == b.Next() ? 1 : 0;
    }
    TESSERA_CHECK(same == 0);
}

TESSERA_TEST(rng_below_stays_below_the_bound) {
    for (const uint32_t bound : {1u, 2u, 7u, 1000u, UINT32_MAX}) {
        Rng rng(bound);
        bool all_below = true;
        for (int i = 0; i < 10000; ++i) {
            all_below = all_below && rng.Below(bound) < bound;
        }
        TESSERA_CHECK(all_below);
    }
    // The number comes from the high half of the 64 bits, scaled to the bound, so it is known too.
    Rng known(1);
    TESSERA_CHECK(known.Below(1000) == 566);
    TESSERA_CHECK(known.Below(1000) == 745);
}

TESSERA_TEST(rng_below_zero_is_zero) {
    Rng rng(9);
    TESSERA_CHECK(rng.Below(0) == 0);
}

TESSERA_TEST(rng_unit_is_in_zero_to_one_and_never_one) {
    Rng rng(3);
    bool inside = true;
    float biggest = 0.0f;
    float smallest = 1.0f;
    for (int i = 0; i < 100000; ++i) {
        const float value = rng.Unit();
        inside = inside && value >= 0.0f && value < 1.0f;
        biggest = value > biggest ? value : biggest;
        smallest = value < smallest ? value : smallest;
    }
    TESSERA_CHECK(inside);
    // It really covers the interval, not only a corner of it.
    TESSERA_CHECK(biggest > 0.99f && smallest < 0.01f);
    Rng one(1);
    TESSERA_CHECK(std::fabs(one.Unit() - 0.56656152f) < 1e-6f);
}

TESSERA_TEST(rng_between_stays_in_the_interval) {
    Rng rng(4);
    bool inside = true;
    for (int i = 0; i < 10000; ++i) {
        const float value = rng.Between(-198.0f, 198.0f);
        inside = inside && value >= -198.0f && value <= 198.0f;
    }
    TESSERA_CHECK(inside);
}
