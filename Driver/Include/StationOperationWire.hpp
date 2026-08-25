#pragma once

#include "StationManagementSession.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace alfa {

inline constexpr std::uint32_t kStationOperationWireVersion = 1;
inline constexpr std::size_t kStationStartRequestHeaderWireSize = 48;
inline constexpr std::size_t kMaximumStationStartRequestWireSize =
    kStationStartRequestHeaderWireSize + 32 + 8 + 255 + 255;
inline constexpr std::size_t kStationOperationStatusWireSize = 64;

class StationOperationWire {
public:
  static std::optional<StationManagementSessionTarget>
  decodeStartRequest(std::span<const std::byte> input);

  static std::array<std::byte, kStationOperationStatusWireSize>
  encodeStatus(const StationManagementSessionStatus &status) noexcept;
};

} // namespace alfa
