#include "Mt7921WfsysResetController.hpp"

#include <cstdint>

namespace alfa {
namespace {

constexpr std::uint32_t kWfsysResetControl = 0x70002600;
constexpr std::uint32_t kWfsysStatus = 0x74000a20;
constexpr std::uint32_t kWfsysStatusSelect = 0x74000a24;
constexpr std::uint32_t kWholePathReset = 1U;
constexpr std::uint32_t kInitializationDone = 1U << 22;
constexpr std::size_t kMaximumAllowedStatusPolls = 100;

} // namespace

Mt7921WfsysResetController::Mt7921WfsysResetController(
    UhwRegisterTransport &transport,
    EndpointResetConfiguration &endpointResetConfiguration,
    std::size_t maximumStatusPolls) noexcept
    : transport_(transport),
      endpointResetConfiguration_(endpointResetConfiguration),
      maximumStatusPolls_(maximumStatusPolls) {}

std::error_code Mt7921WfsysResetController::reset() {
  if (maximumStatusPolls_ == 0 ||
      maximumStatusPolls_ > kMaximumAllowedStatusPolls) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (const auto error = endpointResetConfiguration_.clearResetOptions()) {
    return error;
  }

  std::uint32_t originalResetControl = 0;
  if (const auto error = transport_.readUhwRegister(kWfsysResetControl,
                                                    originalResetControl)) {
    return error;
  }
  if (const auto error = transport_.writeUhwRegister(
          kWfsysResetControl, originalResetControl | kWholePathReset)) {
    return error;
  }
  transport_.waitUhwMicroseconds(10);

  const auto forceResetDeasserted = [this, originalResetControl]() {
    return transport_.writeUhwRegister(kWfsysResetControl,
                                       originalResetControl & ~kWholePathReset);
  };

  std::uint32_t resetControl = 0;
  if (const auto error =
          transport_.readUhwRegister(kWfsysResetControl, resetControl)) {
    if (forceResetDeasserted()) {
      return std::make_error_code(std::errc::state_not_recoverable);
    }
    return error;
  }
  if (const auto error = transport_.writeUhwRegister(
          kWfsysResetControl, resetControl & ~kWholePathReset)) {
    if (forceResetDeasserted()) {
      return std::make_error_code(std::errc::state_not_recoverable);
    }
    return error;
  }
  if (const auto error = transport_.writeUhwRegister(kWfsysStatusSelect, 0)) {
    return error;
  }

  for (std::size_t poll = 0; poll < maximumStatusPolls_; ++poll) {
    std::uint32_t status = 0;
    if (const auto error = transport_.readUhwRegister(kWfsysStatus, status)) {
      return error;
    }
    if ((status & kInitializationDone) != 0) {
      return {};
    }
    if (poll + 1 < maximumStatusPolls_) {
      transport_.waitUhwMilliseconds(100);
    }
  }

  return std::make_error_code(std::errc::timed_out);
}

} // namespace alfa
