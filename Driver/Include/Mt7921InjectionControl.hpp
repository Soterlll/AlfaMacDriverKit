#pragma once

#include "Mt7921InjectionService.hpp"
#include "Mt7921TxStatusSource.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <system_error>

namespace alfa {

inline constexpr std::uint64_t kInjectionSubmitSelector = 24;
inline constexpr std::uint64_t kInjectionStatisticsSelector = 25;
inline constexpr std::uint64_t kInjectionTxStatusSelector = 27;
inline constexpr std::uint32_t kInjectionControlVersion = 1;
inline constexpr std::size_t kInjectionRequestHeaderWireSize = 24;
inline constexpr std::size_t kMaximumInjectionRequestWireSize =
    kInjectionRequestHeaderWireSize + Mt7921TxwiEncoder::kMaximumFrameSize;
inline constexpr std::size_t kInjectionReceiptWireSize = 24;
inline constexpr std::size_t kInjectionStatisticsWireSize = 40;
inline constexpr std::size_t kInjectionTxStatusRequestWireSize = 8;
inline constexpr std::size_t kInjectionTxStatusWireSize = 40;

struct Mt7921InjectionRequest {
  Mt7921InjectionOptions options;
  std::span<const std::byte> frame;
};

class Mt7921InjectionControlWire {
public:
  static std::optional<Mt7921InjectionRequest>
  decodeRequest(std::span<const std::byte> input) noexcept;
  static std::array<std::byte, kInjectionReceiptWireSize>
  encodeReceipt(const Mt7921InjectionReceipt &receipt) noexcept;
  static std::array<std::byte, kInjectionStatisticsWireSize>
  encodeStatistics(const Mt7921InjectionStatistics &statistics) noexcept;
  static std::optional<std::uint8_t>
  decodeTxStatusRequest(std::span<const std::byte> input) noexcept;
  static std::array<std::byte, kInjectionTxStatusWireSize>
  encodeTxStatus(const Mt7921TxStatusSnapshot *snapshot) noexcept;
};

class Mt7921InjectionControl final {
public:
  explicit Mt7921InjectionControl(Mt7921InjectionService &service,
                                  Mt7921TxStatusSource &statusSource) noexcept;

  std::error_code handle(std::uint64_t selector,
                         std::span<const std::byte> input,
                         std::span<std::byte> output);

private:
  Mt7921InjectionService &service_;
  Mt7921TxStatusSource &statusSource_;
};

} // namespace alfa
