#pragma once

#include "Mt7921BluetoothFirmwareStagingService.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <system_error>

namespace alfa {

inline constexpr std::uint64_t kBluetoothFirmwareBeginSelector = 1;
inline constexpr std::uint64_t kBluetoothFirmwareAppendSelector = 2;
inline constexpr std::uint64_t kBluetoothFirmwareInitializeSelector = 3;
inline constexpr std::uint64_t kBluetoothFirmwareStatusSelector = 4;
inline constexpr std::uint64_t kBluetoothHciResetSelector = 5;
inline constexpr std::uint64_t kBluetoothHciReadLocalVersionSelector = 6;
inline constexpr std::uint64_t kBluetoothHciReadAddressSelector = 7;
inline constexpr std::uint64_t kBluetoothHciSetScanParametersSelector = 8;
inline constexpr std::uint64_t kBluetoothHciStartScanSelector = 9;
inline constexpr std::uint64_t kBluetoothHciStopScanSelector = 10;
inline constexpr std::uint64_t kBluetoothHciNextEventSelector = 11;
inline constexpr std::uint64_t kBluetoothHciCancelEventReadSelector = 12;
inline constexpr std::uint64_t kBluetoothHciSetEventMaskSelector = 13;
inline constexpr std::uint64_t kBluetoothHciSetLeEventMaskSelector = 14;
inline constexpr std::uint64_t kBluetoothHciCommandSelector = 15;
inline constexpr std::uint64_t kBluetoothHciReadAclSelector = 16;
inline constexpr std::uint64_t kBluetoothHciWriteAclSelector = 17;
inline constexpr std::uint64_t kBluetoothHciCancelAclReadSelector = 18;
inline constexpr std::uint64_t kBluetoothMaximumSelector =
    kBluetoothHciCancelAclReadSelector;
inline constexpr std::uint32_t kBluetoothControlVersion = 1;
inline constexpr std::size_t kBluetoothFirmwareBeginWireSize = 16;
inline constexpr std::size_t kBluetoothFirmwareAppendHeaderWireSize = 16;
inline constexpr std::size_t kBluetoothFirmwareStatusWireSize = 40;
inline constexpr std::size_t kBluetoothMaximumHciEventWireSize = 257;
inline constexpr std::size_t kBluetoothMaximumHciCommandWireSize = 258;
inline constexpr std::size_t kBluetoothMaximumAclPacketWireSize = 4096;
inline constexpr std::size_t kMaximumBluetoothFirmwareAppendWireSize =
    kBluetoothFirmwareAppendHeaderWireSize +
    Mt7921BluetoothFirmwareStagingService::maximumChunkSize;

struct Mt7921BluetoothFirmwareAppendRequest {
  std::size_t offset;
  std::span<const std::byte> bytes;
};

class Mt7921BluetoothControlWire {
public:
  static std::optional<std::size_t>
  decodeBegin(std::span<const std::byte> input) noexcept;
  static std::optional<Mt7921BluetoothFirmwareAppendRequest>
  decodeAppend(std::span<const std::byte> input) noexcept;
  static std::array<std::byte, kBluetoothFirmwareStatusWireSize>
  encodeStatus(const Mt7921BluetoothFirmwareStagingStatus &status) noexcept;
};

class Mt7921BluetoothControl final {
public:
  explicit Mt7921BluetoothControl(
      Mt7921BluetoothFirmwareStagingService &stagingService) noexcept;

  std::error_code handle(std::uint64_t selector,
                         std::span<const std::byte> input,
                         std::span<std::byte> output);

private:
  Mt7921BluetoothFirmwareStagingService &stagingService_;
};

} // namespace alfa
