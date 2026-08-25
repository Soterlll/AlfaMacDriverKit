#pragma once

#include "RegisterTransport.hpp"

#include <cstddef>
#include <cstdint>
#include <system_error>

namespace alfa {

class DmaInitialization {
public:
  virtual ~DmaInitialization() = default;
  virtual std::error_code initializeCoreAndRouteEvents() = 0;
};

class Mt7921DmaInitializer final : public DmaInitialization {
public:
  explicit Mt7921DmaInitializer(RegisterTransport &transport,
                                std::size_t maximumBusyPolls = 1000) noexcept;

  std::error_code initializeCoreAndRouteEvents() override;

private:
  std::error_code updateRegister(std::uint32_t address, std::uint32_t clearMask,
                                 std::uint32_t setMask);
  std::error_code waitForBitsClear(std::uint32_t address, std::uint32_t mask);
  std::error_code verifyRegister(std::uint32_t address, std::uint32_t setMask,
                                 std::uint32_t clearMask);

  RegisterTransport &transport_;
  std::size_t maximumBusyPolls_;
};

} // namespace alfa
