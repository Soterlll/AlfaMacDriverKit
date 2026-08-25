#pragma once

#include "Mt7921RegisterTransport.hpp"

#include <cstddef>
#include <system_error>

namespace alfa {

class McuPowerControl {
public:
  virtual ~McuPowerControl() = default;
  virtual std::error_code powerOn() = 0;
};

class Mt7921McuPowerController final : public McuPowerControl {
public:
  Mt7921McuPowerController(UsbControlTransfer &control,
                           RegisterTransport &registers,
                           std::size_t maximumStatusPolls = 50) noexcept;

  std::error_code powerOn() override;

private:
  UsbControlTransfer &control_;
  RegisterTransport &registers_;
  std::size_t maximumStatusPolls_;
};

} // namespace alfa
