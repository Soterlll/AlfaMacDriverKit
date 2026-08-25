#pragma once

#include "Mt7921DmaInitializer.hpp"
#include "Mt7921EndpointResetController.hpp"
#include "Mt7921WfsysResetController.hpp"

#include <cstddef>
#include <system_error>

namespace alfa {

enum class UsbDmaConfigurationState {
  idle,
  dmaConfigured,
  recoveryRequired,
  complete,
  failed,
};

class UsbDmaConfiguration {
public:
  virtual ~UsbDmaConfiguration() = default;
  virtual std::error_code configure() = 0;
  virtual std::error_code recover() = 0;
};

class Mt7921UsbDmaConfigurator final : public UsbDmaConfiguration {
public:
  Mt7921UsbDmaConfigurator(
      DmaInitialization &dmaInitialization,
      EndpointResetConfiguration &endpointResetConfiguration,
      WfsysRecovery &recovery,
      std::size_t maximumEndpointAttempts = 2) noexcept;

  std::error_code configure() override;
  std::error_code recover() override;
  UsbDmaConfigurationState state() const noexcept;

private:
  DmaInitialization &dmaInitialization_;
  EndpointResetConfiguration &endpointResetConfiguration_;
  WfsysRecovery &recovery_;
  std::size_t maximumEndpointAttempts_;
  std::size_t endpointAttempts_ = 0;
  UsbDmaConfigurationState state_ = UsbDmaConfigurationState::idle;
};

} // namespace alfa
