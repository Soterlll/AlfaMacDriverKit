#include "Mt7921RegisterTransport.hpp"

#include <algorithm>
#include <array>

namespace alfa {

Mt7921RegisterTransport::Mt7921RegisterTransport(
    UsbControlTransfer &control, std::size_t maxAttempts) noexcept
    : control_(control), maxAttempts_(std::max<std::size_t>(1, maxAttempts)) {}

std::error_code Mt7921RegisterTransport::readRegister(std::uint32_t address,
                                                      std::uint32_t &value) {
  std::array<std::byte, 4> buffer{};
  const UsbControlSetup setup = Mt7921UsbProtocol::readRegister(address);

  for (std::size_t attempt = 0; attempt < maxAttempts_; ++attempt) {
    std::size_t transferred = 0;
    const std::error_code error = control_.read(setup, buffer, transferred);
    if (!error) {
      if (transferred != buffer.size()) {
        return std::make_error_code(std::errc::message_size);
      }
      value = Mt7921UsbProtocol::decodeRegisterValue(buffer);
      return {};
    }
    if (!isRetryable(error) || attempt + 1 == maxAttempts_) {
      return error;
    }
    control_.waitBeforeRetry();
  }

  return std::make_error_code(std::errc::io_error);
}

std::error_code Mt7921RegisterTransport::writeRegister(std::uint32_t address,
                                                       std::uint32_t value) {
  const auto buffer = Mt7921UsbProtocol::encodeRegisterValue(value);
  const UsbControlSetup setup = Mt7921UsbProtocol::writeRegister(address);

  for (std::size_t attempt = 0; attempt < maxAttempts_; ++attempt) {
    std::size_t transferred = 0;
    const std::error_code error = control_.write(setup, buffer, transferred);
    if (!error) {
      return transferred == buffer.size()
                 ? std::error_code{}
                 : std::make_error_code(std::errc::message_size);
    }
    if (!isRetryable(error) || attempt + 1 == maxAttempts_) {
      return error;
    }
    control_.waitBeforeRetry();
  }

  return std::make_error_code(std::errc::io_error);
}

void Mt7921RegisterTransport::waitForRegisterPoll() noexcept {
  control_.waitBeforeRegisterPoll();
}

void Mt7921RegisterTransport::waitMicroseconds(
    std::uint32_t delay) noexcept {
  control_.waitMicroseconds(delay);
}

bool Mt7921RegisterTransport::isRetryable(
    const std::error_code &error) noexcept {
  return error == std::errc::timed_out || error == std::errc::io_error ||
         error == std::errc::resource_unavailable_try_again;
}

} // namespace alfa
