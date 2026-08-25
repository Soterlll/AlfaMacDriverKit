#pragma once

#include "../Driver/Include/Mt7921BluetoothFirmwareLoader.hpp"

class DriverKitBluetoothFirmwareTiming final
    : public alfa::Mt7921BluetoothFirmwareTiming {
public:
  void waitForEventPoll() noexcept override;
  void waitBeforeProgressRetry() noexcept override;
  void waitForActivation() noexcept override;
};
