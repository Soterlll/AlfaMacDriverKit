#pragma once

#include "RadioTypes.hpp"
#include "RegisterTransport.hpp"

#include <cstdint>
#include <system_error>

namespace alfa {

class Mt7921AuDriver final {
public:
  Mt7921AuDriver() = default;
  explicit Mt7921AuDriver(RegisterTransport &transport) noexcept;

  std::error_code start();
  void stop() noexcept;
  DriverState state() const noexcept;

  std::uint32_t chipIdentifier() const noexcept;
  std::uint32_t hardwareRevision() const noexcept;

private:
  RegisterTransport *transport_{nullptr};
  DriverState state_{DriverState::stopped};
  std::uint32_t chipIdentifier_{0};
  std::uint32_t hardwareRevision_{0};
};

} // namespace alfa
