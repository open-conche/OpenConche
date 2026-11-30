#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace choco::gfx::text {

// Decodes one code point at s[pos] (pos < s.size()), advancing pos. No validation of continuation bytes beyond staying
// in range; a stray continuation byte stands for itself.
std::uint32_t decodeUtf8(std::string_view s, std::size_t& pos);

// Appends cp as UTF-8. Basic Multilingual Plane only (cp <= 0xFFFF).
void appendUtf8(std::string& out, std::uint32_t cp);

namespace latin1 {

// A Latin-1 letter: U+00C0 to U+00FF except the multiplication and division signs. ASCII letters are not counted.
bool isLetter(std::uint32_t cp);

// The Latin-1 letter that an ASCII base letter and a combining mark (U+0300 to U+0303, U+0308, U+030A, U+0327) make,
// or 0 when there is none.
std::uint32_t compose(std::uint32_t base, std::uint32_t mark);

// NFC as far as Latin-1 goes: each ASCII letter followed by a mark compose() accepts becomes the one letter. All other
// bytes, including a mark with nothing to join and invalid UTF-8, are kept as they are.
std::string composeNfc(std::string_view utf8);

// Case mapping of ASCII and of the Latin-1 letter pairs. The result has the same byte length; sharp s, y with
// diaeresis and everything else are unchanged.
std::string upper(std::string_view utf8);
std::string lower(std::string_view utf8);

// The ASCII spelling of a Latin-1 letter (one or two characters), or empty for any other code point, ASCII included.
std::string_view asciiFold(std::uint32_t cp);

// The number of code points: every byte that is not a UTF-8 continuation byte.
std::size_t codePoints(std::string_view utf8);

}  // namespace latin1
}  // namespace choco::gfx::text
