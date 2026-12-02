// SPDX-License-Identifier: Apache-2.0
// What a client sends each tick: one byte that says where to turn. The bytes come from the network, so every
// value means something and none is an error.
#pragma once

#include "rules/name.hpp"
#include "rules/rules.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace snake {

inline constexpr uint8_t kInputLeft = 0xFF;
inline constexpr uint8_t kInputStraight = 0;
inline constexpr uint8_t kInputRight = 1;

/// The turn a client asked for, read from the first byte as a number with a sign: below zero is left, zero is
/// straight, above zero is right. Nothing is returned for an empty input; bytes after the first are ignored.
inline std::optional<Turn> TurnFromInput(std::span<const uint8_t> bytes) {
    if (bytes.empty()) {
        return std::nullopt;
    }
    const int8_t value = static_cast<int8_t>(bytes[0]);
    if (value < 0) {
        return Turn::Left;
    }
    return value > 0 ? Turn::Right : Turn::Straight;
}

/// The second byte of an input says what the rest of it is. The first byte is always the turn, so an input of
/// one byte is still a whole input.
inline constexpr uint8_t kInputKindName = 1;

/// The name an input carries: the turn, then `kInputKindName`, then one to ten characters. Nothing is
/// returned for an input without a name, and for a name that is wrong (the bytes come from the network: the
/// caller ignores it, and nothing else about the input changes).
inline std::optional<uint64_t> NameFromInput(std::span<const uint8_t> bytes) {
    if (bytes.size() < 3 || bytes[1] != kInputKindName) {
        return std::nullopt;
    }
    std::string text;
    for (const uint8_t byte : bytes.subspan(2)) {
        text.push_back(static_cast<char>(byte));
    }
    return EncodeName(text);
}

/// The byte a client sends for a turn.
inline uint8_t InputFromTurn(Turn turn) {
    switch (turn) {
    case Turn::Left:
        return kInputLeft;
    case Turn::Right:
        return kInputRight;
    case Turn::Straight:
        break;
    }
    return kInputStraight;
}

} // namespace snake
