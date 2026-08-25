#pragma once

#include <cstdint>
#include <system_error>

namespace alfa {

class RegisterTransport {
public:
  virtual ~RegisterTransport() = default;

  virtual std::error_code readRegister(std::uint32_t address,
                                       std::uint32_t &value) = 0;
  virtual std::error_code writeRegister(std::uint32_t address,
                                        std::uint32_t value) = 0;
  virtual void waitForRegisterPoll() noexcept {}
  virtual void waitMicroseconds(std::uint32_t) noexcept {}
};

} // namespace alfa
