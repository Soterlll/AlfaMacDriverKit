#include "StationSecurityCoordinator.hpp"

#include <limits>
#include <utility>

namespace alfa {

StationSecurityCoordinator::StationSecurityCoordinator(
    StationKeyBackend &backend) noexcept
    : backend_(backend) {}

std::error_code
StationSecurityCoordinator::begin(StationFirmwareTarget target,
                                  std::uint16_t associationIdentifier) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (hasTarget_ || state_ != StationSecurityState::idle) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  if (associationIdentifier == 0 || associationIdentifier > 2007) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  target_ = std::move(target);
  associationIdentifier_ = associationIdentifier;
  hasTarget_ = true;
  if (transactionSequence_ != std::numeric_limits<std::uint64_t>::max()) {
    ++transactionSequence_;
  }
  refreshState();
  return {};
}

std::error_code
StationSecurityCoordinator::installPairwiseKey(std::span<const std::byte> key) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!hasTarget_ || pairwiseInstalled_ || groupInstalled_ || portSecured_) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (!validKey(key)) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  const auto error =
      backend_.installKey(target_, associationIdentifier_,
                          StationTemporalKeyKind::pairwise, 0, key);
  if (!error) {
    pairwiseInstalled_ = true;
    refreshState();
  }
  return error;
}

std::error_code
StationSecurityCoordinator::installGroupKey(std::uint8_t keyIndex,
                                            std::span<const std::byte> key) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!hasTarget_ || !pairwiseInstalled_ || groupInstalled_ || portSecured_) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (keyIndex > 3 || !validKey(key)) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  const auto error =
      backend_.installKey(target_, associationIdentifier_,
                          StationTemporalKeyKind::group, keyIndex, key);
  if (!error) {
    groupInstalled_ = true;
    groupKeyIndex_ = keyIndex;
    refreshState();
  }
  return error;
}

std::error_code
StationSecurityCoordinator::replaceGroupKey(std::uint8_t keyIndex,
                                            std::span<const std::byte> key) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!hasTarget_ || !pairwiseInstalled_ || !groupInstalled_ || !portSecured_) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (keyIndex > 3 || !validKey(key)) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  const auto error =
      backend_.replaceGroupKey(target_, associationIdentifier_, keyIndex, key);
  if (!error) {
    groupKeyIndex_ = keyIndex;
    if (transactionSequence_ != std::numeric_limits<std::uint64_t>::max()) {
      ++transactionSequence_;
    }
  }
  return error;
}

std::error_code StationSecurityCoordinator::securePort() {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!hasTarget_ || !pairwiseInstalled_ || !groupInstalled_ || portSecured_) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  const auto error =
      backend_.setPortSecured(target_, associationIdentifier_, true);
  if (!error) {
    portSecured_ = true;
    refreshState();
  }
  return error;
}

std::error_code StationSecurityCoordinator::cleanup() noexcept {
  if (!hasTarget_) {
    cleanupFailed_ = false;
    refreshState();
    return {};
  }

  cleanupFailed_ = false;
  if (portSecured_) {
    const auto error =
        backend_.setPortSecured(target_, associationIdentifier_, false);
    if (error) {
      cleanupFailed_ = true;
      refreshState();
      return error;
    }
    portSecured_ = false;
  }
  if (pairwiseInstalled_ || groupInstalled_) {
    const auto error = backend_.removeKeys(target_, associationIdentifier_);
    if (error) {
      cleanupFailed_ = true;
      refreshState();
      return error;
    }
    pairwiseInstalled_ = false;
    groupInstalled_ = false;
    groupKeyIndex_ = 0;
  }

  hasTarget_ = false;
  associationIdentifier_ = 0;
  target_ = {};
  refreshState();
  return {};
}

std::error_code StationSecurityCoordinator::beginShutdown() noexcept {
  shuttingDown_ = true;
  return cleanup();
}

StationSecurityStatus StationSecurityCoordinator::status() const noexcept {
  return {
      .state = state_,
      .pairwiseInstalled = pairwiseInstalled_,
      .groupInstalled = groupInstalled_,
      .portSecured = portSecured_,
      .shuttingDown = shuttingDown_,
      .groupKeyIndex = groupKeyIndex_,
      .associationIdentifier = associationIdentifier_,
      .transactionSequence = transactionSequence_,
  };
}

bool StationSecurityCoordinator::validKey(
    std::span<const std::byte> key) noexcept {
  return key.size() == 16;
}

void StationSecurityCoordinator::refreshState() noexcept {
  if (!hasTarget_) {
    state_ = StationSecurityState::idle;
  } else if (cleanupFailed_) {
    state_ = StationSecurityState::recoveryRequired;
  } else if (portSecured_ && pairwiseInstalled_ && groupInstalled_) {
    state_ = StationSecurityState::portSecured;
  } else if (!portSecured_ && pairwiseInstalled_ && groupInstalled_) {
    state_ = StationSecurityState::keysInstalled;
  } else if (!portSecured_ && pairwiseInstalled_ && !groupInstalled_) {
    state_ = StationSecurityState::pairwiseInstalled;
  } else {
    state_ = StationSecurityState::recoveryRequired;
  }
}

void secureZero(std::span<std::byte> bytes) noexcept {
  volatile std::byte *cursor = bytes.data();
  for (std::size_t index = 0; index < bytes.size(); ++index) {
    cursor[index] = std::byte{0};
  }
}

} // namespace alfa
