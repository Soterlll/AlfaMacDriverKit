#include "StationManagementSession.hpp"

#include <limits>
#include <utility>

namespace alfa {

StationManagementSession::StationManagementSession(
    StationManagementFrameTransmitter &transmitter) noexcept
    : transmitter_(transmitter) {}

std::error_code
StationManagementSession::begin(StationManagementSessionTarget target) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (stateMachine_.phase() != StationManagementPhase::idle) {
    return std::make_error_code(std::errc::operation_in_progress);
  }

  target.management.channel = target.channel;
  auto transition = stateMachine_.begin(target.management, target.retryLimits);
  if (transition.outcome == StationManagementOutcome::failed) {
    lastTransition_ = std::move(transition);
    hasTarget_ = false;
    return std::make_error_code(std::errc::invalid_argument);
  }

  target_ = std::move(target);
  hasTarget_ = true;
  if (operationSequence_ != std::numeric_limits<std::uint64_t>::max()) {
    ++operationSequence_;
  }
  transmittedFrames_ = 0;
  timeoutEvents_ = 0;
  txStatusFailures_ = 0;
  pendingTransmission_.reset();
  return apply(std::move(transition));
}

std::error_code
StationManagementSession::confirmTargetObservation(const MacAddress &bssid) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  auto transition = stateMachine_.confirmTargetObservation(bssid);
  if (transition.outcome == StationManagementOutcome::transmitFrame) {
    pendingTransmission_.reset();
  }
  return apply(std::move(transition));
}

std::error_code StationManagementSession::receiveManagementFrame(
    std::span<const std::byte> frame) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (frame.empty()) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (const auto error = transmitter_.completeManagementExchange()) {
    return error;
  }
  auto transition = stateMachine_.handleFrame(frame);
  if (transition.outcome == StationManagementOutcome::transmitFrame ||
      transition.outcome == StationManagementOutcome::associationSucceeded ||
      transition.outcome == StationManagementOutcome::disconnected ||
      transition.outcome == StationManagementOutcome::failed) {
    pendingTransmission_.reset();
  }
  return apply(std::move(transition));
}

std::error_code StationManagementSession::timeout() {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (timeoutEvents_ != std::numeric_limits<std::uint32_t>::max()) {
    ++timeoutEvents_;
  }
  if (const auto error = transmitter_.completeManagementExchange()) {
    return error;
  }
  pendingTransmission_.reset();
  return apply(stateMachine_.onTimeout());
}

std::error_code
StationManagementSession::requestDisconnect(std::uint16_t reasonCode) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (const auto error = transmitter_.completeManagementExchange()) {
    return error;
  }
  pendingTransmission_.reset();
  return apply(stateMachine_.requestDisconnect(reasonCode));
}

std::error_code StationManagementSession::completeDisconnect() {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (const auto error = transmitter_.completeManagementExchange()) {
    return error;
  }
  pendingTransmission_.reset();
  return apply(stateMachine_.completeDisconnect());
}

std::error_code StationManagementSession::notifyBeaconLoss() {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (const auto error = transmitter_.completeManagementExchange()) {
    return error;
  }
  pendingTransmission_.reset();
  return apply(stateMachine_.notifyBeaconLoss());
}

void StationManagementSession::cancel() noexcept {
  (void)transmitter_.completeManagementExchange();
  pendingTransmission_.reset();
  lastTransition_ = stateMachine_.cancel();
}

void StationManagementSession::beginShutdown() noexcept {
  shuttingDown_ = true;
  cancel();
}

StationManagementSessionStatus
StationManagementSession::status() const noexcept {
  StationManagementSessionStatus output{
      .connectionState = stateMachine_.connectionState(),
      .phase = stateMachine_.phase(),
      .lastOutcome = lastTransition_.outcome,
      .lastFailure = lastTransition_.failure,
      .lastFrameKind = lastTransition_.frameKind,
      .statusCode = lastTransition_.statusCode,
      .associationIdentifier = stateMachine_.associationIdentifier(),
      .reasonCode = lastTransition_.reasonCode,
      .currentAttempt = stateMachine_.currentAttempt(),
      .active = isActivePhase(stateMachine_.phase()),
      .shuttingDown = shuttingDown_,
      .operationSequence = operationSequence_,
      .transmittedFrames = transmittedFrames_,
      .timeoutEvents = timeoutEvents_,
      .txStatusFailures = txStatusFailures_,
      .pendingTransmission =
          pendingTransmission_.value_or(StationManagementTransmitReceipt{}),
      .awaitingTxStatus = pendingTransmission_.has_value(),
  };
  if (hasTarget_) {
    output.channel = target_.channel;
    output.stationAddress = target_.management.stationAddress;
    output.bssid = target_.management.bssid;
  }
  return output;
}

std::error_code
StationManagementSession::apply(StationManagementTransition transition) {
  lastTransition_ = std::move(transition);
  if (lastTransition_.outcome != StationManagementOutcome::transmitFrame) {
    return transitionError(lastTransition_);
  }
  if (!hasTarget_ || lastTransition_.frame.empty()) {
    lastTransition_ = stateMachine_.notifyTransportFailure();
    return std::make_error_code(std::errc::invalid_argument);
  }

  const auto error = transmitter_.transmitManagementFrame(
      target_.channel, lastTransition_.frameKind, lastTransition_.frame);
  if (error) {
    lastTransition_ = stateMachine_.notifyTransportFailure();
    return error;
  }
  if (transmittedFrames_ != std::numeric_limits<std::uint32_t>::max()) {
    ++transmittedFrames_;
  }
  pendingTransmission_ = transmitter_.latestTransmitReceipt();
  if (pendingTransmission_ && !pendingTransmission_->tracked) {
    pendingTransmission_.reset();
  }
  return {};
}

std::error_code StationManagementSession::notifyTransmissionStatus(
    std::uint8_t packetIdentifier, std::uint64_t sequence, bool succeeded) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!pendingTransmission_) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (packetIdentifier != pendingTransmission_->packetIdentifier) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (sequence <= pendingTransmission_->baselineSequence) {
    return std::make_error_code(std::errc::resource_unavailable_try_again);
  }

  pendingTransmission_.reset();
  if (succeeded) {
    return {};
  }
  if (const auto error = transmitter_.completeManagementExchange()) {
    return error;
  }
  if (txStatusFailures_ != std::numeric_limits<std::uint32_t>::max()) {
    ++txStatusFailures_;
  }
  return apply(stateMachine_.onTimeout());
}

std::error_code StationManagementSession::transmitAuxiliaryManagementFrame(
    StationManagementFrameKind kind, std::span<const std::byte> frame) {
  if (shuttingDown_) {
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!hasTarget_ ||
      stateMachine_.phase() != StationManagementPhase::associated) {
    return std::make_error_code(std::errc::not_connected);
  }
  if (kind != StationManagementFrameKind::blockAckAction || frame.empty()) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  return transmitter_.transmitManagementFrame(target_.channel, kind, frame);
}

std::error_code StationManagementSession::transitionError(
    const StationManagementTransition &transition) noexcept {
  switch (transition.outcome) {
  case StationManagementOutcome::failed:
    return std::make_error_code(std::errc::protocol_error);
  case StationManagementOutcome::invalidTransition:
    return std::make_error_code(std::errc::operation_not_permitted);
  case StationManagementOutcome::rejectedFrame:
    return std::make_error_code(std::errc::bad_message);
  default:
    return {};
  }
}

bool StationManagementSession::isActivePhase(
    StationManagementPhase phase) noexcept {
  return phase == StationManagementPhase::probing ||
         phase == StationManagementPhase::authenticating ||
         phase == StationManagementPhase::associating ||
         phase == StationManagementPhase::associated ||
         phase == StationManagementPhase::disconnecting;
}

} // namespace alfa
