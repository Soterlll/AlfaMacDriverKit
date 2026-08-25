#include "Mt7921BluetoothFirmwareStagingService.hpp"

#include <algorithm>

namespace alfa {

Mt7921BluetoothFirmwareStagingService::Mt7921BluetoothFirmwareStagingService(
    Mt7921BluetoothInitialization &initializer) noexcept
    : initializer_(initializer) {}

std::error_code
Mt7921BluetoothFirmwareStagingService::begin(std::size_t totalBytes) {
  if (const auto error = enterOperation()) {
    return error;
  }

  if (totalBytes == 0 || totalBytes > maximumFirmwareSize) {
    leaveOperation();
    return std::make_error_code(std::errc::invalid_argument);
  }
  const auto current = state_.load(std::memory_order_acquire);
  if (current == Mt7921BluetoothFirmwareStagingState::receiving ||
      current == Mt7921BluetoothFirmwareStagingState::ready ||
      current == Mt7921BluetoothFirmwareStagingState::initializing ||
      current == Mt7921BluetoothFirmwareStagingState::initialized) {
    leaveOperation();
    return std::make_error_code(std::errc::operation_in_progress);
  }

  firmware_.assign(totalBytes, std::byte{0});
  expectedBytes_.store(totalBytes, std::memory_order_release);
  receivedBytes_.store(0, std::memory_order_release);
  initializationError_.store(Mt7921BluetoothInitializationError::none,
                             std::memory_order_release);
  deviceIdentifier_.store(0, std::memory_order_release);
  firmwareVersion_.store(0, std::memory_order_release);
  firmwareFlavor_.store(0, std::memory_order_release);
  state_.store(Mt7921BluetoothFirmwareStagingState::receiving,
               std::memory_order_release);
  leaveOperation();
  return {};
}

std::error_code Mt7921BluetoothFirmwareStagingService::append(
    std::size_t offset, std::span<const std::byte> bytes) {
  if (const auto error = enterOperation()) {
    return error;
  }
  if (state_.load(std::memory_order_acquire) !=
      Mt7921BluetoothFirmwareStagingState::receiving) {
    leaveOperation();
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (bytes.empty() || bytes.size() > maximumChunkSize) {
    leaveOperation();
    return std::make_error_code(std::errc::message_size);
  }

  const std::size_t received = receivedBytes_.load(std::memory_order_acquire);
  if (offset != received || offset > firmware_.size() ||
      bytes.size() > firmware_.size() - offset) {
    leaveOperation();
    return std::make_error_code(std::errc::invalid_argument);
  }
  std::copy(bytes.begin(), bytes.end(), firmware_.begin() + offset);
  const std::size_t newReceived = received + bytes.size();
  receivedBytes_.store(newReceived, std::memory_order_release);
  if (newReceived == firmware_.size()) {
    state_.store(Mt7921BluetoothFirmwareStagingState::ready,
                 std::memory_order_release);
  }
  leaveOperation();
  return {};
}

std::error_code Mt7921BluetoothFirmwareStagingService::initialize() {
  if (const auto error = enterOperation()) {
    return error;
  }
  if (state_.load(std::memory_order_acquire) !=
      Mt7921BluetoothFirmwareStagingState::ready) {
    leaveOperation();
    return std::make_error_code(std::errc::operation_not_permitted);
  }

  state_.store(Mt7921BluetoothFirmwareStagingState::initializing,
               std::memory_order_release);
  const auto result = initializer_.initialize(firmware_);
  initializationError_.store(result.error, std::memory_order_release);
  deviceIdentifier_.store(result.identity.deviceIdentifier,
                          std::memory_order_release);
  firmwareVersion_.store(result.identity.firmwareVersion,
                         std::memory_order_release);
  firmwareFlavor_.store(result.identity.firmwareFlavor,
                        std::memory_order_release);
  state_.store(result.error == Mt7921BluetoothInitializationError::none
                   ? Mt7921BluetoothFirmwareStagingState::initialized
                   : Mt7921BluetoothFirmwareStagingState::failed,
               std::memory_order_release);
  releaseFirmwareMemory();
  leaveOperation();
  return result.error == Mt7921BluetoothInitializationError::none
             ? std::error_code{}
             : std::make_error_code(std::errc::io_error);
}

Mt7921BluetoothFirmwareStagingStatus
Mt7921BluetoothFirmwareStagingService::status() const noexcept {
  return Mt7921BluetoothFirmwareStagingStatus{
      state_.load(std::memory_order_acquire),
      expectedBytes_.load(std::memory_order_acquire),
      receivedBytes_.load(std::memory_order_acquire),
      initializationError_.load(std::memory_order_acquire),
      Mt7921BluetoothIdentity{deviceIdentifier_.load(std::memory_order_acquire),
                              firmwareVersion_.load(std::memory_order_acquire),
                              firmwareFlavor_.load(std::memory_order_acquire)}};
}

void Mt7921BluetoothFirmwareStagingService::cancel() noexcept {
  state_.store(Mt7921BluetoothFirmwareStagingState::canceled,
               std::memory_order_release);
  while (operationInProgress_.test(std::memory_order_acquire)) {
    operationInProgress_.wait(true, std::memory_order_acquire);
  }
  state_.store(Mt7921BluetoothFirmwareStagingState::canceled,
               std::memory_order_release);
  releaseFirmwareMemory();
}

std::error_code
Mt7921BluetoothFirmwareStagingService::enterOperation() noexcept {
  if (state_.load(std::memory_order_acquire) ==
      Mt7921BluetoothFirmwareStagingState::canceled) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  if (state_.load(std::memory_order_acquire) ==
      Mt7921BluetoothFirmwareStagingState::canceled) {
    leaveOperation();
    return std::make_error_code(std::errc::operation_canceled);
  }
  return {};
}

void Mt7921BluetoothFirmwareStagingService::leaveOperation() noexcept {
  operationInProgress_.clear(std::memory_order_release);
  operationInProgress_.notify_all();
}

void Mt7921BluetoothFirmwareStagingService::releaseFirmwareMemory() noexcept {
  std::vector<std::byte>{}.swap(firmware_);
}

} // namespace alfa
