#include "Mt7921UsbDmaConfigurator.hpp"

namespace alfa {

Mt7921UsbDmaConfigurator::Mt7921UsbDmaConfigurator(
    DmaInitialization &dmaInitialization,
    EndpointResetConfiguration &endpointResetConfiguration,
    WfsysRecovery &recovery, std::size_t maximumEndpointAttempts) noexcept
    : dmaInitialization_(dmaInitialization),
      endpointResetConfiguration_(endpointResetConfiguration),
      recovery_(recovery), maximumEndpointAttempts_(maximumEndpointAttempts) {}

std::error_code Mt7921UsbDmaConfigurator::configure() {
  if (state_ == UsbDmaConfigurationState::complete) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  if (state_ == UsbDmaConfigurationState::failed) {
    return std::make_error_code(std::errc::state_not_recoverable);
  }
  if (state_ == UsbDmaConfigurationState::recoveryRequired) {
    return std::make_error_code(std::errc::state_not_recoverable);
  }
  if (maximumEndpointAttempts_ == 0) {
    state_ = UsbDmaConfigurationState::failed;
    return std::make_error_code(std::errc::invalid_argument);
  }

  if (state_ == UsbDmaConfigurationState::idle) {
    if (const auto error = dmaInitialization_.initializeCoreAndRouteEvents()) {
      state_ = UsbDmaConfigurationState::recoveryRequired;
      return error;
    }
    state_ = UsbDmaConfigurationState::dmaConfigured;
  }

  ++endpointAttempts_;
  if (const auto error = endpointResetConfiguration_.clearResetOptions()) {
    if (endpointAttempts_ >= maximumEndpointAttempts_) {
      state_ = UsbDmaConfigurationState::recoveryRequired;
    }
    return error;
  }
  state_ = UsbDmaConfigurationState::complete;
  return {};
}

std::error_code Mt7921UsbDmaConfigurator::recover() {
  if (state_ == UsbDmaConfigurationState::failed) {
    return std::make_error_code(std::errc::state_not_recoverable);
  }
  if (state_ != UsbDmaConfigurationState::recoveryRequired) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }

  if (const auto error = recovery_.reset()) {
    state_ = UsbDmaConfigurationState::failed;
    return error;
  }

  endpointAttempts_ = 0;
  state_ = UsbDmaConfigurationState::idle;
  return {};
}

UsbDmaConfigurationState Mt7921UsbDmaConfigurator::state() const noexcept {
  return state_;
}

} // namespace alfa
