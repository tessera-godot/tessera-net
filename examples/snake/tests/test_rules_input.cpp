// SPDX-License-Identifier: Apache-2.0
// The byte a client sends each tick.
#include "rules/input.hpp"
#include "rules/name.hpp"
#include "test_support.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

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

TESSERA_TEST(an_input_with_a_name_still_steers) {
    const std::array<uint8_t, 5> bytes{0xFF, snake::kInputKindName, 'A', 'n', 'a'};
    const auto turn = snake::TurnFromInput(bytes);
    TESSERA_CHECK(turn.has_value() && *turn == Turn::Left);
    const auto name = snake::NameFromInput(bytes);
    TESSERA_CHECK(name.has_value() && *name == snake::EncodeName("Ana"));
}

TESSERA_TEST(a_name_is_read_after_the_kind_byte) {
    const std::array<uint8_t, 1> only_the_turn{0xFF};
    TESSERA_CHECK(!snake::NameFromInput(only_the_turn).has_value());
    const std::array<uint8_t, 4> unknown_kind{0, 2, 'A', 'n'};
    TESSERA_CHECK(!snake::NameFromInput(unknown_kind).has_value());
    const std::array<uint8_t, 2> no_characters{0, snake::kInputKindName};
    TESSERA_CHECK(!snake::NameFromInput(no_characters).has_value());
    TESSERA_CHECK(!snake::NameFromInput(std::span<const uint8_t>()).has_value());
}

TESSERA_TEST(a_name_that_is_wrong_is_ignored) {
    std::vector<uint8_t> too_long{1, snake::kInputKindName};
    for (int i = 0; i < 11; ++i) {
        too_long.push_back('a');
    }
    TESSERA_CHECK(!snake::NameFromInput(too_long).has_value());
    TESSERA_CHECK(snake::TurnFromInput(too_long) == Turn::Right);
    const std::array<uint8_t, 4> foreign{0xFF, snake::kInputKindName, 'a', ' '};
    TESSERA_CHECK(!snake::NameFromInput(foreign).has_value());
    const std::array<uint8_t, 4> high{0, snake::kInputKindName, 0x80, 0xFF};
    TESSERA_CHECK(!snake::NameFromInput(high).has_value());
    const auto turn = snake::TurnFromInput(foreign);
    TESSERA_CHECK(turn.has_value() && *turn == Turn::Left);
}
