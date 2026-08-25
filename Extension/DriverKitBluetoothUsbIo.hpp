#pragma once

#include "../Driver/Include/Mt7921BluetoothUsbTransport.hpp"
#include "DriverKitUsbControlTransfer.hpp"

class IOUSBHostInterface;

class DriverKitBluetoothUsbIo final : public alfa::Mt7921BluetoothUsbIo {
public:
  explicit DriverKitBluetoothUsbIo(IOUSBHostInterface &usbInterface) noexcept;

  bool controlOut(const alfa::Mt7921BluetoothUsbControlRequest &request,
                  std::span<const std::byte> data) override;
  std::optional<std::vector<std::byte>>
  controlIn(const alfa::Mt7921BluetoothUsbControlRequest &request) override;

private:
  DriverKitUsbControlTransfer controlTransfer_;
};
