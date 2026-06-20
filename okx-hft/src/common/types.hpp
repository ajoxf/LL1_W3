// Core scalar types shared across the system.
//
// Everything price/size related is an integer. ScaledPrice counts ticks,
// ScaledQty counts lots (spot) or contracts (derivatives). InstrumentId is a
// compact O(1) handle assigned by the instrument reference table; it replaces
// the textual instId on the hot path.

#ifndef OKX_HFT_COMMON_TYPES_HPP_
#define OKX_HFT_COMMON_TYPES_HPP_

#include <cstdint>

namespace okx::common {

// Cache line size on x86-64. Used to isolate concurrently-written fields so two
// threads never contend on the same line (false sharing).
inline constexpr std::size_t kCacheLineSize = 64;

// Price expressed as an integer number of ticks (price / tickSz).
using ScaledPrice = std::int64_t;

// Size expressed as an integer number of lots/contracts (size / lotSz).
using ScaledQty = std::int64_t;

// Compact instrument handle (index into the reference table).
using InstrumentId = std::uint32_t;
inline constexpr InstrumentId kInvalidInstrument = 0xFFFFFFFFu;

enum class Side : std::uint8_t { kBuy = 0, kSell = 1 };

inline constexpr Side Opposite(Side s) {
  return s == Side::kBuy ? Side::kSell : Side::kBuy;
}

}  // namespace okx::common

#endif  // OKX_HFT_COMMON_TYPES_HPP_
