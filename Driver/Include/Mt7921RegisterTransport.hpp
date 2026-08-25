#pragma once

#include "Mt7921UsbProtocol.hpp"
#include "RegisterTransport.hpp"

#include <cstddef>
#include <span>

namespace alfa {

class UsbControlTransfer {
public:
  virtual ~UsbControlTransfer() = default;

  virtual std::error_code read(const UsbControlSetup &setup,
                               std::span<std::byte> buffer,
                               std::size_t &transferred) = 0;
  virtual std::error_code write(const UsbControlSetup &setup,
                                std::span<const std::byte> buffer,
                                std::size_t &transferred) = 0;
  virtual void waitBeforeRetry() noexcept {}
  virtual void waitBeforeRegisterPoll() noexcept {}
  virtual void waitMicroseconds(std::uint32_t) noexcept {}
  virtual void waitMilliseconds(std::uint32_t) noexcept {}
};

class Mt7921RegisterTransport final : public RegisterTransport {
public:
  explicit Mt7921RegisterTransport(UsbControlTransfer &control,
                                   std::size_t maxAttempts = 3) noexcept;

  std::error_code readRegister(std::uint32_t address,
                               std::uint32_t &value) override;
  std::error_code writeRegister(std::uint32_t address,
                                std::uint32_t value) override;
  void waitForRegisterPoll() noexcept override;
  void waitMicroseconds(std::uint32_t delay) noexcept override;

private:
  static bool isRetryable(const std::error_code &error) noexcept;

  UsbControlTransfer &control_;
  std::size_t maxAttempts_;
};

} // namespace alfa
