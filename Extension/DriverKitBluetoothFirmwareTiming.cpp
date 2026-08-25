#include "DriverKitBluetoothFirmwareTiming.hpp"

#include <DriverKit/IOLib.h>

void DriverKitBluetoothFirmwareTiming::waitForEventPoll() noexcept {
  IODelay(500);
}

void DriverKitBluetoothFirmwareTiming::waitBeforeProgressRetry() noexcept {
  IOSleep(100);
}

void DriverKitBluetoothFirmwareTiming::waitForActivation() noexcept {
  IOSleep(100);
}
