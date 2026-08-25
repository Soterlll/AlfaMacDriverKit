#pragma once

#include "Mt7921RegisterTransport.hpp"
#include "UhwRegisterTransport.hpp"

#include <cstddef>

namespace alfa {

class Mt7921UhwRegisterTransport final : public UhwRegisterTransport {
public:
  explicit Mt7921UhwRegisterTransport(UsbControlTransfer &control,
                                      std::size_t maxAttempts = 3) noexcept;

  std::error_code readUhwRegister(std::uint32_t address,
                                  std::uint32_t &value) override;
  std::error_code writeUhwRegister(std::uint32_t address,
                                   std::uint32_t value) override;
  void waitUhwMicroseconds(std::uint32_t microseconds) noexcept override;
  void waitUhwMilliseconds(std::uint32_t milliseconds) noexcept override;

private:
  static bool isReadAllowed(std::uint32_t address) noexcept;
  static bool isWriteAllowed(std::uint32_t address) noexcept;
  static bool isRetryable(const std::error_code &error) noexcept;

  UsbControlTransfer &control_;
  std::size_t maxAttempts_;
};

} // namespace alfa
