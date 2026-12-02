// SPDX-License-Identifier: Apache-2.0
// The name of a player, packed into 60 bits.
#include "rules/name.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <set>
#include <string>
#include <string_view>

namespace {

struct Known {
    std::string_view text;
    uint64_t code;
};

// The same numbers are checked in the GDScript of the client, so that both ends agree.
// Every character a name may have, written here on its own so that the tests do not lean on the header.
constexpr std::string_view kEveryChar = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_";

constexpr Known kKnown[] = {
    {"A", 1ull},
    {"Renan", 678332370ull},
    {"a_b", 118747ull},
    {"Player1", 3758629960080ull},
    {"0123456789", 1134330681655262645ull},
    {"zzzzzzzzzz", 951617749834222900ull},
    {"__________", 1152921504606846975ull},
};

} // namespace

TESSERA_TEST(name_alphabet_has_sixty_three_distinct_symbols) {
    TESSERA_CHECK(snake::kNameAlphabet.size() == 63);
    const std::set<char> distinct(snake::kNameAlphabet.begin(), snake::kNameAlphabet.end());
    TESSERA_CHECK(distinct.size() == 63);
    for (const char c : snake::kNameAlphabet) {
        TESSERA_CHECK(snake::IsNameChar(c));
        const std::string one(1, c);
        const auto code = snake::EncodeName(one);
        TESSERA_CHECK(code.has_value() && *code >= 1 && *code <= 63);
    }
    for (const char c : {' ', '-', '\0', '!', '.', '\xC3', '\xA9'}) {
        TESSERA_CHECK(!snake::IsNameChar(c));
    }
}

TESSERA_TEST(name_round_trips_every_length_from_one_to_ten) {
    for (std::size_t length = 1; length <= snake::kNameMaxChars; ++length) {
        std::string name;
        for (std::size_t i = 0; i < length; ++i) {
            name.push_back(kEveryChar[(i * 7 + length) % kEveryChar.size()]);
        }
        const auto code = snake::EncodeName(name);
        TESSERA_CHECK(code.has_value() && snake::DecodeName(*code) == name);
    }
}

TESSERA_TEST(name_known_values) {
    for (const Known& known : kKnown) {
        const auto code = snake::EncodeName(known.text);
        TESSERA_CHECK(code.has_value() && *code == known.code);
        TESSERA_CHECK(snake::DecodeName(known.code) == known.text);
    }
}

TESSERA_TEST(name_refuses_empty_too_long_and_foreign_characters) {
    TESSERA_CHECK(!snake::EncodeName("").has_value());
    TESSERA_CHECK(!snake::EncodeName("abcdefghijk").has_value());
    TESSERA_CHECK(!snake::EncodeName("a b").has_value());
    TESSERA_CHECK(!snake::EncodeName("a-b").has_value());
    TESSERA_CHECK(!snake::EncodeName("\xC3\xA9").has_value());
    TESSERA_CHECK(!snake::EncodeName(std::string_view("ab\0cd", 5)).has_value());
}

TESSERA_TEST(name_zero_decodes_to_nothing_and_the_high_bits_are_ignored) {
    TESSERA_CHECK(snake::DecodeName(0).empty());
    const uint64_t code = snake::EncodeName("Ana").value_or(0);
    TESSERA_CHECK(snake::DecodeName(code | (0xFull << 60)) == "Ana");
    // A zero in the middle ends the name there.
    TESSERA_CHECK(snake::DecodeName(code | (5ull << 24)) == "Ana");
    TESSERA_CHECK(snake::DecodeName((5ull << 6) | 0ull) == "");
}

TESSERA_TEST(name_fits_in_sixty_bits) {
    const auto biggest = snake::EncodeName("__________");
    TESSERA_CHECK(biggest.has_value() && *biggest == (1ull << 60) - 1);
    for (const Known& known : kKnown) {
        TESSERA_CHECK(snake::EncodeName(known.text).value_or(~0ull) < (1ull << 60));
    }
}
