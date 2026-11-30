#include "gfx/text/Latin1.h"

namespace choco::gfx::text {

std::uint32_t decodeUtf8(std::string_view s, std::size_t& pos) {
  const auto b0 = static_cast<unsigned char>(s[pos]);
  int extra = 0;
  std::uint32_t cp = b0;
  if (b0 >= 0xf0) extra = 3, cp = b0 & 0x07;
  else if (b0 >= 0xe0) extra = 2, cp = b0 & 0x0f;
  else if (b0 >= 0xc0) extra = 1, cp = b0 & 0x1f;
  else if (b0 >= 0x80) {
    ++pos;
    return b0;
  }
  ++pos;
  for (int i = 0; i < extra && pos < s.size(); ++i, ++pos) cp = (cp << 6) | (static_cast<unsigned char>(s[pos]) & 0x3f);
  return cp;
}

void appendUtf8(std::string& out, std::uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

namespace latin1 {

namespace {

constexpr char16_t kCapitalAGrave = u'\u00C0', kSmallAGrave = u'\u00E0', kSmallYDiaeresis = u'\u00FF';
constexpr char16_t kCapitalThorn = u'\u00DE', kMultiplicationSign = u'\u00D7', kDivisionSign = u'\u00F7';
constexpr char16_t kGrave = u'\u0300', kAcute = u'\u0301', kCircumflex = u'\u0302', kTilde = u'\u0303';
constexpr char16_t kDiaeresis = u'\u0308', kRingAbove = u'\u030A', kCedilla = u'\u0327';

constexpr std::uint32_t kFirstLetter = kCapitalAGrave, kLastLetter = kSmallYDiaeresis;
constexpr std::uint32_t kCaseOffset = 'a' - 'A';

constexpr unsigned char twoByteLead(char16_t cp) { return static_cast<unsigned char>(0xC0 | (cp >> 6)); }
constexpr unsigned char twoByteTrail(char16_t cp) { return static_cast<unsigned char>(0x80 | (cp & 0x3F)); }

constexpr unsigned char kLatin1LetterLead = twoByteLead(kCapitalAGrave);
constexpr unsigned char kCombiningMarkLead = twoByteLead(kGrave);
constexpr unsigned kCasedPairCount = kCapitalThorn - kCapitalAGrave + 1;
constexpr unsigned kCaselessSignIndex = kMultiplicationSign - kCapitalAGrave;

bool isContinuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

constexpr std::string_view kFolds[] = {
    "A", "A", "A", "A", "A", "A", "AE", "C", "E", "E", "E", "E", "I", "I", "I", "I",
    "D", "N", "O", "O", "O", "O", "O",  "",  "O", "U", "U", "U", "U", "Y", "Th", "ss",
    "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
    "d", "n", "o", "o", "o", "o", "o",  "",  "o", "u", "u", "u", "u", "y", "th", "y",
};
static_assert(sizeof kFolds / sizeof kFolds[0] == kLastLetter - kFirstLetter + 1);

struct Composition {
  char16_t mark;
  char base;
  char16_t result;
};
constexpr Composition kCompositions[] = {
    {kGrave, 'A', u'\u00C0'}, {kGrave, 'E', u'\u00C8'}, {kGrave, 'I', u'\u00CC'}, {kGrave, 'O', u'\u00D2'}, {kGrave, 'U', u'\u00D9'},
    {kAcute, 'A', u'\u00C1'}, {kAcute, 'E', u'\u00C9'}, {kAcute, 'I', u'\u00CD'}, {kAcute, 'O', u'\u00D3'}, {kAcute, 'U', u'\u00DA'}, {kAcute, 'Y', u'\u00DD'},
    {kCircumflex, 'A', u'\u00C2'}, {kCircumflex, 'E', u'\u00CA'}, {kCircumflex, 'I', u'\u00CE'}, {kCircumflex, 'O', u'\u00D4'}, {kCircumflex, 'U', u'\u00DB'},
    {kTilde, 'A', u'\u00C3'}, {kTilde, 'N', u'\u00D1'}, {kTilde, 'O', u'\u00D5'},
    {kDiaeresis, 'A', u'\u00C4'}, {kDiaeresis, 'E', u'\u00CB'}, {kDiaeresis, 'I', u'\u00CF'}, {kDiaeresis, 'O', u'\u00D6'}, {kDiaeresis, 'U', u'\u00DC'},
    {kRingAbove, 'A', u'\u00C5'},
    {kCedilla, 'C', u'\u00C7'},
};

std::string mapCase(std::string_view s, bool toUpper) {
  std::string out(s);
  const char asciiFrom = toUpper ? 'a' : 'A';
  const unsigned latinFrom = twoByteTrail(toUpper ? kSmallAGrave : kCapitalAGrave);
  for (std::size_t i = 0; i < out.size(); ++i) {
    const auto c = static_cast<unsigned char>(out[i]);
    if (c >= asciiFrom && c <= asciiFrom + ('z' - 'a')) {
      out[i] = static_cast<char>(toUpper ? c - kCaseOffset : c + kCaseOffset);
    } else if (c == kLatin1LetterLead && i + 1 < out.size()) {
      const unsigned d = static_cast<unsigned char>(out[i + 1]);
      if (d >= latinFrom && d < latinFrom + kCasedPairCount && d != latinFrom + kCaselessSignIndex) {
        out[++i] = static_cast<char>(toUpper ? d - kCaseOffset : d + kCaseOffset);
      }
    }
  }
  return out;
}

}  // namespace

bool isLetter(std::uint32_t cp) { return cp >= kFirstLetter && cp <= kLastLetter && cp != kMultiplicationSign && cp != kDivisionSign; }

std::uint32_t compose(std::uint32_t base, std::uint32_t mark) {
  if (base == 'y' && mark == kDiaeresis) return kSmallYDiaeresis;
  const bool small = base >= 'a' && base <= 'z';
  const std::uint32_t capital = small ? base - kCaseOffset : base;
  for (const Composition& c : kCompositions)
    if (c.mark == mark && static_cast<std::uint32_t>(c.base) == capital) return c.result + (small ? kCaseOffset : 0);
  return 0;
}

std::string composeNfc(std::string_view utf8) {
  std::string out;
  out.reserve(utf8.size());
  for (std::size_t i = 0; i < utf8.size();) {
    if (i + 2 < utf8.size() && static_cast<unsigned char>(utf8[i + 1]) == kCombiningMarkLead && isContinuation(utf8[i + 2])) {
      std::size_t after = i + 1;
      const std::uint32_t mark = decodeUtf8(utf8, after);
      if (const std::uint32_t cp = compose(static_cast<unsigned char>(utf8[i]), mark)) {
        appendUtf8(out, cp);
        i = after;
        continue;
      }
    }
    out += utf8[i++];
  }
  return out;
}

std::string upper(std::string_view utf8) { return mapCase(utf8, true); }

std::string lower(std::string_view utf8) { return mapCase(utf8, false); }

std::string_view asciiFold(std::uint32_t cp) { return isLetter(cp) ? kFolds[cp - kFirstLetter] : std::string_view(); }

std::size_t codePoints(std::string_view utf8) {
  std::size_t n = 0;
  for (char c : utf8) n += !isContinuation(c);
  return n;
}

}  // namespace latin1
}  // namespace choco::gfx::text
