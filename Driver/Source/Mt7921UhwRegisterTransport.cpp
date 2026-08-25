#include "Mt7921UhwRegisterTransport.hpp"

#include "Mt7921UhwProtocol.hpp"

#include <algorithm>
#include <array>

namespace alfa {
namespace {

constexpr std::uint32_t kEndpointResetOptions = 0x74011890;
constexpr std::uint32_t kWfsysResetControl = 0x70002600;
constexpr std::uint32_t kWfsysStatus = 0x74000a20;
constexpr std::uint32_t kWfsysStatusSelect = 0x74000a24;

} // namespace

Mt7921UhwRegisterTransport::Mt7921UhwRegisterTransport(
    UsbControlTransfer &control, std::size_t maxAttempts) noexcept
    : control_(control), maxAttempts_(std::max<std::size_t>(1, maxAttempts)) {}

std::error_code
Mt7921UhwRegisterTransport::readUhwRegister(std::uint32_t address,
                                            std::uint32_t &value) {
  if (!isReadAllowed(address)) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }

  std::array<std::byte, 4> buffer{};
  const auto setup = Mt7921UhwProtocol::readRegister(address);
  for (std::size_t attempt = 0; attempt < maxAttempts_; ++attempt) {
    std::size_t transferred = 0;
    const auto error = control_.read(setup, buffer, transferred);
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

std::error_code
Mt7921UhwRegisterTransport::writeUhwRegister(std::uint32_t address,
                                             std::uint32_t value) {
  if (!isWriteAllowed(address)) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }

  const auto buffer = Mt7921UsbProtocol::encodeRegisterValue(value);
  const auto setup = Mt7921UhwProtocol::writeRegister(address);
  for (std::size_t attempt = 0; attempt < maxAttempts_; ++attempt) {
    std::size_t transferred = 0;
    const auto error = control_.write(setup, buffer, transferred);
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

bool Mt7921UhwRegisterTransport::isReadAllowed(std::uint32_t address) noexcept {
  return address == kEndpointResetOptions || address == kWfsysResetControl ||
         address == kWfsysStatus;
}

bool Mt7921UhwRegisterTransport::isWriteAllowed(
    std::uint32_t address) noexcept {
  return address == kEndpointResetOptions || address == kWfsysResetControl ||
         address == kWfsysStatusSelect;
}

void Mt7921UhwRegisterTransport::waitUhwMicroseconds(
    std::uint32_t microseconds) noexcept {
  control_.waitMicroseconds(microseconds);
}

void Mt7921UhwRegisterTransport::waitUhwMilliseconds(
    std::uint32_t milliseconds) noexcept {
  control_.waitMilliseconds(milliseconds);
}

bool Mt7921UhwRegisterTransport::isRetryable(
    const std::error_code &error) noexcept {
  return error == std::errc::timed_out || error == std::errc::io_error ||
         error == std::errc::resource_unavailable_try_again;
}

} // namespace alfa
