// SPDX-License-Identifier: Apache-2.0
// The byte a client sends each tick.
#include "rules/input.hpp"
#include "test_support.hpp"

#include <array>
#include <cstdint>
#include <span>

using snake::Turn;

namespace {

snake::Turn ReadOne(uint8_t byte, bool* has_value) {
    const std::array<uint8_t, 1> bytes{byte};
    const auto turn = snake::TurnFromInput(bytes);
    *has_value = turn.has_value();
    return turn.value_or(Turn::Straight);
}

} // namespace

TESSERA_TEST(input_bytes_become_turns) {
    bool has = false;
    TESSERA_CHECK(ReadOne(0xFF, &has) == Turn::Left && has);
    TESSERA_CHECK(ReadOne(0x80, &has) == Turn::Left && has);
    TESSERA_CHECK(ReadOne(0x00, &has) == Turn::Straight && has);
    TESSERA_CHECK(ReadOne(0x01, &has) == Turn::Right && has);
    TESSERA_CHECK(ReadOne(0x7F, &has) == Turn::Right && has);
}

TESSERA_TEST(input_empty_is_ignored) {
    TESSERA_CHECK(!snake::TurnFromInput(std::span<const uint8_t>()).has_value());
}

TESSERA_TEST(input_reads_only_the_first_byte) {
    const std::array<uint8_t, 4> bytes{0x01, 0xFF, 0xFF, 0xFF};
    const auto turn = snake::TurnFromInput(bytes);
    TESSERA_CHECK(turn.has_value() && *turn == Turn::Right);
}

TESSERA_TEST(input_round_trips_the_turns) {
    for (const Turn turn : {Turn::Left, Turn::Straight, Turn::Right}) {
        const std::array<uint8_t, 1> bytes{snake::InputFromTurn(turn)};
        const auto back = snake::TurnFromInput(bytes);
        TESSERA_CHECK(back.has_value() && *back == turn);
    }
    TESSERA_CHECK(snake::InputFromTurn(Turn::Left) == snake::kInputLeft);
    TESSERA_CHECK(snake::InputFromTurn(Turn::Straight) == snake::kInputStraight);
    TESSERA_CHECK(snake::InputFromTurn(Turn::Right) == snake::kInputRight);
}
