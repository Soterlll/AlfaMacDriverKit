#pragma once

#include "../Driver/Include/Mt7921McuResponseWaiter.hpp"

#include <DriverKit/IOService.h>

#include <atomic>

class IOUSBHostInterface;
class IOUSBHostPipe;

class DriverKitMcuResponseSource final : public alfa::McuResponseSource {
public:
    explicit DriverKitMcuResponseSource(IOUSBHostInterface& usbInterface) noexcept;
    ~DriverKitMcuResponseSource() override;

    std::error_code initialize();
    std::error_code read(std::span<std::byte> destination, std::size_t& transferred,
                         std::uint32_t timeoutMilliseconds) override;
    void cancel() noexcept override;

private:
    static std::error_code translateError(kern_return_t result) noexcept;

    IOUSBHostInterface& usbInterface_;
    IOUSBHostPipe* dataInPipe_{nullptr};
    std::atomic<bool> canceled_{false};
};
