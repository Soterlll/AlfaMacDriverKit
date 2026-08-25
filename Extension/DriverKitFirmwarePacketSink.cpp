#include "DriverKitFirmwarePacketSink.hpp"

#include "DriverKitIoBuffer.hpp"

#include <DriverKit/IOLib.h>
#include <USBDriverKit/IOUSBHostInterface.h>
#include <USBDriverKit/IOUSBHostPipe.h>
#include <USBDriverKit/USBDriverKitDefs.h>
#include <os/log.h>

#include <cstddef>
#include <cstring>

namespace {

constexpr std::uint8_t kCommandOutEndpoint = 0x08;
constexpr std::uint8_t kScatterOutEndpoint = 0x04;
constexpr std::uint32_t kWriteTimeoutMilliseconds = 1000;

} // namespace

DriverKitFirmwarePacketSink::DriverKitFirmwarePacketSink(
    IOUSBHostInterface &usbInterface) noexcept
    : usbInterface_(usbInterface) {}

DriverKitFirmwarePacketSink::~DriverKitFirmwarePacketSink() {
  cancel();
  OSSafeReleaseNULL(scatterOutPipe_);
  OSSafeReleaseNULL(commandOutPipe_);
}

std::error_code DriverKitFirmwarePacketSink::initialize() {
  if (commandOutPipe_ != nullptr || scatterOutPipe_ != nullptr) {
    return std::make_error_code(std::errc::operation_in_progress);
  }

  kern_return_t result =
      usbInterface_.CopyPipe(kCommandOutEndpoint, &commandOutPipe_);
  if (result != kIOReturnSuccess || commandOutPipe_ == nullptr) {
    OSSafeReleaseNULL(commandOutPipe_);
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::no_such_device)
               : translateError(result);
  }

  result = usbInterface_.CopyPipe(kScatterOutEndpoint, &scatterOutPipe_);
  if (result != kIOReturnSuccess || scatterOutPipe_ == nullptr) {
    OSSafeReleaseNULL(scatterOutPipe_);
    OSSafeReleaseNULL(commandOutPipe_);
    return result == kIOReturnSuccess
               ? std::make_error_code(std::errc::no_such_device)
               : translateError(result);
  }

  canceled_.store(false, std::memory_order_release);
  return {};
}

std::error_code
DriverKitFirmwarePacketSink::send(alfa::FirmwarePacketRoute route,
                                  std::span<const std::byte> packet) {
  if (canceled_.load(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (packet.empty() || packet.size() > UINT32_MAX) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  IOUSBHostPipe *pipe = nullptr;
  switch (route) {
  case alfa::FirmwarePacketRoute::mcuCommand:
    pipe = commandOutPipe_;
    break;
  case alfa::FirmwarePacketRoute::firmwareScatter:
    pipe = scatterOutPipe_;
    break;
  default:
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (pipe == nullptr) {
    return std::make_error_code(std::errc::not_connected);
  }

  if (route == alfa::FirmwarePacketRoute::mcuCommand && packet.size() > 43) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: MCU TX cid=0x%02x seq=%u bytes=%u",
           std::to_integer<unsigned>(packet[40]),
           std::to_integer<unsigned>(packet[43]),
           static_cast<unsigned>(packet.size()));
  } else if (route == alfa::FirmwarePacketRoute::firmwareScatter) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: firmware scatter TX bytes=%u",
           static_cast<unsigned>(packet.size()));
  }

  DriverKitIoBuffer ioBuffer;
  if (const std::error_code error = ioBuffer.prepare(packet.size())) {
    return error;
  }

  std::memcpy(ioBuffer.bytes(), packet.data(), packet.size());
  std::uint32_t actual = 0;
  const kern_return_t result =
      pipe->IO(ioBuffer.memory(), static_cast<std::uint32_t>(packet.size()),
               &actual, kWriteTimeoutMilliseconds);
  if (result != kIOReturnSuccess) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: firmware USB TX failed route=%u result=0x%x",
           static_cast<unsigned>(route), result);
    return translateError(result);
  }
  return actual == packet.size()
             ? std::error_code{}
             : std::make_error_code(std::errc::message_size);
}

void DriverKitFirmwarePacketSink::cancel() noexcept {
  canceled_.store(true, std::memory_order_release);
  if (commandOutPipe_ != nullptr) {
    commandOutPipe_->Abort(kIOUSBAbortSynchronous, kIOReturnAborted, nullptr);
  }
  if (scatterOutPipe_ != nullptr) {
    scatterOutPipe_->Abort(kIOUSBAbortSynchronous, kIOReturnAborted, nullptr);
  }
}

std::error_code
DriverKitFirmwarePacketSink::translateError(kern_return_t result) noexcept {
  if (result == kIOReturnSuccess) {
    return {};
  }
  if (result == kIOReturnTimeout) {
    return std::make_error_code(std::errc::timed_out);
  }
  if (result == kIOReturnAborted) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (result == kIOReturnNoDevice || result == kIOReturnNotOpen) {
    return std::make_error_code(std::errc::not_connected);
  }
  if (result == kIOReturnNoMemory) {
    return std::make_error_code(std::errc::not_enough_memory);
  }
  return std::make_error_code(std::errc::io_error);
}
