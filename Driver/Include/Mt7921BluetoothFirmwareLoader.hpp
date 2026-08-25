#pragma once

#include "Mt7921BluetoothUsbTransport.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace alfa {

class Mt7921BluetoothFirmwareTiming {
public:
  virtual ~Mt7921BluetoothFirmwareTiming() = default;

  virtual void waitForEventPoll() noexcept = 0;
  virtual void waitBeforeProgressRetry() noexcept = 0;
  virtual void waitForActivation() noexcept = 0;
};

enum class Mt7921BluetoothFirmwareLoadError : std::uint8_t {
  none,
  invalidFirmware,
  transferFailed,
  responseTimeout,
  sessionFailed,
};

class Mt7921BluetoothFirmwareLoader {
public:
  static constexpr std::size_t maximumEventPolls = 20000;

  Mt7921BluetoothFirmwareLoader(Mt7921BluetoothUsbTransport &transport,
                                Mt7921BluetoothFirmwareTiming &timing) noexcept;

  Mt7921BluetoothFirmwareLoadError load(std::span<const std::byte> firmware);

private:
  std::optional<Mt7921BluetoothWmtEvent> receiveEvent();

  Mt7921BluetoothUsbTransport &transport_;
  Mt7921BluetoothFirmwareTiming &timing_;
};

} // namespace alfa
