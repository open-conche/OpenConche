#include <doctest/doctest.h>

#include <ostream>
#include <set>
#include <string>

#include "gfx/text/Latin1.h"

using namespace choco::gfx::text;

namespace {

std::string enc(std::uint32_t cp) {
  std::string s;
  appendUtf8(s, cp);
  return s;
}

constexpr std::uint32_t kMarks[] = {0x300, 0x301, 0x302, 0x303, 0x308, 0x30A, 0x327};

}  // namespace

TEST_CASE("latin1: isLetter is U+00C0 to U+00FF without the two signs") {
  int n = 0;
  for (std::uint32_t cp = 0; cp < 0x400; ++cp) n += latin1::isLetter(cp);
  CHECK(n == 62);
  CHECK(latin1::isLetter(0xC0));
  CHECK(latin1::isLetter(0xFF));
  CHECK_FALSE(latin1::isLetter(0xBF));
  CHECK_FALSE(latin1::isLetter(0xD7));
  CHECK_FALSE(latin1::isLetter(0xF7));
  CHECK_FALSE(latin1::isLetter(0x100));
  CHECK_FALSE(latin1::isLetter('a'));
}

TEST_CASE("latin1: every decomposable Latin-1 letter composes from base and mark, and round-trips upper and lower") {
  std::set<std::uint32_t> composed;
  for (std::uint32_t base = 0; base < 0x80; ++base) {
    for (std::uint32_t mark : kMarks) {
      const std::uint32_t cp = latin1::compose(base, mark);
      if (cp == 0) continue;
      CAPTURE(base);
      CAPTURE(mark);
      CHECK(latin1::isLetter(cp));
      CHECK(composed.insert(cp).second);
      CHECK(latin1::composeNfc(enc(base) + enc(mark)) == enc(cp));
      CHECK(latin1::asciiFold(cp) == enc(base));
    }
  }
  std::set<std::uint32_t> expected;
  for (std::uint32_t cp = 0xC0; cp <= 0xFF; ++cp)
    if (latin1::isLetter(cp)) expected.insert(cp);
  for (std::uint32_t cp : {0xC6, 0xD0, 0xD8, 0xDE, 0xDF, 0xE6, 0xF0, 0xF8, 0xFE}) expected.erase(cp);
  CHECK(composed == expected);

  CHECK(latin1::compose('e', 0x308) == 0xEB);
  CHECK(latin1::compose('C', 0x327) == 0xC7);
  CHECK(latin1::compose('y', 0x308) == 0xFF);
  CHECK(latin1::compose('Y', 0x308) == 0);
  CHECK(latin1::compose('q', 0x301) == 0);
  CHECK(latin1::compose('e', 0x304) == 0);
  CHECK(latin1::compose(0xE9, 0x308) == 0);
}

TEST_CASE("latin1: upper and lower pair up every Latin-1 letter and keep the byte length") {
  for (std::uint32_t cp = 0xC0; cp <= 0xFF; ++cp) {
    CAPTURE(cp);
    std::uint32_t up = cp, down = cp;
    if (cp >= 0xE0 && cp != 0xF7 && cp != 0xFF) up = cp - 0x20;
    if (cp <= 0xDE && cp != 0xD7) down = cp + 0x20;
    CHECK(latin1::upper(enc(cp)) == enc(up));
    CHECK(latin1::lower(enc(cp)) == enc(down));
    CHECK(latin1::lower(latin1::upper(enc(cp))) == enc(down));
    CHECK(latin1::upper(latin1::lower(enc(cp))) == enc(up));
  }
  const std::string name = "zo\xC3\xAB \xC3\x9F \xC3\xBF";
  CHECK(latin1::upper(name) == "ZO\xC3\x8B \xC3\x9F \xC3\xBF");
  CHECK(latin1::upper(name).size() == name.size());
  CHECK(latin1::lower(latin1::upper(name)) == name);
}

TEST_CASE("latin1: ASCII strings and other bytes pass through") {
  std::string ascii;
  for (int c = 0; c < 0x80; ++c) ascii += static_cast<char>(c);
  CHECK(latin1::composeNfc(ascii) == ascii);
  CHECK(latin1::codePoints(ascii) == ascii.size());
  std::string up = ascii, down = ascii;
  for (char c = 'a'; c <= 'z'; ++c) {
    up[static_cast<std::size_t>(c)] = static_cast<char>(c - 'a' + 'A');
    down[static_cast<std::size_t>(c - 'a' + 'A')] = c;
  }
  CHECK(latin1::upper(ascii) == up);
  CHECK(latin1::lower(ascii) == down);

  for (const std::string s : {"\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82",
                              "\xE5\xB7\xA7\xE5\x85\x8B\xE5\x8A\x9B",
                              "\xE3\x83\x81\xE3\x83\xA7\xE3\x82\xB3",
                              "\xD0\xB5\xCC\x88 \xE5\xB7\xA7\xCC\x81"}) {
    CHECK(latin1::upper(s) == s);
    CHECK(latin1::lower(s) == s);
    CHECK(latin1::composeNfc(s) == s);
  }

  for (const std::string s : {"\xC5\x81 \xE2\x82\xAC \xF0\x9F\x8D\xAB", "\xE9 \xC3", "\xC3\xC3", "\xE0\xA0", "\x80\xA0\xFF"}) {
    CHECK(latin1::upper(s) == s);
    CHECK(latin1::lower(s) == s);
    CHECK(latin1::composeNfc(s) == s);
  }
}

TEST_CASE("latin1: composeNfc") {
  CHECK(latin1::composeNfc("Zoe\xCC\x88") == "Zo\xC3\xAB");
  CHECK(latin1::composeNfc("Zo\xC3\xAB") == "Zo\xC3\xAB");
  CHECK(latin1::composeNfc("Franc\xCC\xA7ois Mu\xCC\x88ller") == "Fran\xC3\xA7ois M\xC3\xBCller");
  CHECK(latin1::composeNfc("") == "");
  CHECK(latin1::composeNfc("\xCC\x88") == "\xCC\x88");
  CHECK(latin1::composeNfc("\xCC\x88""e") == "\xCC\x88""e");
  CHECK(latin1::composeNfc("q\xCC\x81") == "q\xCC\x81");
  CHECK(latin1::composeNfc("e\xCC") == "e\xCC");
  CHECK(latin1::composeNfc("e\xCC\x88\xCC\x88") == "\xC3\xAB\xCC\x88");
}

TEST_CASE("latin1: asciiFold") {
  CHECK(latin1::asciiFold(0xE9) == "e");
  CHECK(latin1::asciiFold(0xC6) == "AE");
  CHECK(latin1::asciiFold(0xE6) == "ae");
  CHECK(latin1::asciiFold(0xDF) == "ss");
  CHECK(latin1::asciiFold(0xDE) == "Th");
  CHECK(latin1::asciiFold(0xFE) == "th");
  CHECK(latin1::asciiFold(0xD0) == "D");
  CHECK(latin1::asciiFold(0xF8) == "o");
  CHECK(latin1::asciiFold('e').empty());
  CHECK(latin1::asciiFold(0xD7).empty());
  CHECK(latin1::asciiFold(0x142).empty());
  for (std::uint32_t cp = 0xC0; cp <= 0xFF; ++cp) {
    const std::string_view f = latin1::asciiFold(cp);
    CAPTURE(cp);
    CHECK(f.empty() != latin1::isLetter(cp));
    CHECK(f.size() <= 2);
    for (char c : f) CHECK(((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')));
  }
}

TEST_CASE("latin1: codePoints") {
  CHECK(latin1::codePoints("") == 0);
  CHECK(latin1::codePoints("Zo\xC3\xAB") == 3);
  CHECK(latin1::codePoints("Zoe\xCC\x88") == 4);
  CHECK(latin1::codePoints("\xE2\x82\xAC\xF0\x9F\x8D\xAB") == 2);
}

TEST_CASE("latin1: decodeUtf8 and appendUtf8 round-trip the BMP sizes") {
  for (std::uint32_t cp : {0x41u, 0x7Fu, 0x80u, 0xEBu, 0x7FFu, 0x800u, 0x20ACu, 0xFFFFu}) {
    const std::string s = enc(cp);
    std::size_t pos = 0;
    CHECK(decodeUtf8(s, pos) == cp);
    CHECK(pos == s.size());
  }
}
