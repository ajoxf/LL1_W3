// Scaled-decimal fixed-point arithmetic for OKX numerics.
//
// OKX transmits prices and sizes as decimal strings (e.g. "12345.6", "0.001").
// Floating point cannot represent these exactly and rounds unpredictably, so
// every price/size is converted to a scaled integer here and ALL pricing/PnL
// math downstream operates on integers.
//
// Two representations are used:
//   * "scaled" : value * 10^decimals, where `decimals` is the number of
//                fractional digits (derived from tickSz/lotSz).
//   * "ticks"  : value / tickSz, the integer count of price ticks. This is the
//                representation the strategy reasons in (one tick inside, skew
//                in integer ticks, etc.).
//
// This header is exception-free and allocation-free so it is safe on the hot
// path and in -fno-exceptions production translation units.

#ifndef OKX_HFT_COMMON_FIXED_POINT_HPP_
#define OKX_HFT_COMMON_FIXED_POINT_HPP_

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace okx::common {

// Result of a parse: `ok` is false when the input was malformed or would
// overflow int64. Callers must check `ok` before using `value`.
struct ParseResult {
  std::int64_t value = 0;
  bool ok = false;
};

namespace detail {

// Largest power-of-ten exponent that fits comfortably in int64 intermediates.
inline constexpr int kMaxDecimals = 18;

inline constexpr std::array<std::int64_t, kMaxDecimals + 1> kPow10 = [] {
  std::array<std::int64_t, kMaxDecimals + 1> p{};
  std::int64_t v = 1;
  for (int i = 0; i <= kMaxDecimals; ++i) {
    p[i] = v;
    if (i < kMaxDecimals) v *= 10;  // avoid overflowing on the unused step
  }
  return p;
}();

inline constexpr std::int64_t Pow10(int n) {
  return (n >= 0 && n <= kMaxDecimals) ? kPow10[static_cast<std::size_t>(n)] : 0;
}

}  // namespace detail

// Number of fractional digits in a decimal string such as a tickSz / lotSz.
// "0.1" -> 1, "0.0001" -> 4, "1" -> 0, "0.5" -> 1. Returns -1 if malformed.
inline int DecimalPlaces(std::string_view s) {
  if (s.empty()) return -1;
  std::size_t dot = s.find('.');
  // Validate: optional leading sign, digits only, at most one dot.
  bool seen_digit = false;
  for (std::size_t i = 0; i < s.size(); ++i) {
    if (i == dot) continue;
    char c = s[i];
    if (i == 0 && (c == '+' || c == '-')) continue;
    if (c < '0' || c > '9') return -1;
    seen_digit = true;
  }
  if (!seen_digit) return -1;
  if (dot == std::string_view::npos) return 0;
  std::size_t frac = s.size() - dot - 1;
  if (frac > detail::kMaxDecimals) return -1;
  return static_cast<int>(frac);
}

// Parse a decimal string into an integer scaled by 10^decimals.
// Excess fractional digits beyond `decimals` are rejected (we never silently
// lose precision). Example: ParseScaled("123.45", 2) -> 12345.
inline ParseResult ParseScaled(std::string_view s, int decimals) {
  ParseResult r;
  if (s.empty() || decimals < 0 || decimals > detail::kMaxDecimals) return r;

  std::size_t i = 0;
  bool neg = false;
  if (s[i] == '+' || s[i] == '-') {
    neg = (s[i] == '-');
    ++i;
    if (i >= s.size()) return r;
  }

  std::int64_t mantissa = 0;
  int frac_digits = 0;
  bool seen_dot = false;
  bool seen_digit = false;

  for (; i < s.size(); ++i) {
    char c = s[i];
    if (c == '.') {
      if (seen_dot) return r;  // two dots
      seen_dot = true;
      continue;
    }
    if (c < '0' || c > '9') return r;
    seen_digit = true;
    if (seen_dot) {
      if (frac_digits == decimals) return r;  // too many fractional digits
      ++frac_digits;
    }
    // Overflow-checked: mantissa = mantissa * 10 + digit.
    if (mantissa > (INT64_MAX - 9) / 10) return r;
    mantissa = mantissa * 10 + (c - '0');
  }
  if (!seen_digit) return r;

  // Scale up the missing trailing fractional digits.
  int pad = decimals - frac_digits;
  std::int64_t scale = detail::Pow10(pad);
  if (scale == 0) return r;
  if (mantissa > INT64_MAX / scale) return r;
  mantissa *= scale;

  r.value = neg ? -mantissa : mantissa;
  r.ok = true;
  return r;
}

// Format a scaled integer back into its canonical decimal string.
// FormatScaled(12345, 2) -> "123.45", FormatScaled(100, 2) -> "1.00".
inline std::string FormatScaled(std::int64_t scaled, int decimals) {
  if (decimals < 0 || decimals > detail::kMaxDecimals) return {};
  bool neg = scaled < 0;
  // Use unsigned magnitude to handle INT64_MIN safely.
  std::uint64_t mag = neg ? (~static_cast<std::uint64_t>(scaled) + 1)
                          : static_cast<std::uint64_t>(scaled);

  std::string digits = std::to_string(mag);
  if (decimals == 0) return neg ? "-" + digits : digits;

  if (static_cast<int>(digits.size()) <= decimals) {
    digits.insert(0, static_cast<std::size_t>(decimals) - digits.size() + 1,
                  '0');
  }
  std::size_t dot = digits.size() - static_cast<std::size_t>(decimals);
  std::string out;
  out.reserve(digits.size() + 2);
  if (neg) out.push_back('-');
  out.append(digits, 0, dot);
  out.push_back('.');
  out.append(digits, dot, std::string::npos);
  return out;
}

// Convert a price string into an integer count of ticks given the instrument's
// tickSz string. Handles non-power-of-ten ticks (e.g. tickSz "0.5"). The price
// must be an exact multiple of tickSz, otherwise ok=false.
//   PriceToTicks("100.5", "0.5") -> 201
//   PriceToTicks("12345.6", "0.1") -> 123456
inline ParseResult PriceToTicks(std::string_view price,
                                std::string_view tick_sz) {
  ParseResult r;
  int pd = DecimalPlaces(price);
  int td = DecimalPlaces(tick_sz);
  if (pd < 0 || td < 0) return r;
  int decimals = pd > td ? pd : td;

  ParseResult p = ParseScaled(price, decimals);
  ParseResult t = ParseScaled(tick_sz, decimals);
  if (!p.ok || !t.ok || t.value == 0) return r;
  if (p.value % t.value != 0) return r;  // not on the tick grid

  r.value = p.value / t.value;
  r.ok = true;
  return r;
}

// Inverse of PriceToTicks: render `ticks` * tickSz as a decimal string.
inline std::string TicksToPrice(std::int64_t ticks, std::string_view tick_sz) {
  int td = DecimalPlaces(tick_sz);
  if (td < 0) return {};
  ParseResult t = ParseScaled(tick_sz, td);
  if (!t.ok) return {};
  // ticks * tickScaled, overflow-checked via 128-bit intermediate.
  // __extension__ silences -Wpedantic for the (GCC/Clang) __int128 type.
  __extension__ using int128 = __int128;
  int128 prod = static_cast<int128>(ticks) * static_cast<int128>(t.value);
  if (prod > static_cast<int128>(INT64_MAX) ||
      prod < static_cast<int128>(INT64_MIN)) {
    return {};
  }
  return FormatScaled(static_cast<std::int64_t>(prod), td);
}

}  // namespace okx::common

#endif  // OKX_HFT_COMMON_FIXED_POINT_HPP_
