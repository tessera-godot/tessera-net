// SPDX-License-Identifier: Apache-2.0
// The name of a player, packed into a whole number of 60 bits so that it can travel as one property: up to
// ten characters of six bits each. The schema has no text, so this is how a name gets across.
//
// The characters are the letters, the digits and the underscore: 63 symbols, numbered from 1. The number 0 is
// left free, because it ends a name and because a name of 0 means "no name".
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace snake {

inline constexpr std::size_t kNameMaxChars = 10;
/// The character at position `i` has the code `i + 1`.
inline constexpr std::string_view kNameAlphabet =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_";

namespace detail {
/// The code of a character (1 to 63), or 0 when a name cannot have it.
inline constexpr uint64_t NameCode(char c) {
    const std::size_t at = kNameAlphabet.find(c);
    return at == std::string_view::npos || c == '\0' ? 0 : at + 1;
}
} // namespace detail

inline constexpr bool IsNameChar(char c) {
    return detail::NameCode(c) != 0;
}

/// The number for a name: the first character in the lowest six bits, the next in the six after that, and so
/// on. Nothing is returned for a name that is empty, longer than `kNameMaxChars` or has a character that is
/// not in the alphabet.
inline std::optional<uint64_t> EncodeName(std::string_view text) {
    if (text.empty() || text.size() > kNameMaxChars) {
        return std::nullopt;
    }
    uint64_t code = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const uint64_t symbol = detail::NameCode(text[i]);
        if (symbol == 0) {
            return std::nullopt;
        }
        code |= symbol << (6 * i);
    }
    return code;
}

/// The name for a number, up to the first zero code. The bits above the sixtieth are ignored, and 0 is no
/// name at all.
inline std::string DecodeName(uint64_t code) {
    std::string text;
    for (std::size_t i = 0; i < kNameMaxChars; ++i) {
        const uint64_t symbol = (code >> (6 * i)) & 63u;
        if (symbol == 0) {
            break;
        }
        text.push_back(kNameAlphabet[symbol - 1]);
    }
    return text;
}

} // namespace snake
