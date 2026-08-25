#pragma once

#include "Mt7921RadioController.hpp"
#include "RegisterTransport.hpp"

#include <cstddef>
#include <cstdint>
#include <system_error>

namespace alfa {

class Mt7921RadioHardware final
    : public Mt7921RadioHardwareConfiguration {
public:
  explicit Mt7921RadioHardware(
      RegisterTransport &registers,
      std::size_t maximumWtblPolls = 100) noexcept;

  std::error_code initializeMac() override;
  std::error_code clearWirelessTable() override;
  std::error_code configureTiming(Channel channel) override;
  std::error_code resetCounters() override;
  std::error_code reenableReceiveDma() override;

private:
  std::error_code updateRegister(std::uint32_t address,
                                 std::uint32_t clearMask,
                                 std::uint32_t setMask);
  std::error_code readAndDiscard(std::uint32_t address);

  RegisterTransport &registers_;
  std::size_t maximumWtblPolls_;
};

} // namespace alfa
