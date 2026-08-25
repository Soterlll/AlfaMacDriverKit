#include "Mt7921BluetoothInitializer.hpp"

#include <array>

namespace alfa {

namespace {

constexpr std::uint32_t kDeviceIdentifierRegister = 0x70010200;
constexpr std::uint32_t kFirmwareVersionRegister = 0x80021004;
constexpr std::uint32_t kFirmwareFlavorRegister = 0x70010020;
constexpr std::uint32_t kEndpointResetOptionRegister = 0x74011890;
constexpr std::uint32_t kEndpointResetInOut = 0x00010001;

Mt7921BluetoothInitializationResult
failure(Mt7921BluetoothInitializationError error,
        Mt7921BluetoothIdentity identity = {}) noexcept {
  return Mt7921BluetoothInitializationResult{error, identity};
}

} // namespace

Mt7921BluetoothInitializer::Mt7921BluetoothInitializer(
    Mt7921BluetoothUsbTransport &transport,
    Mt7921BluetoothFirmwareTiming &timing) noexcept
    : transport_(transport), timing_(timing) {}

Mt7921BluetoothInitializationResult
Mt7921BluetoothInitializer::initialize(std::span<const std::byte> firmware) {
  const auto deviceIdentifier =
      transport_.readRegister(kDeviceIdentifierRegister);
  const auto firmwareVersion =
      transport_.readRegister(kFirmwareVersionRegister);
  const auto firmwareFlavor = transport_.readRegister(kFirmwareFlavorRegister);
  if (!deviceIdentifier || !firmwareVersion || !firmwareFlavor) {
    return failure(Mt7921BluetoothInitializationError::identityReadFailed);
  }

  const Mt7921BluetoothIdentity identity{*deviceIdentifier, *firmwareVersion,
                                         *firmwareFlavor};
  if (*deviceIdentifier != supportedDeviceIdentifier) {
    return failure(Mt7921BluetoothInitializationError::unsupportedDevice,
                   identity);
  }

  Mt7921BluetoothFirmwareLoader loader(transport_, timing_);
  if (loader.load(firmware) != Mt7921BluetoothFirmwareLoadError::none) {
    return failure(Mt7921BluetoothInitializationError::firmwareLoadFailed,
                   identity);
  }

  if (!transport_.writeUhwRegister(kEndpointResetOptionRegister,
                                   kEndpointResetInOut)) {
    return failure(
        Mt7921BluetoothInitializationError::endpointResetConfigurationFailed,
        identity);
  }

  constexpr std::array enableData{std::byte{1}};
  if (!transport_.sendWmtCommand(Mt7921BluetoothWmtOperation::functionControl,
                                 0, enableData)) {
    return failure(Mt7921BluetoothInitializationError::functionEnableFailed,
                   identity);
  }
  const auto event = receiveEvent();
  if (!event) {
    return failure(Mt7921BluetoothInitializationError::responseTimeout,
                   identity);
  }
  if (event->operation != Mt7921BluetoothWmtOperation::functionControl) {
    return failure(Mt7921BluetoothInitializationError::unexpectedResponse,
                   identity);
  }

  return Mt7921BluetoothInitializationResult{
      Mt7921BluetoothInitializationError::none, identity};
}

std::optional<Mt7921BluetoothWmtEvent>
Mt7921BluetoothInitializer::receiveEvent() {
  for (std::size_t attempt = 0;
       attempt < Mt7921BluetoothFirmwareLoader::maximumEventPolls; ++attempt) {
    if (auto event = transport_.receiveWmtEvent()) {
      return event;
    }
    if (attempt + 1 < Mt7921BluetoothFirmwareLoader::maximumEventPolls) {
      timing_.waitForEventPoll();
    }
  }
  return std::nullopt;
}

} // namespace alfa
