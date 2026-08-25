#include "Mt7921StationDataPath.hpp"

#include "Mt7921StationFirmwareProtocol.hpp"

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

namespace alfa {
namespace {

bool validUnicast(const MacAddress &address) noexcept {
  bool nonzero = false;
  for (const auto byte : address.bytes) {
    nonzero = nonzero || byte != 0;
  }
  return nonzero && (address.bytes[0] & 1U) == 0;
}

std::error_code dataPlaneError(StationDataPlaneError error) noexcept {
  switch (error) {
  case StationDataPlaneError::none:
    return {};
  case StationDataPlaneError::frameTooLarge:
    return std::make_error_code(std::errc::message_size);
  case StationDataPlaneError::protectedFrameNotDecrypted:
    return std::make_error_code(std::errc::permission_denied);
  default:
    return std::make_error_code(std::errc::bad_message);
  }
}

Mt7921StationReceiveFailure
receiveFailure(StationDataPlaneError error) noexcept {
  switch (error) {
  case StationDataPlaneError::none:
    return Mt7921StationReceiveFailure::none;
  case StationDataPlaneError::frameTooShort:
    return Mt7921StationReceiveFailure::frameTooShort;
  case StationDataPlaneError::frameTooLarge:
    return Mt7921StationReceiveFailure::frameTooLarge;
  case StationDataPlaneError::invalidEtherType:
    return Mt7921StationReceiveFailure::invalidEtherType;
  case StationDataPlaneError::invalidSource:
    return Mt7921StationReceiveFailure::invalidSource;
  case StationDataPlaneError::invalidDestination:
    return Mt7921StationReceiveFailure::invalidDestination;
  case StationDataPlaneError::unsupportedFrame:
    return Mt7921StationReceiveFailure::unsupportedFrame;
  case StationDataPlaneError::wrongDistributionDirection:
    return Mt7921StationReceiveFailure::wrongDistributionDirection;
  case StationDataPlaneError::wrongBssid:
    return Mt7921StationReceiveFailure::wrongBssid;
  case StationDataPlaneError::protectedFrameNotDecrypted:
    return Mt7921StationReceiveFailure::protectedFrameNotDecrypted;
  case StationDataPlaneError::fragmentedFrame:
    return Mt7921StationReceiveFailure::fragmentedFrame;
  case StationDataPlaneError::aggregatedFrame:
    return Mt7921StationReceiveFailure::aggregatedFrame;
  case StationDataPlaneError::invalidLlcSnap:
    return Mt7921StationReceiveFailure::invalidLlcSnap;
  }
  return Mt7921StationReceiveFailure::none;
}

bool matches(std::span<const std::byte> frame, std::size_t offset,
             const MacAddress &address) noexcept {
  if (offset > frame.size() || frame.size() - offset < address.bytes.size()) {
    return false;
  }
  for (std::size_t index = 0; index < address.bytes.size(); ++index) {
    if (std::to_integer<std::uint8_t>(frame[offset + index]) !=
        address.bytes[index]) {
      return false;
    }
  }
  return true;
}

bool isCandidateDownlink(std::span<const std::byte> frame,
                         const StationDataPlaneTarget &target) noexcept {
  if (frame.size() < 22) {
    return false;
  }
  const std::uint16_t control =
      std::to_integer<std::uint16_t>(frame[0]) |
      (std::to_integer<std::uint16_t>(frame[1]) << 8U);
  const bool dataFrame = ((control >> 2U) & 0x03U) == 2;
  const bool downlink = (control & 0x0300U) == 0x0200U;
  const bool destinationMatches =
      matches(frame, 4, target.stationAddress) ||
      (std::to_integer<std::uint8_t>(frame[4]) & 1U) != 0;
  return dataFrame && downlink && destinationMatches &&
         matches(frame, 10, target.bssid);
}

std::optional<std::uint64_t>
receiveSequenceCounter(std::span<const std::byte> bytes) noexcept {
  if (bytes.size() != 8 || bytes[6] != std::byte{0} ||
      bytes[7] != std::byte{0}) {
    return std::nullopt;
  }
  std::uint64_t value = 0;
  for (std::size_t index = 0; index < 6; ++index) {
    value |= std::to_integer<std::uint64_t>(bytes[index]) << (index * 8U);
  }
  return value;
}

std::uint8_t receiveQueue(std::span<const std::byte> frame) noexcept {
  if (frame.size() < 26) {
    return 0;
  }
  const std::uint16_t control =
      std::to_integer<std::uint16_t>(frame[0]) |
      (std::to_integer<std::uint16_t>(frame[1]) << 8U);
  const std::uint8_t subtype =
      static_cast<std::uint8_t>((control >> 4U) & 0x0fU);
  return (subtype & 0x08U) != 0
             ? std::to_integer<std::uint8_t>(frame[24]) & 0x0fU
             : 0;
}

bool isQosDataFrame(std::span<const std::byte> frame) noexcept {
  if (frame.size() < 26) {
    return false;
  }
  const std::uint16_t control =
      std::to_integer<std::uint16_t>(frame[0]) |
      (std::to_integer<std::uint16_t>(frame[1]) << 8U);
  const bool dataFrame = ((control >> 2U) & 0x03U) == 2;
  const std::uint8_t subtype =
      static_cast<std::uint8_t>((control >> 4U) & 0x0fU);
  return dataFrame && (subtype & 0x08U) != 0;
}

struct ReceiveBlockAckRequest {
  std::uint16_t startingSequenceNumber{};
  std::uint8_t trafficIdentifier{};
};

std::optional<ReceiveBlockAckRequest>
receiveBlockAckRequest(std::span<const std::byte> frame,
                       const StationDataPlaneTarget &target) noexcept {
  if (frame.size() < 20) {
    return std::nullopt;
  }
  const std::uint16_t frameControl =
      std::to_integer<std::uint16_t>(frame[0]) |
      (std::to_integer<std::uint16_t>(frame[1]) << 8U);
  const bool controlFrame = ((frameControl >> 2U) & 0x03U) == 1;
  const std::uint8_t subtype =
      static_cast<std::uint8_t>((frameControl >> 4U) & 0x0fU);
  if (!controlFrame || subtype != 8 ||
      !matches(frame, 4, target.stationAddress) ||
      !matches(frame, 10, target.bssid)) {
    return std::nullopt;
  }
  const std::uint16_t control =
      std::to_integer<std::uint16_t>(frame[16]) |
      (std::to_integer<std::uint16_t>(frame[17]) << 8U);
  const std::uint16_t startingSequenceControl =
      std::to_integer<std::uint16_t>(frame[18]) |
      (std::to_integer<std::uint16_t>(frame[19]) << 8U);
  const bool multiTid = (control & (1U << 1U)) != 0;
  const std::uint8_t trafficIdentifier =
      static_cast<std::uint8_t>((control >> 12U) & 0x0fU);
  if (multiTid || trafficIdentifier > 7 ||
      (startingSequenceControl & 0x000fU) != 0) {
    return std::nullopt;
  }
  return ReceiveBlockAckRequest{
      .startingSequenceNumber =
          static_cast<std::uint16_t>(startingSequenceControl >> 4U),
      .trafficIdentifier = trafficIdentifier,
  };
}

std::optional<std::uint16_t>
receiveSequenceNumber(std::span<const std::byte> frame) noexcept {
  if (frame.size() < 24) {
    return std::nullopt;
  }
  const std::uint16_t sequenceControl =
      std::to_integer<std::uint16_t>(frame[22]) |
      (std::to_integer<std::uint16_t>(frame[23]) << 8U);
  return sequenceControl >> 4U;
}

bool isQosAmsdu(std::span<const std::byte> frame) noexcept {
  if (frame.size() < 26) {
    return false;
  }
  const std::uint16_t control =
      std::to_integer<std::uint16_t>(frame[0]) |
      (std::to_integer<std::uint16_t>(frame[1]) << 8U);
  const std::uint8_t subtype =
      static_cast<std::uint8_t>((control >> 4U) & 0x0fU);
  return (subtype & 0x08U) != 0 &&
         (std::to_integer<std::uint8_t>(frame[24]) & 0x80U) != 0;
}

} // namespace

Mt7921StationDataPath::OwnedReceiveFrame::OwnedReceiveFrame(
    const Mt7921RxFrameView &frame)
    : bytes(frame.bytes.begin(), frame.bytes.end()), metadata(frame) {
  metadata.bytes = {};
}

Mt7921RxFrameView
Mt7921StationDataPath::OwnedReceiveFrame::view() const noexcept {
  auto output = metadata;
  output.bytes = bytes;
  return output;
}

Mt7921StationDataPath::Mt7921StationDataPath(
    Mt7921DataPacketSink &wirelessSink,
    StationEthernetFrameSink &ethernetSink) noexcept
    : wirelessSink_(wirelessSink), ethernetSink_(ethernetSink) {}

std::error_code Mt7921StationDataPath::configure(
    Mt7921StationDataPathConfiguration configuration) {
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (configured_) {
    unlock();
    return std::make_error_code(std::errc::operation_in_progress);
  }
  if (!validUnicast(configuration.target.stationAddress) ||
      !validUnicast(configuration.target.bssid) ||
      configuration.target.stationAddress.bytes ==
          configuration.target.bssid.bytes ||
      !isManagedStationChannel(configuration.channel) ||
      configuration.peerWcid ==
          Mt7921StationResourceLayout::kGlobalManagementWcid ||
      configuration.peerWcid > Mt7921StationResourceLayout::kMaximumPeerWcid) {
    unlock();
    return std::make_error_code(std::errc::invalid_argument);
  }
  configuration_ = std::move(configuration);
  sequenceCounter_.reset();
  packetIdentifier_ = 3;
  dataFramesSinceTxStatus_ = 0;
  encryptionEnabled_ = false;
  portSecured_ = false;
  transmitBlockAckEnabled_ = false;
  transmitAmsduEnabled_ = false;
  pairwisePacketNumbers_.fill(0);
  for (auto &counters : groupPacketNumbers_) {
    counters.fill(0);
  }
  clearReceiveReorder();
  resetReceiveAmsdu();
  groupKeyIndex_ = 0;
  replayProtectionConfigured_ = false;
  configured_ = true;
  unlock();
  return {};
}

void Mt7921StationDataPath::attachEapolSink(
    StationEthernetFrameSink *sink) noexcept {
  lock();
  if (!shuttingDown_) {
    eapolSink_ = sink;
  }
  unlock();
}

std::error_code Mt7921StationDataPath::configureReplayProtection(
    std::uint8_t groupKeyIndex,
    std::span<const std::byte> groupReceiveSequenceCounter) {
  const auto counter = receiveSequenceCounter(groupReceiveSequenceCounter);
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!configured_ || encryptionEnabled_ || replayProtectionConfigured_) {
    unlock();
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (groupKeyIndex > 3 || !counter.has_value()) {
    unlock();
    return std::make_error_code(std::errc::invalid_argument);
  }
  pairwisePacketNumbers_.fill(0);
  for (auto &counters : groupPacketNumbers_) {
    counters.fill(0);
  }
  groupPacketNumbers_[groupKeyIndex].fill(*counter);
  resetReceiveAmsdu();
  groupKeyIndex_ = groupKeyIndex;
  replayProtectionConfigured_ = true;
  unlock();
  return {};
}

std::error_code Mt7921StationDataPath::replaceGroupReplayCounter(
    std::uint8_t groupKeyIndex,
    std::span<const std::byte> groupReceiveSequenceCounter) {
  const auto counter = receiveSequenceCounter(groupReceiveSequenceCounter);
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!configured_ || !encryptionEnabled_ || !replayProtectionConfigured_) {
    unlock();
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (groupKeyIndex > 3 || !counter.has_value()) {
    unlock();
    return std::make_error_code(std::errc::invalid_argument);
  }
  groupPacketNumbers_[groupKeyIndex].fill(*counter);
  resetReceiveAmsdu();
  groupKeyIndex_ = groupKeyIndex;
  unlock();
  return {};
}

std::error_code Mt7921StationDataPath::setEncryptionEnabled(bool enabled) {
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!configured_ || (enabled && !replayProtectionConfigured_)) {
    unlock();
    return std::make_error_code(std::errc::not_connected);
  }
  if (!enabled && portSecured_) {
    unlock();
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  encryptionEnabled_ = enabled;
  if (!enabled) {
    pairwisePacketNumbers_.fill(0);
    for (auto &counters : groupPacketNumbers_) {
      counters.fill(0);
    }
    clearReceiveReorder();
    resetReceiveAmsdu();
    groupKeyIndex_ = 0;
    replayProtectionConfigured_ = false;
  }
  unlock();
  return {};
}

std::error_code Mt7921StationDataPath::setPortSecured(bool secured) {
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!configured_) {
    unlock();
    return std::make_error_code(std::errc::not_connected);
  }
  if (secured && !encryptionEnabled_) {
    unlock();
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  portSecured_ = secured;
  if (!secured) {
    transmitBlockAckEnabled_ = false;
    transmitAmsduEnabled_ = false;
  }
  unlock();
  return {};
}

std::error_code Mt7921StationDataPath::setTransmitBlockAckEnabled(bool enabled,
                                                                  bool amsdu) {
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!configured_ ||
      (enabled && (!portSecured_ || !configuration_.qosEnabled))) {
    unlock();
    return std::make_error_code(enabled ? std::errc::operation_not_permitted
                                        : std::errc::not_connected);
  }
  if (!enabled && amsdu) {
    unlock();
    return std::make_error_code(std::errc::invalid_argument);
  }
  transmitBlockAckEnabled_ = enabled;
  transmitAmsduEnabled_ = enabled && amsdu;
  unlock();
  return {};
}

std::error_code Mt7921StationDataPath::configureReceiveBlockAck(
    std::uint8_t trafficIdentifier, std::uint16_t startingSequenceNumber,
    std::uint16_t windowSize, bool enabled) {
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!configured_) {
    unlock();
    return std::make_error_code(std::errc::not_connected);
  }
  if (trafficIdentifier >= receiveReorderSessions_.size() ||
      startingSequenceNumber > kSequenceNumberMask ||
      (enabled && (!configuration_.qosEnabled || windowSize == 0 ||
                   windowSize > kMaximumReceiveBlockAckWindowSize))) {
    unlock();
    return std::make_error_code(std::errc::invalid_argument);
  }

  auto &session = receiveReorderSessions_[trafficIdentifier];
  clearReorderSession(session);
  if (enabled) {
    session.headSequenceNumber = startingSequenceNumber;
    session.windowSize = windowSize;
    session.enabled = true;
  }
  unlock();
  return {};
}

std::error_code Mt7921StationDataPath::transmitEthernetFrame(
    std::span<const std::byte> ethernetFrame) {
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!configured_) {
    unlock();
    return std::make_error_code(std::errc::not_connected);
  }
  const bool eapol = isEapol(ethernetFrame);
  if (!portSecured_ && !eapol) {
    increment(rejectedTransmitFrames_);
    unlock();
    return std::make_error_code(std::errc::permission_denied);
  }

  const auto configuration = configuration_;
  const auto sequence = sequenceCounter_.next();
  bool requestTxStatus = eapol;
  if (!eapol && ++dataFramesSinceTxStatus_ >= kTxStatusRequestIntervalFrames) {
    dataFramesSinceTxStatus_ = 0;
    requestTxStatus = true;
  }
  std::uint8_t packetIdentifier = 1;
  if (requestTxStatus) {
    packetIdentifier = packetIdentifier_;
    packetIdentifier_ = packetIdentifier_ == 127
                            ? 3
                            : static_cast<std::uint8_t>(packetIdentifier_ + 1U);
  }
  const bool encryptionEnabled = encryptionEnabled_;
  const bool transmitBlockAckEnabled = transmitBlockAckEnabled_;
  const bool transmitAmsduEnabled = transmitAmsduEnabled_;
  unlock();

  const auto wireless = StationDataPlane::ethernetToWireless(
      ethernetFrame, configuration.target, sequence, encryptionEnabled,
      configuration.qosEnabled);
  if (!wireless) {
    increment(rejectedTransmitFrames_);
    return dataPlaneError(wireless.error);
  }

  Mt7921InjectionOptions options;
  options.channel = configuration.channel;
  options.rate = {Mt7921TxPhyMode::ofdm, 11, 1};
  options.packetIdentifier = requestTxStatus ? packetIdentifier : 1;
  options.wirelessClientIndex = configuration.peerWcid;
  options.requestAcknowledgement = true;
  options.requestTxStatus = requestTxStatus;
  options.retryLimit = 15;
  options.preserveSequenceNumber = false;
  options.hardwareEncryption = encryptionEnabled;
  options.hardwareAmsdu = transmitBlockAckEnabled && transmitAmsduEnabled;
  options.fixedRate = eapol;
  options.disableBlockAcknowledgement = eapol || !transmitBlockAckEnabled;
  const auto encoded = Mt7921TxwiEncoder::encode(wireless.frame, options);
  if (!encoded) {
    increment(rejectedTransmitFrames_);
    return std::make_error_code(std::errc::invalid_argument);
  }
  const auto error =
      eapol ? wirelessSink_.sendControl(encoded.queue, encoded.usbPacket)
            : wirelessSink_.send(encoded.queue, encoded.usbPacket);
  if (!error) {
    increment(transmittedEthernetFrames_);
  } else {
    increment(rejectedTransmitFrames_);
  }
  return error;
}

std::error_code
Mt7921StationDataPath::receiveWirelessFrame(const Mt7921RxFrameView &frame) {
  lockReceive();
  const auto error = receiveWirelessFrameSerialized(frame);
  unlockReceive();
  return error;
}

std::error_code
Mt7921StationDataPath::receiveReorderTimeout(std::uint64_t nowMicroseconds) {
  lockReceive();
  std::vector<OwnedReceiveFrame> readyFrames;
  lock();
  if (shuttingDown_ || !configured_) {
    unlock();
    unlockReceive();
    return {};
  }
  for (auto &session : receiveReorderSessions_) {
    if (session.enabled) {
      releaseTimedOutReorderFrames(session, nowMicroseconds, readyFrames);
    }
  }
  unlock();

  std::error_code firstError;
  for (const auto &owned : readyFrames) {
    if (const auto error = processOrderedWirelessFrame(owned.view());
        !firstError && error) {
      firstError = error;
    }
  }
  unlockReceive();
  return firstError;
}

std::optional<std::uint64_t>
Mt7921StationDataPath::nextReceiveReorderDeadlineMicroseconds() const noexcept {
  lock();
  std::optional<std::uint64_t> deadline;
  if (!shuttingDown_ && configured_) {
    for (const auto &session : receiveReorderSessions_) {
      if (!session.enabled) {
        continue;
      }
      for (std::uint16_t offset = 0; offset < session.windowSize; ++offset) {
        const std::uint16_t sequenceNumber = static_cast<std::uint16_t>(
            (session.headSequenceNumber + offset) & kSequenceNumberMask);
        const auto &entry =
            session.entries[sequenceNumber % session.entries.size()];
        if (!entry.occupied || entry.sequenceNumber != sequenceNumber ||
            entry.firstTimestampMicroseconds == 0) {
          continue;
        }
        const std::uint64_t candidate =
            entry.firstTimestampMicroseconds >
                    std::numeric_limits<std::uint64_t>::max() -
                        kReceiveReorderTimeoutMicroseconds
                ? std::numeric_limits<std::uint64_t>::max()
                : entry.firstTimestampMicroseconds +
                      kReceiveReorderTimeoutMicroseconds;
        if (!deadline.has_value() || candidate < *deadline) {
          deadline = candidate;
        }
        break;
      }
    }
  }
  unlock();
  return deadline;
}

std::error_code Mt7921StationDataPath::receiveWirelessFrameSerialized(
    const Mt7921RxFrameView &frame) {
  lock();
  if (shuttingDown_) {
    lastReceiveFailure_.store(Mt7921StationReceiveFailure::shuttingDown,
                              std::memory_order_release);
    lastReceiveWasCandidate_.store(false, std::memory_order_release);
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!configured_) {
    lastReceiveFailure_.store(Mt7921StationReceiveFailure::notConfigured,
                              std::memory_order_release);
    lastReceiveWasCandidate_.store(false, std::memory_order_release);
    unlock();
    return std::make_error_code(std::errc::not_connected);
  }
  increment(receivedWirelessFrames_);
  const bool candidate =
      isCandidateDownlink(frame.bytes, configuration_.target);
  lastReceiveWasCandidate_.store(candidate, std::memory_order_release);
  unlock();

  std::vector<OwnedReceiveFrame> readyFrames;
  bool handled = false;
  const auto blockAckError =
      handleReceiveBlockAckRequest(frame, readyFrames, handled);
  if (handled) {
    std::error_code firstError = blockAckError;
    for (const auto &owned : readyFrames) {
      if (const auto error = processOrderedWirelessFrame(owned.view());
          !firstError && error) {
        firstError = error;
      }
    }
    return firstError;
  }

  const auto reorderError = reorderWirelessFrame(frame, readyFrames, handled);
  const auto reorderFailure =
      lastReceiveFailure_.load(std::memory_order_acquire);
  if (!handled) {
    return processOrderedWirelessFrame(frame);
  }

  std::error_code firstError = reorderError;
  for (const auto &owned : readyFrames) {
    if (const auto error = processOrderedWirelessFrame(owned.view());
        !firstError && error) {
      firstError = error;
    }
  }
  if (reorderError) {
    lastReceiveFailure_.store(reorderFailure, std::memory_order_release);
  }
  return firstError;
}

std::error_code Mt7921StationDataPath::handleReceiveBlockAckRequest(
    const Mt7921RxFrameView &frame, std::vector<OwnedReceiveFrame> &readyFrames,
    bool &handled) {
  handled = false;
  lock();
  if (shuttingDown_ || !configured_) {
    unlock();
    return {};
  }
  const auto request =
      receiveBlockAckRequest(frame.bytes, configuration_.target);
  if (!request.has_value() ||
      frame.wirelessClientIndex != configuration_.peerWcid) {
    unlock();
    return {};
  }
  handled = true;
  auto &session = receiveReorderSessions_[request->trafficIdentifier];
  if (!session.enabled) {
    unlock();
    return {};
  }
  const std::uint16_t distance = sequenceDistance(
      session.headSequenceNumber, request->startingSequenceNumber);
  if (distance < 0x0800U) {
    advanceReorderHead(session, request->startingSequenceNumber, readyFrames);
    drainReorderHead(session, readyFrames);
  }
  unlock();
  return {};
}

std::error_code Mt7921StationDataPath::processOrderedWirelessFrame(
    const Mt7921RxFrameView &frame) {
  lock();
  if (shuttingDown_) {
    lastReceiveFailure_.store(Mt7921StationReceiveFailure::shuttingDown,
                              std::memory_order_release);
    lastReceiveWasCandidate_.store(false, std::memory_order_release);
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }
  if (!configured_) {
    lastReceiveFailure_.store(Mt7921StationReceiveFailure::notConfigured,
                              std::memory_order_release);
    lastReceiveWasCandidate_.store(false, std::memory_order_release);
    unlock();
    return std::make_error_code(std::errc::not_connected);
  }
  const auto configuration = configuration_;
  const bool portSecured = portSecured_;
  auto *eapolSink = eapolSink_;
  const bool candidate = isCandidateDownlink(frame.bytes, configuration.target);
  const bool protectedFrame =
      frame.bytes.size() >= 2 &&
      (std::to_integer<std::uint16_t>(frame.bytes[1]) & 0x40U) != 0;
  lastReceiveWasCandidate_.store(candidate, std::memory_order_release);
  if (frame.amsduPosition == Mt7921RxAmsduPosition::none ||
      frame.amsduPosition == Mt7921RxAmsduPosition::first) {
    resetReceiveAmsdu();
  }
  // CM/CLM only mean that hardware decryption did not complete. Unprotected
  // frames such as the first EAPOL key message remain valid.
  if (frame.fcsError || frame.integrityError) {
    resetReceiveAmsdu();
    lastReceiveFailure_.store(frame.fcsError
                                  ? Mt7921StationReceiveFailure::fcsError
                                  : Mt7921StationReceiveFailure::integrityError,
                              std::memory_order_release);
    increment(rejectedReceiveFrames_);
    unlock();
    return std::make_error_code(std::errc::bad_message);
  }
  if (candidate && protectedFrame && encryptionEnabled_) {
    Mt7921StationReceiveFailure failure = Mt7921StationReceiveFailure::none;
    if (!frame.hardwareDecrypted) {
      failure = Mt7921StationReceiveFailure::protectedFrameNotDecrypted;
    } else if (frame.cipherMode != Mt7921UsbRxParser::kAesCcmpCipherMode) {
      failure = Mt7921StationReceiveFailure::unexpectedCipher;
    } else if (!replayProtectionConfigured_ ||
               !frame.packetNumber.has_value()) {
      failure = Mt7921StationReceiveFailure::missingPacketNumber;
    } else {
      const bool group =
          (std::to_integer<std::uint8_t>(frame.bytes[4]) & 1U) != 0;
      const auto sequenceNumber = receiveSequenceNumber(frame.bytes);
      if ((!group && frame.keyIndex != 0) ||
          (group && frame.keyIndex != groupKeyIndex_)) {
        failure = Mt7921StationReceiveFailure::wrongKeyIndex;
      } else if (frame.amsduPosition != Mt7921RxAmsduPosition::none &&
                 (!sequenceNumber.has_value() || !isQosAmsdu(frame.bytes))) {
        failure = Mt7921StationReceiveFailure::aggregatedFrame;
      } else {
        const std::uint8_t queue = receiveQueue(frame.bytes);
        auto &lastPacketNumber =
            group ? groupPacketNumbers_[groupKeyIndex_][queue]
                  : pairwisePacketNumbers_[queue];
        const bool continuation =
            frame.amsduPosition == Mt7921RxAmsduPosition::middle ||
            frame.amsduPosition == Mt7921RxAmsduPosition::last;
        if (continuation &&
            (!receiveAmsduActive_ ||
             *sequenceNumber != receiveAmsduSequenceNumber_ ||
             *frame.packetNumber != receiveAmsduPacketNumber_ ||
             frame.keyIndex != receiveAmsduKeyIndex_ ||
             queue != receiveAmsduQueue_ || group != receiveAmsduGroup_)) {
          failure = Mt7921StationReceiveFailure::aggregatedFrame;
        } else if (!continuation && *frame.packetNumber <= lastPacketNumber) {
          failure = Mt7921StationReceiveFailure::replayedFrame;
        } else if (!continuation) {
          lastPacketNumber = *frame.packetNumber;
          if (frame.amsduPosition == Mt7921RxAmsduPosition::first) {
            receiveAmsduActive_ = true;
            receiveAmsduPacketNumber_ = *frame.packetNumber;
            receiveAmsduSequenceNumber_ = *sequenceNumber;
            receiveAmsduKeyIndex_ = frame.keyIndex;
            receiveAmsduQueue_ = queue;
            receiveAmsduGroup_ = group;
          }
        }
        if (frame.amsduPosition == Mt7921RxAmsduPosition::last) {
          resetReceiveAmsdu();
        }
      }
    }
    if (failure != Mt7921StationReceiveFailure::none) {
      resetReceiveAmsdu();
      lastReceiveFailure_.store(failure, std::memory_order_release);
      increment(rejectedReceiveFrames_);
      unlock();
      return std::make_error_code(std::errc::permission_denied);
    }
  }
  unlock();
  const auto ethernet = StationDataPlane::wirelessToEthernetFrames(
      frame.bytes, configuration.target, frame.hardwareDecrypted,
      frame.amsduPosition != Mt7921RxAmsduPosition::none);
  if (!ethernet) {
    lock();
    resetReceiveAmsdu();
    unlock();
    lastReceiveFailure_.store(receiveFailure(ethernet.error),
                              std::memory_order_release);
    increment(rejectedReceiveFrames_);
    return dataPlaneError(ethernet.error);
  }
  for (const auto &ethernetFrame : ethernet.frames) {
    const bool eapol = isEapol(ethernetFrame);
    if (portSecured && !protectedFrame && !eapol) {
      lock();
      resetReceiveAmsdu();
      unlock();
      lastReceiveFailure_.store(
          Mt7921StationReceiveFailure::protectedFrameNotDecrypted,
          std::memory_order_release);
      increment(rejectedReceiveFrames_);
      return std::make_error_code(std::errc::permission_denied);
    }
    if (!eapol && !portSecured) {
      lock();
      resetReceiveAmsdu();
      unlock();
      lastReceiveFailure_.store(Mt7921StationReceiveFailure::portNotSecured,
                                std::memory_order_release);
      increment(rejectedReceiveFrames_);
      return std::make_error_code(std::errc::permission_denied);
    }
  }
  for (const auto &ethernetFrame : ethernet.frames) {
    const bool eapol = isEapol(ethernetFrame);
    StationEthernetFrameSink *sink =
        eapol && eapolSink != nullptr ? eapolSink : &ethernetSink_;
    if (const auto error = sink->receiveStationEthernetFrame(ethernetFrame)) {
      lock();
      resetReceiveAmsdu();
      unlock();
      lastReceiveFailure_.store(Mt7921StationReceiveFailure::sinkRejected,
                                std::memory_order_release);
      return error;
    }
    increment(deliveredEthernetFrames_);
  }
  lastReceiveFailure_.store(Mt7921StationReceiveFailure::none,
                            std::memory_order_release);
  return {};
}

std::error_code Mt7921StationDataPath::reorderWirelessFrame(
    const Mt7921RxFrameView &frame, std::vector<OwnedReceiveFrame> &readyFrames,
    bool &handled) {
  handled = false;
  if (frame.fcsError || frame.integrityError || !isQosDataFrame(frame.bytes)) {
    return {};
  }

  const std::uint8_t queue = receiveQueue(frame.bytes);
  const auto sequenceNumber = receiveSequenceNumber(frame.bytes);
  lock();
  if (shuttingDown_ || !configured_) {
    unlock();
    return {};
  }
  const bool candidate =
      isCandidateDownlink(frame.bytes, configuration_.target);
  const bool unicast =
      (std::to_integer<std::uint8_t>(frame.bytes[4]) & 1U) == 0;
  const bool protectedFrame =
      (std::to_integer<std::uint8_t>(frame.bytes[1]) & 0x40U) != 0;
  const bool validProtectedFrame =
      !protectedFrame || !encryptionEnabled_ ||
      (frame.hardwareDecrypted &&
       frame.cipherMode == Mt7921UsbRxParser::kAesCcmpCipherMode &&
       replayProtectionConfigured_ && frame.packetNumber.has_value() &&
       frame.keyIndex == 0);
  if (!candidate || queue >= receiveReorderSessions_.size() || !unicast ||
      !validProtectedFrame ||
      frame.wirelessClientIndex != configuration_.peerWcid ||
      !receiveReorderSessions_[queue].enabled) {
    unlock();
    return {};
  }
  handled = true;
  if (!sequenceNumber.has_value()) {
    lastReceiveFailure_.store(Mt7921StationReceiveFailure::frameTooShort,
                              std::memory_order_release);
    increment(rejectedReceiveFrames_);
    unlock();
    return std::make_error_code(std::errc::bad_message);
  }

  auto &session = receiveReorderSessions_[queue];
  const std::uint64_t arrivalTimestamp =
      frame.arrivalTimestampMicroseconds != 0
          ? frame.arrivalTimestampMicroseconds
          : frame.timestampMicroseconds;
  releaseTimedOutReorderFrames(session, arrivalTimestamp, readyFrames);

  std::uint16_t distance =
      sequenceDistance(session.headSequenceNumber, *sequenceNumber);
  if (distance >= 0x0800U) {
    lastReceiveFailure_.store(Mt7921StationReceiveFailure::replayedFrame,
                              std::memory_order_release);
    increment(rejectedReceiveFrames_);
    unlock();
    return std::make_error_code(std::errc::permission_denied);
  }
  if (distance >= session.windowSize) {
    const std::uint16_t newHead = static_cast<std::uint16_t>(
        (*sequenceNumber - session.windowSize + 1U) & kSequenceNumberMask);
    advanceReorderHead(session, newHead, readyFrames);
  }

  auto &entry = session.entries[*sequenceNumber % session.entries.size()];
  if (entry.occupied && entry.sequenceNumber != *sequenceNumber) {
    clearReorderEntry(entry);
  }
  if (!entry.occupied) {
    if (frame.amsduPosition == Mt7921RxAmsduPosition::middle ||
        frame.amsduPosition == Mt7921RxAmsduPosition::last) {
      lastReceiveFailure_.store(Mt7921StationReceiveFailure::aggregatedFrame,
                                std::memory_order_release);
      increment(rejectedReceiveFrames_);
      unlock();
      return std::make_error_code(std::errc::bad_message);
    }
    entry.frames.emplace_back(frame);
    entry.firstTimestampMicroseconds = arrivalTimestamp;
    entry.sequenceNumber = *sequenceNumber;
    entry.occupied = true;
    entry.complete = frame.amsduPosition == Mt7921RxAmsduPosition::none;
  } else if (!entry.complete && !entry.frames.empty() &&
             (frame.amsduPosition == Mt7921RxAmsduPosition::middle ||
              frame.amsduPosition == Mt7921RxAmsduPosition::last) &&
             entry.frames.size() < kMaximumAmsduSubframeCount) {
    const auto first = entry.frames.front().view();
    if (first.packetNumber != frame.packetNumber ||
        first.keyIndex != frame.keyIndex ||
        first.wirelessClientIndex != frame.wirelessClientIndex) {
      clearReorderEntry(entry);
      lastReceiveFailure_.store(Mt7921StationReceiveFailure::aggregatedFrame,
                                std::memory_order_release);
      increment(rejectedReceiveFrames_);
      unlock();
      return std::make_error_code(std::errc::bad_message);
    }
    entry.frames.emplace_back(frame);
    entry.complete = frame.amsduPosition == Mt7921RxAmsduPosition::last;
  } else {
    lastReceiveFailure_.store(
        entry.complete ? Mt7921StationReceiveFailure::replayedFrame
                       : Mt7921StationReceiveFailure::aggregatedFrame,
        std::memory_order_release);
    increment(rejectedReceiveFrames_);
    const auto error =
        entry.complete ? std::errc::permission_denied : std::errc::bad_message;
    unlock();
    return std::make_error_code(error);
  }

  drainReorderHead(session, readyFrames);
  lastReceiveFailure_.store(Mt7921StationReceiveFailure::none,
                            std::memory_order_release);
  unlock();
  return {};
}

std::uint16_t
Mt7921StationDataPath::sequenceDistance(std::uint16_t from,
                                        std::uint16_t to) noexcept {
  return static_cast<std::uint16_t>((to - from) & kSequenceNumberMask);
}

bool Mt7921StationDataPath::reorderTimedOut(std::uint64_t now,
                                            std::uint64_t then) noexcept {
  if (now == 0 || then == 0) {
    return false;
  }
  return now >= then && now - then >= kReceiveReorderTimeoutMicroseconds;
}

void Mt7921StationDataPath::clearReorderEntry(
    ReceiveReorderEntry &entry) noexcept {
  entry.frames.clear();
  entry.firstTimestampMicroseconds = 0;
  entry.sequenceNumber = 0;
  entry.occupied = false;
  entry.complete = false;
}

void Mt7921StationDataPath::clearReorderSession(
    ReceiveReorderSession &session) noexcept {
  for (auto &entry : session.entries) {
    clearReorderEntry(entry);
  }
  session.headSequenceNumber = 0;
  session.windowSize = 0;
  session.enabled = false;
}

void Mt7921StationDataPath::appendReadyEntry(
    ReceiveReorderEntry &entry, std::vector<OwnedReceiveFrame> &readyFrames) {
  for (auto &frame : entry.frames) {
    readyFrames.push_back(std::move(frame));
  }
  clearReorderEntry(entry);
}

void Mt7921StationDataPath::advanceReorderHead(
    ReceiveReorderSession &session, std::uint16_t newHead,
    std::vector<OwnedReceiveFrame> &readyFrames) {
  while (session.headSequenceNumber != newHead) {
    auto &entry =
        session.entries[session.headSequenceNumber % session.entries.size()];
    if (entry.occupied && entry.sequenceNumber == session.headSequenceNumber) {
      if (entry.complete) {
        appendReadyEntry(entry, readyFrames);
      } else {
        clearReorderEntry(entry);
      }
    }
    session.headSequenceNumber = static_cast<std::uint16_t>(
        (session.headSequenceNumber + 1U) & kSequenceNumberMask);
  }
}

void Mt7921StationDataPath::drainReorderHead(
    ReceiveReorderSession &session,
    std::vector<OwnedReceiveFrame> &readyFrames) {
  while (true) {
    auto &entry =
        session.entries[session.headSequenceNumber % session.entries.size()];
    if (!entry.occupied || entry.sequenceNumber != session.headSequenceNumber ||
        !entry.complete) {
      return;
    }
    appendReadyEntry(entry, readyFrames);
    session.headSequenceNumber = static_cast<std::uint16_t>(
        (session.headSequenceNumber + 1U) & kSequenceNumberMask);
  }
}

void Mt7921StationDataPath::releaseTimedOutReorderFrames(
    ReceiveReorderSession &session, std::uint64_t now,
    std::vector<OwnedReceiveFrame> &readyFrames) {
  for (std::uint16_t offset = 0; offset < session.windowSize; ++offset) {
    const std::uint16_t sequenceNumber = static_cast<std::uint16_t>(
        (session.headSequenceNumber + offset) & kSequenceNumberMask);
    auto &entry = session.entries[sequenceNumber % session.entries.size()];
    if (!entry.occupied || entry.sequenceNumber != sequenceNumber) {
      continue;
    }
    if (!reorderTimedOut(now, entry.firstTimestampMicroseconds)) {
      return;
    }
    advanceReorderHead(session, sequenceNumber, readyFrames);
    if (entry.occupied && !entry.complete) {
      clearReorderEntry(entry);
      session.headSequenceNumber = static_cast<std::uint16_t>(
          (session.headSequenceNumber + 1U) & kSequenceNumberMask);
    }
    drainReorderHead(session, readyFrames);
    return;
  }
}

void Mt7921StationDataPath::clearReceiveReorder() noexcept {
  for (auto &session : receiveReorderSessions_) {
    clearReorderSession(session);
  }
}

void Mt7921StationDataPath::cancel() noexcept {
  lock();
  configured_ = false;
  encryptionEnabled_ = false;
  portSecured_ = false;
  transmitBlockAckEnabled_ = false;
  transmitAmsduEnabled_ = false;
  pairwisePacketNumbers_.fill(0);
  for (auto &counters : groupPacketNumbers_) {
    counters.fill(0);
  }
  clearReceiveReorder();
  resetReceiveAmsdu();
  groupKeyIndex_ = 0;
  replayProtectionConfigured_ = false;
  configuration_ = {};
  sequenceCounter_.reset();
  packetIdentifier_ = 3;
  dataFramesSinceTxStatus_ = 0;
  unlock();
  wirelessSink_.resetConnection();
}

void Mt7921StationDataPath::beginShutdown() noexcept {
  lock();
  shuttingDown_ = true;
  configured_ = false;
  encryptionEnabled_ = false;
  portSecured_ = false;
  transmitBlockAckEnabled_ = false;
  transmitAmsduEnabled_ = false;
  pairwisePacketNumbers_.fill(0);
  for (auto &counters : groupPacketNumbers_) {
    counters.fill(0);
  }
  clearReceiveReorder();
  resetReceiveAmsdu();
  groupKeyIndex_ = 0;
  replayProtectionConfigured_ = false;
  eapolSink_ = nullptr;
  configuration_ = {};
  sequenceCounter_.reset();
  packetIdentifier_ = 3;
  dataFramesSinceTxStatus_ = 0;
  unlock();
}

Mt7921StationDataPathStatistics
Mt7921StationDataPath::statistics() const noexcept {
  return {
      .transmittedEthernetFrames =
          transmittedEthernetFrames_.load(std::memory_order_acquire),
      .receivedWirelessFrames =
          receivedWirelessFrames_.load(std::memory_order_acquire),
      .deliveredEthernetFrames =
          deliveredEthernetFrames_.load(std::memory_order_acquire),
      .rejectedTransmitFrames =
          rejectedTransmitFrames_.load(std::memory_order_acquire),
      .rejectedReceiveFrames =
          rejectedReceiveFrames_.load(std::memory_order_acquire),
      .lastReceiveFailure = lastReceiveFailure_.load(std::memory_order_acquire),
      .lastReceiveWasCandidate =
          lastReceiveWasCandidate_.load(std::memory_order_acquire),
  };
}

bool Mt7921StationDataPath::isEapol(
    std::span<const std::byte> ethernetFrame) noexcept {
  return ethernetFrame.size() >= StationDataPlane::kEthernetHeaderSize &&
         ethernetFrame[12] == std::byte{0x88} &&
         ethernetFrame[13] == std::byte{0x8e};
}

void Mt7921StationDataPath::increment(
    std::atomic<std::uint64_t> &value) noexcept {
  std::uint64_t current = value.load(std::memory_order_relaxed);
  while (current != std::numeric_limits<std::uint64_t>::max() &&
         !value.compare_exchange_weak(current, current + 1,
                                      std::memory_order_relaxed)) {
  }
}

void Mt7921StationDataPath::resetReceiveAmsdu() noexcept {
  receiveAmsduActive_ = false;
  receiveAmsduPacketNumber_ = 0;
  receiveAmsduSequenceNumber_ = 0;
  receiveAmsduKeyIndex_ = 0;
  receiveAmsduQueue_ = 0;
  receiveAmsduGroup_ = false;
}

void Mt7921StationDataPath::lockReceive() const noexcept {
  while (receiveInProgress_.test_and_set(std::memory_order_acquire)) {
    receiveInProgress_.wait(true, std::memory_order_acquire);
  }
}

void Mt7921StationDataPath::unlockReceive() const noexcept {
  receiveInProgress_.clear(std::memory_order_release);
  receiveInProgress_.notify_all();
}

void Mt7921StationDataPath::lock() const noexcept {
  while (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    operationInProgress_.wait(true, std::memory_order_acquire);
  }
}

void Mt7921StationDataPath::unlock() const noexcept {
  operationInProgress_.clear(std::memory_order_release);
  operationInProgress_.notify_all();
}

} // namespace alfa
