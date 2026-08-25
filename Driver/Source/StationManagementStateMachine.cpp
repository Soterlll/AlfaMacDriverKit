#include "StationManagementStateMachine.hpp"

#include <algorithm>
#include <utility>

namespace alfa {
namespace {

constexpr std::uint8_t kMaximumAttemptsPerPhase = 8;

StationManagementTransition invalidTransition() {
  return {
      .outcome = StationManagementOutcome::invalidTransition,
  };
}

StationManagementTransition ignoredFrame() {
  return {
      .outcome = StationManagementOutcome::ignoredFrame,
  };
}

StationManagementTransition rejectedFrame() {
  return {
      .outcome = StationManagementOutcome::rejectedFrame,
      .failure = StationManagementFailure::responseMalformed,
  };
}

} // namespace

StationManagementTransition
StationManagementStateMachine::begin(StationManagementTarget target,
                                     StationManagementRetryLimits retryLimits) {
  if (phase_ != StationManagementPhase::idle) {
    return invalidTransition();
  }

  const StationAssociationRequest associationRequest{
      .stationAddress = target.stationAddress,
      .bssid = target.bssid,
      .channel = target.channel,
      .ssid = target.ssid,
      .supportedRates = target.supportedRates,
      .extendedSupportedRates = target.extendedSupportedRates,
      .rsnInformation = target.rsnInformation,
      .capabilityInformation = target.capabilityInformation,
      .listenInterval = target.listenInterval,
      .sequenceNumber = 0,
      .qosEnabled = target.qosEnabled,
      .htSupported = target.htSupported,
      .vhtSupported = target.vhtSupported,
      .heSupported = target.heSupported,
  };
  if (!validRetryLimits(retryLimits) ||
      !StationManagementFrameBuilder::probeRequest(
          target.stationAddress, target.ssid, target.supportedRates, 0) ||
      !StationManagementFrameBuilder::openAuthenticationRequest(
          target.stationAddress, target.bssid, 0) ||
      !StationManagementFrameBuilder::associationRequest(associationRequest)) {
    phase_ = StationManagementPhase::failed;
    return {
        .outcome = StationManagementOutcome::failed,
        .failure = StationManagementFailure::invalidConfiguration,
    };
  }

  target_ = std::move(target);
  retryLimits_ = retryLimits;
  associationIdentifier_ = 0;
  disconnectReason_ = 0;
  clearAttempt();

  if (target_->activeProbeRequired) {
    phase_ = StationManagementPhase::probing;
    return transmitProbeRequest();
  }
  phase_ = StationManagementPhase::authenticating;
  return transmitAuthenticationRequest();
}

StationManagementTransition
StationManagementStateMachine::confirmTargetObservation(
    const MacAddress &bssid) {
  if (phase_ != StationManagementPhase::probing || !target_) {
    return invalidTransition();
  }
  if (!addressesEqual(bssid, target_->bssid)) {
    return ignoredFrame();
  }

  phase_ = StationManagementPhase::authenticating;
  clearAttempt();
  return transmitAuthenticationRequest();
}

StationManagementTransition
StationManagementStateMachine::handleFrame(std::span<const std::byte> frame) {
  if (!target_ || phase_ == StationManagementPhase::idle ||
      phase_ == StationManagementPhase::failed ||
      phase_ == StationManagementPhase::recoveryRequired) {
    return invalidTransition();
  }

  const auto disconnect = StationManagementFrameParser::parseDisconnect(
      frame, target_->stationAddress, target_->bssid);
  if (disconnect.disposition == StationManagementParseDisposition::malformed) {
    return rejectedFrame();
  }
  if (disconnect.disposition == StationManagementParseDisposition::complete) {
    const auto reasonCode = disconnect.event.reasonCode;
    if (phase_ == StationManagementPhase::disconnecting) {
      reset();
      return {
          .outcome = StationManagementOutcome::disconnected,
          .reasonCode = reasonCode,
      };
    }
    phase_ = StationManagementPhase::recoveryRequired;
    associationIdentifier_ = 0;
    clearAttempt();
    return {
        .outcome = StationManagementOutcome::failed,
        .failure = StationManagementFailure::remoteDisconnect,
        .reasonCode = reasonCode,
    };
  }

  if (phase_ == StationManagementPhase::authenticating) {
    const auto authentication =
        StationManagementFrameParser::parseOpenAuthenticationResponse(
            frame, target_->stationAddress, target_->bssid);
    if (authentication.disposition ==
        StationManagementParseDisposition::ignored) {
      return ignoredFrame();
    }
    if (authentication.disposition ==
        StationManagementParseDisposition::malformed) {
      return rejectedFrame();
    }
    if (authentication.response.statusCode != 0) {
      return fail(StationManagementFailure::authenticationRejected,
                  authentication.response.statusCode);
    }

    phase_ = StationManagementPhase::associating;
    clearAttempt();
    return transmitAssociationRequest();
  }

  if (phase_ == StationManagementPhase::associating) {
    const auto association =
        StationManagementFrameParser::parseAssociationResponse(
            frame, target_->stationAddress, target_->bssid);
    if (association.disposition == StationManagementParseDisposition::ignored) {
      return ignoredFrame();
    }
    if (association.disposition ==
        StationManagementParseDisposition::malformed) {
      return rejectedFrame();
    }
    if (association.response.statusCode != 0) {
      return fail(StationManagementFailure::associationRejected,
                  association.response.statusCode);
    }

    phase_ = StationManagementPhase::associated;
    associationIdentifier_ = association.response.associationIdentifier;
    clearAttempt();
    return {
        .outcome = StationManagementOutcome::associationSucceeded,
        .associationIdentifier = associationIdentifier_,
    };
  }

  return ignoredFrame();
}

StationManagementTransition StationManagementStateMachine::onTimeout() {
  if (!target_) {
    return invalidTransition();
  }

  switch (phase_) {
  case StationManagementPhase::probing:
    if (currentAttempt_ >= retryLimits_.probeAttempts) {
      return fail(StationManagementFailure::attemptLimitReached);
    }
    return transmitProbeRequest();
  case StationManagementPhase::authenticating:
    if (currentAttempt_ >= retryLimits_.authenticationAttempts) {
      return fail(StationManagementFailure::attemptLimitReached);
    }
    return transmitAuthenticationRequest();
  case StationManagementPhase::associating:
    if (currentAttempt_ >= retryLimits_.associationAttempts) {
      return fail(StationManagementFailure::attemptLimitReached);
    }
    return transmitAssociationRequest();
  case StationManagementPhase::disconnecting:
    if (currentAttempt_ >= retryLimits_.disconnectAttempts) {
      const auto reasonCode = disconnectReason_;
      reset();
      return {
          .outcome = StationManagementOutcome::disconnected,
          .reasonCode = reasonCode,
      };
    }
    return transmitDisassociation(disconnectReason_);
  default:
    return invalidTransition();
  }
}

StationManagementTransition
StationManagementStateMachine::requestDisconnect(std::uint16_t reasonCode) {
  if (phase_ == StationManagementPhase::idle) {
    return {
        .outcome = StationManagementOutcome::disconnected,
    };
  }
  if (phase_ == StationManagementPhase::probing ||
      phase_ == StationManagementPhase::authenticating ||
      phase_ == StationManagementPhase::associating ||
      phase_ == StationManagementPhase::failed ||
      phase_ == StationManagementPhase::recoveryRequired) {
    reset();
    return {
        .outcome = StationManagementOutcome::disconnected,
        .reasonCode = reasonCode,
    };
  }
  if (phase_ != StationManagementPhase::associated || !target_ ||
      reasonCode == 0) {
    return invalidTransition();
  }

  phase_ = StationManagementPhase::disconnecting;
  disconnectReason_ = reasonCode;
  associationIdentifier_ = 0;
  clearAttempt();
  return transmitDisassociation(reasonCode);
}

StationManagementTransition
StationManagementStateMachine::completeDisconnect() {
  if (phase_ != StationManagementPhase::disconnecting) {
    return invalidTransition();
  }
  const auto reasonCode = disconnectReason_;
  reset();
  return {
      .outcome = StationManagementOutcome::disconnected,
      .reasonCode = reasonCode,
  };
}

StationManagementTransition StationManagementStateMachine::notifyBeaconLoss() {
  if (phase_ != StationManagementPhase::associated) {
    return invalidTransition();
  }
  phase_ = StationManagementPhase::recoveryRequired;
  associationIdentifier_ = 0;
  clearAttempt();
  return {
      .outcome = StationManagementOutcome::failed,
      .failure = StationManagementFailure::beaconLost,
  };
}

StationManagementTransition
StationManagementStateMachine::notifyTransportFailure() {
  if (phase_ == StationManagementPhase::idle ||
      phase_ == StationManagementPhase::failed ||
      phase_ == StationManagementPhase::recoveryRequired) {
    return invalidTransition();
  }
  return fail(StationManagementFailure::transportFailure);
}

StationManagementTransition StationManagementStateMachine::cancel() {
  if (phase_ == StationManagementPhase::idle) {
    return {
        .outcome = StationManagementOutcome::noAction,
    };
  }
  reset();
  return {
      .outcome = StationManagementOutcome::canceled,
  };
}

void StationManagementStateMachine::reset() noexcept {
  target_.reset();
  retryLimits_ = {};
  phase_ = StationManagementPhase::idle;
  sequenceNumber_ = 0;
  associationIdentifier_ = 0;
  disconnectReason_ = 0;
  clearAttempt();
}

StationManagementPhase StationManagementStateMachine::phase() const noexcept {
  return phase_;
}

StationConnectionState
StationManagementStateMachine::connectionState() const noexcept {
  switch (phase_) {
  case StationManagementPhase::idle:
    return StationConnectionState::idle;
  case StationManagementPhase::probing:
    return StationConnectionState::scanning;
  case StationManagementPhase::authenticating:
    return StationConnectionState::authenticating;
  case StationManagementPhase::associating:
    return StationConnectionState::associating;
  case StationManagementPhase::associated:
    return StationConnectionState::performingWPA2Handshake;
  case StationManagementPhase::disconnecting:
    return StationConnectionState::disconnecting;
  case StationManagementPhase::failed:
    return StationConnectionState::failed;
  case StationManagementPhase::recoveryRequired:
    return StationConnectionState::recoveryRequired;
  }
  return StationConnectionState::failed;
}

std::uint16_t
StationManagementStateMachine::associationIdentifier() const noexcept {
  return associationIdentifier_;
}

std::uint8_t StationManagementStateMachine::currentAttempt() const noexcept {
  return currentAttempt_;
}

bool StationManagementStateMachine::validRetryLimits(
    const StationManagementRetryLimits &retryLimits) noexcept {
  const auto valid = [](std::uint8_t value) {
    return value > 0 && value <= kMaximumAttemptsPerPhase;
  };
  return valid(retryLimits.probeAttempts) &&
         valid(retryLimits.authenticationAttempts) &&
         valid(retryLimits.associationAttempts) &&
         valid(retryLimits.disconnectAttempts);
}

bool StationManagementStateMachine::addressesEqual(
    const MacAddress &left, const MacAddress &right) noexcept {
  return left.bytes == right.bytes;
}

StationManagementTransition
StationManagementStateMachine::transmitProbeRequest() {
  if (!target_) {
    return fail(StationManagementFailure::frameConstructionFailed);
  }
  auto frame = StationManagementFrameBuilder::probeRequest(
      target_->stationAddress, target_->ssid, target_->supportedRates,
      nextSequenceNumber());
  if (!frame) {
    return fail(StationManagementFailure::frameConstructionFailed);
  }
  ++currentAttempt_;
  return {
      .outcome = StationManagementOutcome::transmitFrame,
      .frameKind = StationManagementFrameKind::probeRequest,
      .frame = std::move(*frame),
  };
}

StationManagementTransition
StationManagementStateMachine::transmitAuthenticationRequest() {
  if (!target_) {
    return fail(StationManagementFailure::frameConstructionFailed);
  }
  auto frame = StationManagementFrameBuilder::openAuthenticationRequest(
      target_->stationAddress, target_->bssid, nextSequenceNumber());
  if (!frame) {
    return fail(StationManagementFailure::frameConstructionFailed);
  }
  ++currentAttempt_;
  return {
      .outcome = StationManagementOutcome::transmitFrame,
      .frameKind = StationManagementFrameKind::authenticationRequest,
      .frame = std::move(*frame),
  };
}

StationManagementTransition
StationManagementStateMachine::transmitAssociationRequest() {
  if (!target_) {
    return fail(StationManagementFailure::frameConstructionFailed);
  }
  const StationAssociationRequest request{
      .stationAddress = target_->stationAddress,
      .bssid = target_->bssid,
      .channel = target_->channel,
      .ssid = target_->ssid,
      .supportedRates = target_->supportedRates,
      .extendedSupportedRates = target_->extendedSupportedRates,
      .rsnInformation = target_->rsnInformation,
      .capabilityInformation = target_->capabilityInformation,
      .listenInterval = target_->listenInterval,
      .sequenceNumber = nextSequenceNumber(),
      .qosEnabled = target_->qosEnabled,
      .htSupported = target_->htSupported,
      .vhtSupported = target_->vhtSupported,
      .heSupported = target_->heSupported,
  };
  auto frame = StationManagementFrameBuilder::associationRequest(request);
  if (!frame) {
    return fail(StationManagementFailure::frameConstructionFailed);
  }
  ++currentAttempt_;
  return {
      .outcome = StationManagementOutcome::transmitFrame,
      .frameKind = StationManagementFrameKind::associationRequest,
      .frame = std::move(*frame),
  };
}

StationManagementTransition
StationManagementStateMachine::transmitDisassociation(
    std::uint16_t reasonCode) {
  if (!target_) {
    return fail(StationManagementFailure::frameConstructionFailed);
  }
  auto frame = StationManagementFrameBuilder::disconnect(
      StationDisconnectKind::disassociation, target_->stationAddress,
      target_->bssid, reasonCode, nextSequenceNumber());
  if (!frame) {
    return fail(StationManagementFailure::frameConstructionFailed);
  }
  ++currentAttempt_;
  return {
      .outcome = StationManagementOutcome::transmitFrame,
      .frameKind = StationManagementFrameKind::disassociation,
      .frame = std::move(*frame),
      .reasonCode = reasonCode,
  };
}

StationManagementTransition
StationManagementStateMachine::fail(StationManagementFailure failure,
                                    std::uint16_t statusCode,
                                    std::uint16_t reasonCode) {
  phase_ = StationManagementPhase::failed;
  associationIdentifier_ = 0;
  clearAttempt();
  return {
      .outcome = StationManagementOutcome::failed,
      .failure = failure,
      .statusCode = statusCode,
      .reasonCode = reasonCode,
  };
}

std::uint16_t StationManagementStateMachine::nextSequenceNumber() noexcept {
  const auto current = sequenceNumber_;
  sequenceNumber_ = static_cast<std::uint16_t>((sequenceNumber_ + 1) & 0x0fffU);
  return current;
}

void StationManagementStateMachine::clearAttempt() noexcept {
  currentAttempt_ = 0;
}

} // namespace alfa
