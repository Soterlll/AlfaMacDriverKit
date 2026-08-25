#pragma once

#include "../Driver/Include/Mt7921McuCommandClient.hpp"

#include <DriverKit/IOService.h>

#include <atomic>

class IOUSBHostInterface;
class IOUSBHostPipe;

class DriverKitFirmwarePacketSink final : public alfa::FirmwarePacketSink {
public:
  explicit DriverKitFirmwarePacketSink(
      IOUSBHostInterface &usbInterface) noexcept;
  ~DriverKitFirmwarePacketSink() override;

  std::error_code initialize();
  std::error_code send(alfa::FirmwarePacketRoute route,
                       std::span<const std::byte> packet) override;
  void cancel() noexcept override;

private:
  static std::error_code translateError(kern_return_t result) noexcept;

  IOUSBHostInterface &usbInterface_;
  IOUSBHostPipe *commandOutPipe_{nullptr};
  IOUSBHostPipe *scatterOutPipe_{nullptr};
  std::atomic<bool> canceled_{false};
};
