#include "common/fixed_point.hpp"

#include <string>

#include "gtest/gtest.h"

namespace okx::common {
namespace {

TEST(FixedPoint, DecimalPlaces) {
  EXPECT_EQ(DecimalPlaces("1"), 0);
  EXPECT_EQ(DecimalPlaces("0.1"), 1);
  EXPECT_EQ(DecimalPlaces("0.0001"), 4);
  EXPECT_EQ(DecimalPlaces("0.00000001"), 8);
  EXPECT_EQ(DecimalPlaces("0.5"), 1);
  EXPECT_EQ(DecimalPlaces("12345.678"), 3);
  EXPECT_EQ(DecimalPlaces(""), -1);
  EXPECT_EQ(DecimalPlaces("1.2.3"), -1);
  EXPECT_EQ(DecimalPlaces("abc"), -1);
}

TEST(FixedPoint, ParseScaledBasic) {
  EXPECT_EQ(ParseScaled("123.45", 2).value, 12345);
  EXPECT_TRUE(ParseScaled("123.45", 2).ok);
  EXPECT_EQ(ParseScaled("100", 2).value, 10000);
  EXPECT_EQ(ParseScaled("0.001", 3).value, 1);
  EXPECT_EQ(ParseScaled("-12.5", 1).value, -125);
  EXPECT_EQ(ParseScaled("0", 4).value, 0);
}

TEST(FixedPoint, ParseScaledRejectsTooManyFractionalDigits) {
  EXPECT_FALSE(ParseScaled("1.234", 2).ok);  // would lose the '4'
  EXPECT_FALSE(ParseScaled("1.2.3", 2).ok);
  EXPECT_FALSE(ParseScaled("", 2).ok);
  EXPECT_FALSE(ParseScaled("abc", 2).ok);
}

TEST(FixedPoint, FormatScaledBasic) {
  EXPECT_EQ(FormatScaled(12345, 2), "123.45");
  EXPECT_EQ(FormatScaled(100, 2), "1.00");
  EXPECT_EQ(FormatScaled(1, 3), "0.001");
  EXPECT_EQ(FormatScaled(-125, 1), "-12.5");
  EXPECT_EQ(FormatScaled(0, 4), "0.0000");
  EXPECT_EQ(FormatScaled(42, 0), "42");
}

// Round-trip parse->format for every tickSz from 1e-1 .. 1e-8 (Milestone spec).
TEST(FixedPoint, ScaledRoundTripAllDecimalScales) {
  const char* samples[] = {"0", "1", "123.45000", "99999.99999999",
                           "0.00000001", "7"};
  for (int decimals = 1; decimals <= 8; ++decimals) {
    for (const char* raw : samples) {
      ParseResult p = ParseScaled(raw, decimals);
      if (!p.ok) continue;  // sample has more precision than this scale
      std::string formatted = FormatScaled(p.value, decimals);
      // Re-parse the formatted string: must reproduce the same scaled integer.
      ParseResult reparsed = ParseScaled(formatted, decimals);
      ASSERT_TRUE(reparsed.ok) << raw << " @ " << decimals;
      EXPECT_EQ(reparsed.value, p.value) << raw << " @ " << decimals;
    }
  }
}

TEST(FixedPoint, PriceToTicksPowerOfTen) {
  EXPECT_EQ(PriceToTicks("12345.6", "0.1").value, 123456);
  EXPECT_TRUE(PriceToTicks("12345.6", "0.1").ok);
  EXPECT_EQ(PriceToTicks("0.00010000", "0.00000001").value, 10000);
}

TEST(FixedPoint, PriceToTicksNonPowerOfTen) {
  // OKX uses ticks like 0.5; price must land exactly on the grid.
  EXPECT_EQ(PriceToTicks("100.5", "0.5").value, 201);
  EXPECT_TRUE(PriceToTicks("100.5", "0.5").ok);
  EXPECT_FALSE(PriceToTicks("100.3", "0.5").ok);  // off-grid
}

TEST(FixedPoint, TicksToPriceRoundTrip) {
  struct Case {
    const char* price;
    const char* tick;
  };
  const Case cases[] = {
      {"12345.6", "0.1"},   {"100.5", "0.5"}, {"0.00010000", "0.00000001"},
      {"50000", "1"},       {"0.250", "0.05"}};
  for (const auto& c : cases) {
    ParseResult t = PriceToTicks(c.price, c.tick);
    ASSERT_TRUE(t.ok) << c.price << " / " << c.tick;
    std::string back = TicksToPrice(t.value, c.tick);
    // Convert both directions to ticks to compare canonically.
    ParseResult round = PriceToTicks(back, c.tick);
    ASSERT_TRUE(round.ok);
    EXPECT_EQ(round.value, t.value) << c.price << " / " << c.tick;
  }
}

}  // namespace
}  // namespace okx::common
