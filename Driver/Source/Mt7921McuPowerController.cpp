#include "Mt7921McuPowerController.hpp"

#include "Mt7921UsbProtocol.hpp"

#include <span>

namespace alfa {
namespace {

constexpr std::uint32_t kConnectionStatus = 0x7c0600f0;
constexpr std::uint32_t kFirmwarePowerOn = 1U;
constexpr std::size_t kMaximumAllowedStatusPolls = 500;

} // namespace

Mt7921McuPowerController::Mt7921McuPowerController(
    UsbControlTransfer &control, RegisterTransport &registers,
    std::size_t maximumStatusPolls) noexcept
    : control_(control), registers_(registers),
      maximumStatusPolls_(maximumStatusPolls) {}

std::error_code Mt7921McuPowerController::powerOn() {
  if (maximumStatusPolls_ == 0 ||
      maximumStatusPolls_ > kMaximumAllowedStatusPolls) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  std::size_t transferred = 0;
  if (const std::error_code error =
          control_.write(Mt7921UsbProtocol::powerOnMcu(),
                         std::span<const std::byte>{}, transferred)) {
    return error;
  }
  if (transferred != 0) {
    return std::make_error_code(std::errc::message_size);
  }

  control_.waitMilliseconds(20);
  for (std::size_t poll = 0; poll < maximumStatusPolls_; ++poll) {
    std::uint32_t status = 0;
    if (const std::error_code error =
            registers_.readRegister(kConnectionStatus, status)) {
      return error;
    }
    if ((status & kFirmwarePowerOn) != 0) {
      return {};
    }
    if (poll + 1 < maximumStatusPolls_) {
      control_.waitMilliseconds(10);
    }
  }
  return std::make_error_code(std::errc::timed_out);
}

} // namespace alfa
