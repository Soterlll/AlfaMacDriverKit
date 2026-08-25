#pragma once

#include "Mt7921BluetoothFirmwareLoader.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace alfa {

enum class Mt7921BluetoothInitializationError : std::uint8_t {
  none,
  identityReadFailed,
  unsupportedDevice,
  firmwareLoadFailed,
  endpointResetConfigurationFailed,
  functionEnableFailed,
  responseTimeout,
  unexpectedResponse,
};

struct Mt7921BluetoothIdentity {
  std::uint32_t deviceIdentifier;
  std::uint32_t firmwareVersion;
  std::uint32_t firmwareFlavor;
};

struct Mt7921BluetoothInitializationResult {
  Mt7921BluetoothInitializationError error;
  Mt7921BluetoothIdentity identity;
};

class Mt7921BluetoothInitialization {
public:
  virtual ~Mt7921BluetoothInitialization() = default;

  virtual Mt7921BluetoothInitializationResult
  initialize(std::span<const std::byte> firmware) = 0;
};

class Mt7921BluetoothInitializer final : public Mt7921BluetoothInitialization {
public:
  static constexpr std::uint32_t supportedDeviceIdentifier = 0x00007961;

  Mt7921BluetoothInitializer(Mt7921BluetoothUsbTransport &transport,
                             Mt7921BluetoothFirmwareTiming &timing) noexcept;

  Mt7921BluetoothInitializationResult
  initialize(std::span<const std::byte> firmware) override;

private:
  std::optional<Mt7921BluetoothWmtEvent> receiveEvent();

  Mt7921BluetoothUsbTransport &transport_;
  Mt7921BluetoothFirmwareTiming &timing_;
};

} // namespace alfa
