#pragma once

#include <cstdint>
#include <system_error>

namespace alfa {

class UhwRegisterTransport {
public:
  virtual ~UhwRegisterTransport() = default;

  virtual std::error_code readUhwRegister(std::uint32_t address,
                                          std::uint32_t &value) = 0;
  virtual std::error_code writeUhwRegister(std::uint32_t address,
                                           std::uint32_t value) = 0;
  virtual void waitUhwMicroseconds(std::uint32_t) noexcept {}
  virtual void waitUhwMilliseconds(std::uint32_t) noexcept {}
};

} // namespace alfa
