#include "Mt7921FirmwareStagingService.hpp"

#include <algorithm>

namespace alfa {

Mt7921FirmwareStagingService::Mt7921FirmwareStagingService(
    DeviceFirmwareInitialization &initializer) noexcept
    : initializer_(initializer) {}

std::error_code Mt7921FirmwareStagingService::begin(FirmwareKind kind,
                                                    std::size_t totalBytes) {
  if (const auto error = enterOperation()) {
    return error;
  }
  const auto finish = [this] { leaveOperation(); };

  if (totalBytes == 0 || totalBytes > kMaximumFirmwareSize) {
    finish();
    return std::make_error_code(std::errc::invalid_argument);
  }

  const auto current = state_.load(std::memory_order_acquire);
  if (kind == FirmwareKind::romPatch) {
    if (current != FirmwareStagingState::empty) {
      finish();
      return std::make_error_code(std::errc::operation_in_progress);
    }
    patch_.assign(totalBytes, std::byte{0});
    expectedPatchBytes_.store(totalBytes, std::memory_order_release);
    receivedPatchBytes_.store(0, std::memory_order_release);
    state_.store(FirmwareStagingState::receivingPatch,
                 std::memory_order_release);
    finish();
    return {};
  }

  if (kind != FirmwareKind::wmRam ||
      current != FirmwareStagingState::patchReady) {
    finish();
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  ram_.assign(totalBytes, std::byte{0});
  expectedRamBytes_.store(totalBytes, std::memory_order_release);
  receivedRamBytes_.store(0, std::memory_order_release);
  state_.store(FirmwareStagingState::receivingRam,
               std::memory_order_release);
  finish();
  return {};
}

std::error_code
Mt7921FirmwareStagingService::append(FirmwareKind kind, std::size_t offset,
                                     std::span<const std::byte> bytes) {
  if (const auto error = enterOperation()) {
    return error;
  }
  const auto finish = [this] { leaveOperation(); };

  if (bytes.empty() || bytes.size() > kMaximumChunkSize) {
    finish();
    return std::make_error_code(std::errc::message_size);
  }

  std::vector<std::byte> *destination = nullptr;
  std::atomic<std::size_t> *received = nullptr;
  FirmwareStagingState completedState{};
  const auto current = state_.load(std::memory_order_acquire);
  if (kind == FirmwareKind::romPatch &&
      current == FirmwareStagingState::receivingPatch) {
    destination = &patch_;
    received = &receivedPatchBytes_;
    completedState = FirmwareStagingState::patchReady;
  } else if (kind == FirmwareKind::wmRam &&
             current == FirmwareStagingState::receivingRam) {
    destination = &ram_;
    received = &receivedRamBytes_;
    completedState = FirmwareStagingState::readyToInitialize;
  } else {
    finish();
    return std::make_error_code(std::errc::operation_not_permitted);
  }

  const std::size_t receivedBytes = received->load(std::memory_order_acquire);
  if (offset != receivedBytes || offset > destination->size() ||
      bytes.size() > destination->size() - offset) {
    finish();
    return std::make_error_code(std::errc::invalid_argument);
  }
  std::copy(bytes.begin(), bytes.end(), destination->begin() + offset);
  const std::size_t newReceivedBytes = receivedBytes + bytes.size();
  received->store(newReceivedBytes, std::memory_order_release);
  if (newReceivedBytes == destination->size()) {
    state_.store(completedState, std::memory_order_release);
  }
  finish();
  return {};
}

std::error_code Mt7921FirmwareStagingService::commit() {
  if (const auto error = enterOperation()) {
    return error;
  }
  if (state_.load(std::memory_order_acquire) !=
      FirmwareStagingState::readyToInitialize) {
    leaveOperation();
    return std::make_error_code(std::errc::operation_not_permitted);
  }

  state_.store(FirmwareStagingState::initializing, std::memory_order_release);
  const std::error_code error = initializer_.initialize(patch_, ram_);
  if (error) {
    state_.store(FirmwareStagingState::failed, std::memory_order_release);
  } else {
    state_.store(FirmwareStagingState::initialized, std::memory_order_release);
  }
  releaseFirmwareMemory();
  leaveOperation();
  return error;
}

std::error_code Mt7921FirmwareStagingService::adopt() {
  if (const auto error = enterOperation()) {
    return error;
  }
  if (state_.load(std::memory_order_acquire) != FirmwareStagingState::empty) {
    leaveOperation();
    return std::make_error_code(std::errc::operation_in_progress);
  }

  state_.store(FirmwareStagingState::initializing, std::memory_order_release);
  const std::error_code error = initializer_.adoptRunningFirmware();
  state_.store(error ? FirmwareStagingState::empty
                     : FirmwareStagingState::initialized,
               std::memory_order_release);
  leaveOperation();
  return error;
}

FirmwareStagingStatus Mt7921FirmwareStagingService::status() const noexcept {
  return FirmwareStagingStatus{
      state_.load(std::memory_order_acquire),
      expectedPatchBytes_.load(std::memory_order_acquire),
      receivedPatchBytes_.load(std::memory_order_acquire),
      expectedRamBytes_.load(std::memory_order_acquire),
      receivedRamBytes_.load(std::memory_order_acquire), initializer_.phase(),
      initializer_.lastError()};
}

void Mt7921FirmwareStagingService::cancel() noexcept {
  state_.store(FirmwareStagingState::canceled, std::memory_order_release);
  while (operationInProgress_.test(std::memory_order_acquire)) {
    operationInProgress_.wait(true, std::memory_order_acquire);
  }
  state_.store(FirmwareStagingState::canceled, std::memory_order_release);
  releaseFirmwareMemory();
}

std::error_code Mt7921FirmwareStagingService::enterOperation() noexcept {
  if (state_.load(std::memory_order_acquire) ==
      FirmwareStagingState::canceled) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  if (state_.load(std::memory_order_acquire) ==
      FirmwareStagingState::canceled) {
    leaveOperation();
    return std::make_error_code(std::errc::operation_canceled);
  }
  return {};
}

void Mt7921FirmwareStagingService::leaveOperation() noexcept {
  operationInProgress_.clear(std::memory_order_release);
  operationInProgress_.notify_all();
}

void Mt7921FirmwareStagingService::releaseFirmwareMemory() noexcept {
  std::vector<std::byte>{}.swap(patch_);
  std::vector<std::byte>{}.swap(ram_);
}

} // namespace alfa
