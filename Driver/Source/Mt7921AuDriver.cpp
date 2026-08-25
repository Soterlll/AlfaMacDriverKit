#include "Mt7921AuDriver.hpp"

#include <cerrno>

namespace alfa {

namespace {

constexpr std::uint32_t kChipIdentifierRegister = 0x70010200;
constexpr std::uint32_t kHardwareRevisionRegister = 0x70010204;

bool isExpectedChip(std::uint32_t identifier) {
  const std::uint16_t model = static_cast<std::uint16_t>(identifier);
  return model == 0x7961 || model == 0x7921;
}

} // namespace

Mt7921AuDriver::Mt7921AuDriver(RegisterTransport &transport) noexcept
    : transport_(&transport) {}

std::error_code Mt7921AuDriver::start() {
  if (state_ != DriverState::stopped) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  if (transport_ == nullptr) {
    return std::make_error_code(std::errc::not_connected);
  }

  std::uint32_t identifier = 0;
  if (const std::error_code error =
          transport_->readRegister(kChipIdentifierRegister, identifier)) {
    return error;
  }
  if (!isExpectedChip(identifier)) {
    return std::make_error_code(std::errc::no_such_device);
  }

  std::uint32_t revision = 0;
  if (const std::error_code error =
          transport_->readRegister(kHardwareRevisionRegister, revision)) {
    return error;
  }

  chipIdentifier_ = identifier;
  hardwareRevision_ = revision;
  state_ = DriverState::usbOpened;
  return {};
}

void Mt7921AuDriver::stop() noexcept {
  state_ = DriverState::stopped;
  chipIdentifier_ = 0;
  hardwareRevision_ = 0;
}

DriverState Mt7921AuDriver::state() const noexcept { return state_; }


std::uint32_t Mt7921AuDriver::chipIdentifier() const noexcept {
  return chipIdentifier_;
}

std::uint32_t Mt7921AuDriver::hardwareRevision() const noexcept {
  return hardwareRevision_;
}

} // namespace alfa
