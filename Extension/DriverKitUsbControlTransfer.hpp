#pragma once

#include "../Driver/Include/Mt7921RegisterTransport.hpp"

#include <DriverKit/IOService.h>

class IOUSBHostInterface;

class DriverKitUsbControlTransfer final : public alfa::UsbControlTransfer {
public:
  explicit DriverKitUsbControlTransfer(
      IOUSBHostInterface &usbInterface) noexcept;

  std::error_code read(const alfa::UsbControlSetup &setup,
                       std::span<std::byte> buffer,
                       std::size_t &transferred) override;
  std::error_code write(const alfa::UsbControlSetup &setup,
                        std::span<const std::byte> buffer,
                        std::size_t &transferred) override;
  void waitBeforeRetry() noexcept override;
  void waitBeforeRegisterPoll() noexcept override;
  void waitMicroseconds(std::uint32_t microseconds) noexcept override;
  void waitMilliseconds(std::uint32_t milliseconds) noexcept override;

private:
  static std::error_code translateError(kern_return_t result) noexcept;

  IOUSBHostInterface &usbInterface_;
};
