#include "StationFirmwareCoordinator.hpp"

#include <limits>
#include <utility>

namespace alfa {
namespace {

bool isZero(const MacAddress &address) noexcept {
  for (const std::uint8_t byte : address.bytes) {
    if (byte != 0) {
      return false;
    }
  }
  return true;
}

bool isUnicast(const MacAddress &address) noexcept {
  return !isZero(address) && (address.bytes[0] & 0x01U) == 0;
}

} // namespace

StationFirmwareCoordinator::StationFirmwareCoordinator(
    StationFirmwareBackend &backend) noexcept
    : backend_(backend) {}

std::error_code
StationFirmwareCoordinator::prepare(StationFirmwareTarget target) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (hasTarget_ || state_ != StationFirmwareState::idle) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  if (!validTarget(target)) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  target_ = std::move(target);
  hasTarget_ = true;
  if (transactionSequence_ != std::numeric_limits<std::uint64_t>::max()) {
    ++transactionSequence_;
  }

  if (const auto error = backend_.prepareBss(target_)) {
    const auto cleanupError = backend_.removeBss(target_);
    if (cleanupError) {
      bssPrepared_ = true;
      cleanupFailed_ = true;
      refreshState();
      return cleanupError;
    }
    hasTarget_ = false;
    target_ = {};
    return error;
  }
  bssPrepared_ = true;
  refreshState();

  if (const auto error = backend_.preparePeers(target_)) {
    const auto rollbackError = cleanup();
    return rollbackError ? rollbackError : error;
  }
  peersPrepared_ = true;
  refreshState();
  return {};
}

std::error_code
StationFirmwareCoordinator::activate(std::uint16_t associationIdentifier) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!hasTarget_ || !bssPrepared_ || !peersPrepared_ || associationActive_ ||
      state_ != StationFirmwareState::peersPrepared) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (associationIdentifier == 0 || associationIdentifier > 2007) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  if (const auto error =
          backend_.activateAssociation(target_, associationIdentifier)) {
    return error;
  }
  associationIdentifier_ = associationIdentifier;
  associationActive_ = true;
  refreshState();
  return {};
}

std::error_code StationFirmwareCoordinator::configureBlockAck(
    StationBlockAckConfiguration configuration) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!hasTarget_ || !associationActive_ || associationIdentifier_ == 0 ||
      configuration.trafficIdentifier > 7 || configuration.windowSize == 0 ||
      configuration.windowSize > kMaximumStationBlockAckWindowSize ||
      configuration.startingSequenceNumber > 0x0fffU) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  const auto error = backend_.configureBlockAck(target_, associationIdentifier_,
                                                configuration);
  if (error) {
    cleanupFailed_ = true;
    refreshState();
  }
  return error;
}

std::error_code StationFirmwareCoordinator::cleanup() noexcept {
  if (!hasTarget_) {
    cleanupFailed_ = false;
    refreshState();
    return {};
  }

  cleanupFailed_ = false;
  if (associationActive_) {
    const auto error = backend_.deactivateAssociation(target_);
    if (error) {
      cleanupFailed_ = true;
      refreshState();
      return error;
    }
    associationActive_ = false;
    associationIdentifier_ = 0;
  }
  if (peersPrepared_) {
    const auto error = backend_.removePeers(target_);
    if (error) {
      cleanupFailed_ = true;
      refreshState();
      return error;
    }
    peersPrepared_ = false;
  }
  if (bssPrepared_) {
    const auto error = backend_.removeBss(target_);
    if (error) {
      cleanupFailed_ = true;
      refreshState();
      return error;
    }
    bssPrepared_ = false;
  }

  if (!associationActive_ && !peersPrepared_ && !bssPrepared_) {
    hasTarget_ = false;
    associationIdentifier_ = 0;
    target_ = {};
  }
  refreshState();
  return {};
}

std::error_code StationFirmwareCoordinator::beginShutdown() noexcept {
  shuttingDown_ = true;
  return cleanup();
}

StationFirmwareStatus StationFirmwareCoordinator::status() const noexcept {
  return {
      .state = state_,
      .bssPrepared = bssPrepared_,
      .peersPrepared = peersPrepared_,
      .associationActive = associationActive_,
      .shuttingDown = shuttingDown_,
      .associationIdentifier = associationIdentifier_,
      .transactionSequence = transactionSequence_,
  };
}

bool StationFirmwareCoordinator::validTarget(
    const StationFirmwareTarget &target) noexcept {
  return isManagedStationChannel(target.channel) &&
         isUnicast(target.stationAddress) && isUnicast(target.bssid) &&
         target.stationAddress.bytes != target.bssid.bytes &&
         target.beaconInterval != 0 && target.dtimPeriod != 0;
}

void StationFirmwareCoordinator::refreshState() noexcept {
  if (!hasTarget_) {
    state_ = StationFirmwareState::idle;
  } else if (cleanupFailed_) {
    state_ = StationFirmwareState::recoveryRequired;
  } else if (associationActive_ && peersPrepared_ && bssPrepared_) {
    state_ = StationFirmwareState::active;
  } else if (!associationActive_ && peersPrepared_ && bssPrepared_) {
    state_ = StationFirmwareState::peersPrepared;
  } else if (!associationActive_ && !peersPrepared_ && bssPrepared_) {
    state_ = StationFirmwareState::bssPrepared;
  } else {
    state_ = StationFirmwareState::recoveryRequired;
  }
}

} // namespace alfa
