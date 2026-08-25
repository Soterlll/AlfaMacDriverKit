#pragma once

#include "RegisterTransport.hpp"

#include <cstdint>
#include <system_error>

namespace alfa {

struct Mt7921HardwareReport {
  std::uint32_t chipIdentifier = 0;
  std::uint32_t hardwareRevision = 0;
  std::uint32_t dmaGlobalConfiguration = 0;
  std::uint32_t dmaHostConfiguration = 0;
  std::uint32_t udmaWirelessConfiguration = 0;
  std::uint32_t dmaDummyControl = 0;
};

class Mt7921HardwareDiagnostics final {
public:
  explicit Mt7921HardwareDiagnostics(RegisterTransport &transport) noexcept;

  std::error_code readReport(Mt7921HardwareReport &report);

private:
  RegisterTransport &transport_;
};

} // namespace alfa
