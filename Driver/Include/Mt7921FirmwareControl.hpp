#pragma once

#include "Mt7921FirmwareStagingService.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <system_error>

namespace alfa {

inline constexpr std::uint64_t kFirmwareBeginSelector = 1;
inline constexpr std::uint64_t kFirmwareAppendSelector = 2;
inline constexpr std::uint64_t kFirmwareCommitSelector = 3;
inline constexpr std::uint64_t kFirmwareStatusSelector = 4;
inline constexpr std::uint64_t kFirmwareAdoptSelector = 5;
inline constexpr std::uint32_t kFirmwareControlVersion = 1;
inline constexpr std::size_t kFirmwareBeginWireSize = 16;
inline constexpr std::size_t kFirmwareAppendHeaderWireSize = 16;
inline constexpr std::size_t kFirmwareStatusWireSize = 48;
inline constexpr std::size_t kMaximumFirmwareAppendWireSize =
    kFirmwareAppendHeaderWireSize +
    Mt7921FirmwareStagingService::kMaximumChunkSize;

struct FirmwareBeginRequest {
  FirmwareKind kind;
  std::size_t totalBytes;
};

struct FirmwareAppendRequest {
  FirmwareKind kind;
  std::size_t offset;
  std::span<const std::byte> bytes;
};

class Mt7921FirmwareControlWire {
public:
  static std::optional<FirmwareBeginRequest>
  decodeBegin(std::span<const std::byte> input) noexcept;
  static std::optional<FirmwareAppendRequest>
  decodeAppend(std::span<const std::byte> input) noexcept;
  static std::array<std::byte, kFirmwareStatusWireSize>
  encodeStatus(const FirmwareStagingStatus &status) noexcept;
};

class Mt7921FirmwareControl final {
public:
  explicit Mt7921FirmwareControl(
      Mt7921FirmwareStagingService &stagingService) noexcept;

  std::error_code handle(std::uint64_t selector,
                         std::span<const std::byte> input,
                         std::span<std::byte> output);

private:
  Mt7921FirmwareStagingService &stagingService_;
};

} // namespace alfa
