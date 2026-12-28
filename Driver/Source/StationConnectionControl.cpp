#include "StationConnectionControl.hpp"

#include <algorithm>
#include <limits>
#include <optional>
#include <os/log.h>

namespace alfa {
namespace {

std::uint8_t rcpi(std::int8_t signalDbm) noexcept {
  const int value = std::clamp((static_cast<int>(signalDbm) + 110) * 2, 0, 220);
  return static_cast<std::uint8_t>(value);
}

std::optional<std::uint16_t> legacyRateBit(std::uint8_t encodedRate) noexcept {
  switch (encodedRate & 0x7fU) {
  case 2:
    return 1U << 0U;
  case 4:
    return 1U << 1U;
  case 11:
    return 1U << 2U;
  case 22:
    return 1U << 3U;
  case 12:
    return 1U << 4U;
  case 18:
    return 1U << 5U;
  case 24:
    return 1U << 6U;
  case 36:
    return 1U << 7U;
  case 48:
    return 1U << 8U;
  case 72:
    return 1U << 9U;
  case 96:
    return 1U << 10U;
  case 108:
    return 1U << 11U;
  default:
    return std::nullopt;
  }
}

void addLegacyRates(std::span<const std::uint8_t> rates,
                    std::uint16_t &supported, std::uint16_t &basic) noexcept {
  for (const std::uint8_t rate : rates) {
    const auto bit = legacyRateBit(rate);
    if (!bit) {
      continue;
    }
    supported = static_cast<std::uint16_t>(supported | *bit);
    if ((rate & 0x80U) != 0) {
      basic = static_cast<std::uint16_t>(basic | *bit);
    }
  }
}

} // namespace

StationConnectionControl::StationConnectionControl(
    Mt7921StationControl &capabilityControl, Mt7921RadioController &radio,
    Mt7921CaptureSource &scanSource,
    StationConnectionOrchestrator &orchestrator,
    StationSecurityCoordinator &security, Mt7921StationDataPath &dataPath,
    StationLinkController &link, MacAddress stationAddress,
    std::uint16_t peerWcid) noexcept
    : capabilityControl_(capabilityControl), radio_(radio),
      scanSource_(scanSource), orchestrator_(orchestrator), security_(security),
      dataPath_(dataPath), link_(link), stationAddress_(stationAddress),
      peerWcid_(peerWcid) {}

std::error_code
StationConnectionControl::handle(std::uint64_t selector,
                                 std::span<const std::byte> input,
                                 std::vector<std::byte> &output) {
  output.clear();
  lock();
  if (shuttingDown_) {
    unlock();
    return std::make_error_code(std::errc::operation_canceled);
  }

  std::error_code error;
  switch (selector) {
  case kStationConnectSelector:
    error = connect(input);
    break;
  case kStationStatusSelector:
    if (!input.empty()) {
      error = std::make_error_code(std::errc::invalid_argument);
    } else {
      error = status(output);
    }
    break;
  case kStationDisconnectSelector:
    if (!input.empty()) {
      error = std::make_error_code(std::errc::invalid_argument);
    } else {
      error = disconnect();
    }
    break;
  case kStationNextEapolSelector:
    if (!input.empty()) {
      error = std::make_error_code(std::errc::invalid_argument);
    } else {
      error = nextEapol(output);
    }
    break;
  case kStationTransmitEapolSelector:
    error = transmitEapol(input);
    break;
  case kStationInstallKeysSelector:
    error = installKeys(input);
    break;
  case kStationSecurePortSelector:
    if (!input.empty()) {
      error = std::make_error_code(std::errc::invalid_argument);
    } else {
      error = securePort();
    }
    break;
  case kStationSecurityProfileSelector:
    if (!input.empty()) {
      error = std::make_error_code(std::errc::invalid_argument);
    } else {
      error = securityProfile(output);
    }
    break;
  case kStationReplaceGroupKeySelector:
    error = replaceGroupKey(input);
    break;
  default:
    error = std::make_error_code(std::errc::function_not_supported);
    break;
  }
  unlock();
  return error;
}

std::error_code
StationConnectionControl::connect(std::span<const std::byte> input) {
  if (hasTarget_) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: station connect rejected stage=active-target");
    return std::make_error_code(std::errc::operation_in_progress);
  }

  StationNetworkSelection selection;
  StationConnectionTarget target;
  if (!StationConnectionControlWire::decodeConnectRequest(input, selection)) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: station connect rejected stage=wire-decode");
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (!resolveTarget(selection, target)) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: station connect rejected stage=target-resolution");
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (const auto error = prepareRadio(target.firmware.channelDefinition)) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: station connect rejected stage=radio-preparation "
           "error=%d",
           error.value());
    capabilityControl_.setState(StationConnectionState::failed);
    return error;
  }

  const Mt7921StationDataPathConfiguration dataConfiguration{
      .target =
          {
              .stationAddress = target.firmware.stationAddress,
              .bssid = target.firmware.bssid,
          },
      .channel = target.firmware.channel,
      .peerWcid = peerWcid_,
      .qosEnabled = target.firmware.qosEnabled,
  };
  if (const auto error = dataPath_.configure(dataConfiguration)) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: station connect rejected "
           "stage=data-path-configuration error=%d",
           error.value());
    (void)restoreRadio();
    capabilityControl_.setState(StationConnectionState::failed);
    return error;
  }

  target_ = target;
  hasTarget_ = true;
  acceptingEapol_.store(true, std::memory_order_release);
  securityStarted_ = false;
  keysInstalled_ = false;
  clearEapolQueue();
  capabilityControl_.setState(StationConnectionState::selectingNetwork);
  if (const auto error = orchestrator_.begin(std::move(target))) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: station connect rejected stage=orchestration "
           "error=%d",
           error.value());
    (void)cleanupConnection(false);
    capabilityControl_.setState(StationConnectionState::failed);
    return error;
  }
  os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: station connect accepted");
  lastManagementStatus_ = orchestrator_.status().management;
  refreshVisibleState(lastManagementStatus_);
  return {};
}

std::error_code
StationConnectionControl::status(std::vector<std::byte> &output) {
  const auto error = reconcile();
  auto management =
      hasTarget_ ? orchestrator_.status().management : lastManagementStatus_;
  management.connectionState = capabilityControl_.state();
  const auto encoded = StationOperationWire::encodeStatus(management);
  output.assign(encoded.begin(), encoded.end());
  return error;
}

std::error_code StationConnectionControl::disconnect() {
  if (!hasTarget_) {
    const auto error = orchestrator_.cancel();
    lastManagementStatus_ = {};
    capabilityControl_.setState(error ? StationConnectionState::recoveryRequired
                                      : StationConnectionState::idle);
    return error;
  }
  capabilityControl_.setState(StationConnectionState::disconnecting);
  const auto error = cleanupConnection(true);
  capabilityControl_.setState(error ? StationConnectionState::recoveryRequired
                                    : StationConnectionState::idle);
  return error;
}

std::error_code
StationConnectionControl::nextEapol(std::vector<std::byte> &output) {
  if (const auto error = reconcile()) {
    return error;
  }
  const auto state = capabilityControl_.state();
  if (state != StationConnectionState::performingWPA2Handshake &&
      state != StationConnectionState::connected) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }

  EapolQueueEntry entry;
  if (!popEapol(entry)) {
    return std::make_error_code(std::errc::resource_unavailable_try_again);
  }
  output = StationConnectionControlWire::encodeEapolFrame(
      std::span<const std::byte>(entry.frame.data(), entry.length),
      entry.sequence);
  return {};
}

std::error_code
StationConnectionControl::transmitEapol(std::span<const std::byte> input) {
  if (const auto error = reconcile()) {
    return error;
  }
  const auto state = capabilityControl_.state();
  if (!hasTarget_ ||
      (state != StationConnectionState::performingWPA2Handshake &&
       state != StationConnectionState::connected)) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  std::span<const std::byte> frame;
  if (!StationConnectionControlWire::decodeEapolTransmitRequest(input, frame) ||
      !isEapol(frame) || !sameAddress(frame.subspan(6, 6), stationAddress_)) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  return dataPath_.transmitEthernetFrame(frame);
}

std::error_code
StationConnectionControl::installKeys(std::span<const std::byte> input) {
  if (const auto error = reconcile()) {
    return error;
  }
  if (!hasTarget_ || !securityStarted_ || keysInstalled_ ||
      capabilityControl_.state() !=
          StationConnectionState::performingWPA2Handshake) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }

  StationKeyMaterial keys;
  if (!StationConnectionControlWire::decodeKeyRequest(input, keys)) {
    keys.clear();
    return std::make_error_code(std::errc::invalid_argument);
  }
  auto error = security_.installPairwiseKey(keys.pairwiseTemporalKey);
  if (!error) {
    error =
        security_.installGroupKey(keys.groupKeyIndex, keys.groupTemporalKey);
  }
  if (!error) {
    error = dataPath_.configureReplayProtection(
        keys.groupKeyIndex, keys.groupReceiveSequenceCounter);
  }
  if (!error) {
    error = dataPath_.setEncryptionEnabled(true);
  }
  keys.clear();
  if (error) {
    (void)cleanupConnection(false);
    capabilityControl_.setState(StationConnectionState::failed);
    return error;
  }
  keysInstalled_ = true;
  return {};
}

std::error_code
StationConnectionControl::replaceGroupKey(std::span<const std::byte> input) {
  if (const auto error = reconcile()) {
    return error;
  }
  if (!hasTarget_ || !securityStarted_ || !keysInstalled_ ||
      capabilityControl_.state() != StationConnectionState::connected) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }

  StationGroupKeyMaterial key;
  if (!StationConnectionControlWire::decodeGroupKeyRequest(input, key)) {
    key.clear();
    return std::make_error_code(std::errc::invalid_argument);
  }
  auto error = security_.replaceGroupKey(key.keyIndex, key.temporalKey);
  if (!error) {
    error = dataPath_.replaceGroupReplayCounter(key.keyIndex,
                                                key.receiveSequenceCounter);
  }
  key.clear();
  if (error) {
    (void)cleanupConnection(false);
    capabilityControl_.setState(StationConnectionState::failed);
  }
  return error;
}

std::error_code StationConnectionControl::securePort() {
  if (!hasTarget_ || !securityStarted_ || !keysInstalled_ ||
      capabilityControl_.state() !=
          StationConnectionState::performingWPA2Handshake) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  auto error = security_.securePort();
  if (!error) {
    error = dataPath_.setPortSecured(true);
  }
  if (!error) {
    (void)beginTransmitBlockAck();
  }
  if (!error) {
    error = link_.setStationLinkSecured(true);
  }
  if (error) {
    (void)cleanupConnection(false);
    capabilityControl_.setState(StationConnectionState::recoveryRequired);
    return error;
  }
  capabilityControl_.setState(StationConnectionState::connected);
  return {};
}

std::error_code
StationConnectionControl::securityProfile(std::vector<std::byte> &output) {
  if (!hasTarget_) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (!StationConnectionControlWire::encodeSecurityProfile(
          target_.session.management.rsnInformation,
          target_.authenticatorRsnInformation, output)) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  return {};
}

std::error_code StationConnectionControl::reconcile() {
  if (!hasTarget_) {
    return {};
  }
  lastManagementStatus_ = orchestrator_.status().management;
  if (lastManagementStatus_.phase == StationManagementPhase::associated &&
      !securityStarted_) {
    const auto firmware = orchestrator_.status().firmware;
    if (!firmware.associationActive || firmware.associationIdentifier == 0) {
      return std::make_error_code(std::errc::resource_unavailable_try_again);
    }
    if (const auto error =
            security_.begin(target_.firmware, firmware.associationIdentifier)) {
      (void)cleanupConnection(false);
      capabilityControl_.setState(StationConnectionState::failed);
      return error;
    }
    securityStarted_ = true;
  }
  refreshVisibleState(lastManagementStatus_);
  if (lastManagementStatus_.phase == StationManagementPhase::failed ||
      lastManagementStatus_.phase == StationManagementPhase::recoveryRequired) {
    const auto error = cleanupConnection(false);
    capabilityControl_.setState(error ? StationConnectionState::recoveryRequired
                                      : StationConnectionState::failed);
    return {};
  }
  return {};
}

std::error_code
StationConnectionControl::cleanupConnection(bool sendDisconnect) noexcept {
  std::error_code firstError;
  if (const auto error = link_.setStationLinkSecured(false);
      error && error != std::errc::not_connected &&
      error != std::errc::operation_canceled) {
    firstError = error;
  }
  if (const auto error = dataPath_.setPortSecured(false);
      !firstError && error && error != std::errc::not_connected) {
    firstError = error;
  }
  if (const auto error = dataPath_.setEncryptionEnabled(false);
      !firstError && error && error != std::errc::not_connected) {
    firstError = error;
  }
  dataPath_.cancel();
  if (securityStarted_) {
    if (const auto error = security_.cleanup(); !firstError && error) {
      firstError = error;
    }
  }

  const auto currentManagement = orchestrator_.status().management;
  const bool preserveTerminalStatus =
      currentManagement.phase == StationManagementPhase::failed ||
      currentManagement.phase == StationManagementPhase::recoveryRequired;
  if (sendDisconnect && currentManagement.active) {
    if (const auto error = orchestrator_.requestDisconnect(3);
        !firstError && error) {
      firstError = error;
    }
    if (orchestrator_.status().management.phase ==
        StationManagementPhase::disconnecting) {
      if (const auto error = orchestrator_.completeDisconnect();
          !firstError && error) {
        firstError = error;
      }
    }
  } else {
    if (const auto error = orchestrator_.cancel(); !firstError && error) {
      firstError = error;
    }
  }
  lastManagementStatus_ = preserveTerminalStatus
                              ? currentManagement
                              : orchestrator_.status().management;
  clearEapolQueue();
  if (const auto error = restoreRadio(); !firstError && error) {
    firstError = error;
  }
  target_ = {};
  hasTarget_ = false;
  acceptingEapol_.store(false, std::memory_order_release);
  securityStarted_ = false;
  keysInstalled_ = false;
  blockAckSequenceNumber_ = 0;
  pendingBlockAckDialogToken_ = 0;
  transmitBlockAckPending_ = false;
  transmitBlockAckEnabled_ = false;
  receiveBlockAckEnabled_.fill(false);
  return firstError;
}

std::error_code StationConnectionControl::beginTransmitBlockAck() {
  if (!hasTarget_ || !target_.firmware.htSupported ||
      !target_.firmware.qosEnabled || transmitBlockAckPending_ ||
      transmitBlockAckEnabled_) {
    return {};
  }
  constexpr std::uint8_t kDialogToken = 1;
  constexpr std::uint8_t kTrafficIdentifier = 0;
  constexpr std::uint16_t kWindowSize = 64;
  constexpr std::uint8_t kAddBlockAckExtensionNoFragment = 1;
  const std::optional<std::uint8_t> extensionData =
      target_.firmware.heSupported
          ? std::optional<std::uint8_t>{kAddBlockAckExtensionNoFragment}
          : std::nullopt;
  const auto frame = StationManagementFrameBuilder::addBlockAckRequest(
      stationAddress_, target_.firmware.bssid, kDialogToken, kTrafficIdentifier,
      0, kWindowSize, nextBlockAckSequenceNumber(), true, extensionData);
  if (!frame) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  const auto error = orchestrator_.transmitAuxiliaryManagementFrame(
      StationManagementFrameKind::blockAckAction, *frame);
  if (!error) {
    pendingBlockAckDialogToken_ = kDialogToken;
    transmitBlockAckPending_ = true;
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: station TX block-ack request submitted "
           "tid=%u window=%u",
           kTrafficIdentifier, kWindowSize);
  } else {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: station TX block-ack request failed error=%d",
           error.value());
  }
  return error;
}

bool StationConnectionControl::handleBlockAckAction(
    std::span<const std::byte> frame) {
  if (!hasTarget_ || !target_.firmware.htSupported ||
      !target_.firmware.qosEnabled) {
    return false;
  }
  const auto parsed = StationManagementFrameParser::parseBlockAckAction(
      frame, stationAddress_, target_.firmware.bssid);
  if (parsed.disposition == StationManagementParseDisposition::ignored) {
    return false;
  }
  if (parsed.disposition != StationManagementParseDisposition::complete) {
    return true;
  }

  const auto &action = parsed.action;
  if (action.kind == StationBlockAckActionKind::request) {
    const StationBlockAckConfiguration configuration{
        .direction = StationBlockAckDirection::receive,
        .trafficIdentifier = action.trafficIdentifier,
        .startingSequenceNumber = action.startingSequenceNumber,
        .windowSize = action.windowSize,
        .amsdu = action.amsduSupported,
        .enabled = true,
    };
    if (orchestrator_.configureBlockAck(configuration)) {
      return true;
    }
    if (dataPath_.configureReceiveBlockAck(action.trafficIdentifier,
                                           action.startingSequenceNumber,
                                           action.windowSize, true)) {
      auto rollback = configuration;
      rollback.enabled = false;
      (void)orchestrator_.configureBlockAck(rollback);
      return true;
    }
    constexpr std::uint8_t kAddBlockAckExtensionNoFragment = 1;
    std::optional<std::uint8_t> extensionData;
    if (target_.firmware.heSupported) {
      extensionData = kAddBlockAckExtensionNoFragment;
      if (action.extensionData.has_value()) {
        *extensionData &= *action.extensionData;
      }
    }
    const auto response = StationManagementFrameBuilder::addBlockAckResponse(
        stationAddress_, target_.firmware.bssid, action.dialogToken, 0,
        action.trafficIdentifier, action.windowSize,
        nextBlockAckSequenceNumber(), action.amsduSupported, extensionData);
    if (!response ||
        orchestrator_.transmitAuxiliaryManagementFrame(
            StationManagementFrameKind::blockAckAction, *response)) {
      (void)dataPath_.configureReceiveBlockAck(action.trafficIdentifier, 0, 0,
                                               false);
      auto rollback = configuration;
      rollback.enabled = false;
      (void)orchestrator_.configureBlockAck(rollback);
      return true;
    }
    receiveBlockAckEnabled_[action.trafficIdentifier] = true;
    return true;
  }

  if (action.kind == StationBlockAckActionKind::response) {
    if (!transmitBlockAckPending_ ||
        action.dialogToken != pendingBlockAckDialogToken_ ||
        action.trafficIdentifier != 0) {
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: station TX block-ack response ignored "
             "pending=%d token=%u tid=%u",
             transmitBlockAckPending_, action.dialogToken,
             action.trafficIdentifier);
      return true;
    }
    transmitBlockAckPending_ = false;
    pendingBlockAckDialogToken_ = 0;
    if (action.statusCode != 0) {
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: station TX block-ack response rejected "
             "status=%u",
             action.statusCode);
      return true;
    }
    const StationBlockAckConfiguration configuration{
        .direction = StationBlockAckDirection::transmit,
        .trafficIdentifier = 0,
        .startingSequenceNumber = 0,
        .windowSize = action.windowSize,
        .amsdu = action.amsduSupported,
        .enabled = true,
    };
    if (const auto error = orchestrator_.configureBlockAck(configuration)) {
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: station TX block-ack firmware setup failed "
             "error=%d",
             error.value());
      return true;
    }
    if (const auto error =
            dataPath_.setTransmitBlockAckEnabled(true, action.amsduSupported)) {
      auto rollback = configuration;
      rollback.enabled = false;
      (void)orchestrator_.configureBlockAck(rollback);
      os_log(OS_LOG_DEFAULT,
             "AlfaUsbDriver: station TX block-ack data-path setup failed "
             "error=%d",
             error.value());
      return true;
    }
    transmitBlockAckEnabled_ = true;
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: station TX block-ack enabled tid=%u window=%u "
           "amsdu=%d",
           action.trafficIdentifier, action.windowSize, action.amsduSupported);
    return true;
  }

  const StationBlockAckDirection direction =
      action.senderIsOriginator ? StationBlockAckDirection::receive
                                : StationBlockAckDirection::transmit;
  const StationBlockAckConfiguration configuration{
      .direction = direction,
      .trafficIdentifier = action.trafficIdentifier,
      .startingSequenceNumber = 0,
      .windowSize = 64,
      .amsdu = false,
      .enabled = false,
  };
  (void)orchestrator_.configureBlockAck(configuration);
  if (direction == StationBlockAckDirection::transmit) {
    (void)dataPath_.setTransmitBlockAckEnabled(false, false);
    transmitBlockAckEnabled_ = false;
    transmitBlockAckPending_ = false;
  } else {
    (void)dataPath_.configureReceiveBlockAck(action.trafficIdentifier, 0, 0,
                                             false);
    receiveBlockAckEnabled_[action.trafficIdentifier] = false;
  }
  return true;
}

std::uint16_t StationConnectionControl::nextBlockAckSequenceNumber() noexcept {
  const std::uint16_t output = blockAckSequenceNumber_;
  blockAckSequenceNumber_ =
      static_cast<std::uint16_t>((blockAckSequenceNumber_ + 1U) & 0x0fffU);
  return output;
}

std::error_code
StationConnectionControl::prepareRadio(StationChannelDefinition channel) {
  originalRadioState_ = radio_.state();
  originalChannel_ = radio_.currentChannel();
  originalChannelDefinition_ = radio_.currentChannelDefinition();
  if (originalRadioState_ != Mt7921RadioState::radioReady &&
      originalRadioState_ != Mt7921RadioState::monitorReady) {
    return originalRadioState_ == Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_not_permitted);
  }

  ownsMonitorMode_ = originalRadioState_ == Mt7921RadioState::radioReady;
  if (ownsMonitorMode_) {
    if (const auto error = radio_.enableMonitor()) {
      ownsMonitorMode_ = false;
      return error;
    }
  }
  if (const auto error = radio_.setStationChannel(channel)) {
    (void)restoreRadio();
    return error;
  }
  if (const auto error = radio_.enterStationMode()) {
    (void)restoreRadio();
    return error;
  }
  radioPrepared_ = true;
  return {};
}

std::error_code StationConnectionControl::restoreRadio() noexcept {
  if (!radioPrepared_ && !ownsMonitorMode_) {
    return {};
  }
  std::error_code firstError;
  if (radio_.state() == Mt7921RadioState::stationReady) {
    if (const auto error = radio_.leaveStationMode()) {
      firstError = error;
    }
  }
  if (radio_.state() == Mt7921RadioState::monitorReady) {
    if (const auto error =
            radio_.setStationChannel(originalChannelDefinition_)) {
      if (!firstError) {
        firstError = error;
      }
    }
    if (ownsMonitorMode_) {
      if (const auto error = radio_.disableMonitor(); !firstError && error) {
        firstError = error;
      }
    }
  } else {
    if (!firstError) {
      firstError = std::make_error_code(std::errc::state_not_recoverable);
    }
  }
  radioPrepared_ = false;
  ownsMonitorMode_ = false;
  return firstError;
}

bool StationConnectionControl::resolveTarget(
    const StationNetworkSelection &selection,
    StationConnectionTarget &target) noexcept {
  std::size_t count = 0;
  scanSource_.copyScanSnapshot(scanRecords_, count);
  if (count > scanRecords_.size()) {
    return false;
  }
  const auto records =
      std::span<const PassiveScanRecord>(scanRecords_.data(), count);
  const auto iterator = std::ranges::find_if(
      records, [&selection](const PassiveScanRecord &record) {
        return record.network.bssid.bytes == selection.bssid.bytes &&
               sameChannel(record.network.channel, selection.channel) &&
               record.network.ssidBytes().size() ==
                   selection.ssidBytes().size() &&
               std::ranges::equal(record.network.ssidBytes(),
                                  selection.ssidBytes());
      });
  if (iterator == records.end()) {
    return false;
  }
  const auto &network = iterator->network;
  if (!network.associationMetadataComplete ||
      !supportsWpa2Personal(network.security, network.securityCapabilities)) {
    return false;
  }

  const auto associationRsn =
      StationManagementFrameBuilder::wpa2PersonalCcmpRsn(
          network.rsnInformationBytes());
  if (!associationRsn) {
    return false;
  }

  target = {
      .session =
          {
              .channel = network.channel,
              .management =
                  {
                      .stationAddress = stationAddress_,
                      .bssid = network.bssid,
                      .channel = network.channel,
                      .capabilityInformation = network.capabilityInformation,
                      .listenInterval = 10,
                      .activeProbeRequired = selection.activeProbeRequired,
                      .qosEnabled = network.qosEnabled,
                      .htSupported = network.htSupported,
                      .vhtSupported = network.vhtSupported && network.channel.band == RadioBand::band5GHz,
                      .heSupported = network.heSupported,
                  },
              .retryLimits =
                  {
                      .probeAttempts = 2,
                      .authenticationAttempts = 3,
                      .associationAttempts = 3,
                      .disconnectAttempts = 2,
                  },
          },
      .firmware =
          {
              .channel = network.channel,
              .channelDefinition = network.channelDefinition,
              .stationAddress = stationAddress_,
              .bssid = network.bssid,
              .beaconInterval = network.beaconIntervalTimeUnits,
              .dtimPeriod = network.dtimPeriod,
              .qosEnabled = network.qosEnabled,
              .rcpi = rcpi(network.signalDbm),
              .htMcsReceiveMask = network.htMcsReceiveMask,
              .htCapabilities = network.htCapabilities,
              .htAmpduParameters = network.htAmpduParameters,
              .vhtCapabilities = network.vhtCapabilities,
              .vhtReceiveMcsMap = network.vhtReceiveMcsMap,
              .vhtTransmitMcsMap = network.vhtTransmitMcsMap,
              .heMacCapabilities = network.heMacCapabilities,
              .hePhyCapabilities = network.hePhyCapabilities,
              .heReceiveMcsMap80 = network.heReceiveMcsMap80,
              .heTransmitMcsMap80 = network.heTransmitMcsMap80,
              .heRtsThreshold = network.heRtsThreshold,
              .heDefaultPeDuration = network.heDefaultPeDuration,
              .heBssColor = network.heBssColor,
              .heBssColorEnabled = network.heBssColorEnabled,
              .htSupported = network.htSupported,
              .vhtSupported = network.vhtSupported && network.channel.band == RadioBand::band5GHz,
              .heSupported = network.heSupported,
          },
  };
  target.session.management.ssid.assign(network.ssidBytes().begin(),
                                        network.ssidBytes().end());
  target.session.management.supportedRates.assign(
      network.supportedRateBytes().begin(), network.supportedRateBytes().end());
  target.session.management.extendedSupportedRates.assign(
      network.extendedSupportedRateBytes().begin(),
      network.extendedSupportedRateBytes().end());
  std::uint16_t supportedRateMask = 0;
  std::uint16_t basicRateMask = 0;
  addLegacyRates(network.supportedRateBytes(), supportedRateMask,
                 basicRateMask);
  addLegacyRates(network.extendedSupportedRateBytes(), supportedRateMask,
                 basicRateMask);
  if (supportedRateMask == 0 || basicRateMask == 0 ||
      (basicRateMask & ~supportedRateMask) != 0) {
    return false;
  }
  target.firmware.supportedRateMask = supportedRateMask;
  target.firmware.basicRateMask = basicRateMask;
  target.session.management.rsnInformation = *associationRsn;
  target.authenticatorRsnInformation.assign(
      network.rsnInformationBytes().begin(),
      network.rsnInformationBytes().end());
  return true;
}

void StationConnectionControl::refreshVisibleState(
    const StationManagementSessionStatus &management) noexcept {
  if (security_.status().portSecured) {
    capabilityControl_.setState(StationConnectionState::connected);
  } else if (management.phase == StationManagementPhase::associated) {
    capabilityControl_.setState(
        StationConnectionState::performingWPA2Handshake);
  } else {
    capabilityControl_.setState(management.connectionState);
  }
}

std::error_code StationConnectionControl::receiveStationEthernetFrame(
    std::span<const std::byte> frame) {
  if (!isEapol(frame) || frame.size() > kMaximumStationEapolFrameSize) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  lockQueue();
  if (!acceptingEapol_.load(std::memory_order_acquire)) {
    unlockQueue();
    return std::make_error_code(std::errc::not_connected);
  }
  if (eapolQueueCount_ == eapolQueue_.size()) {
    unlockQueue();
    return std::make_error_code(std::errc::no_buffer_space);
  }
  const std::size_t index =
      (eapolQueueHead_ + eapolQueueCount_) % eapolQueue_.size();
  auto &entry = eapolQueue_[index];
  std::copy(frame.begin(), frame.end(), entry.frame.begin());
  entry.length = frame.size();
  if (eapolSequence_ != std::numeric_limits<std::uint64_t>::max()) {
    ++eapolSequence_;
  }
  entry.sequence = eapolSequence_;
  ++eapolQueueCount_;
  unlockQueue();
  return {};
}

void StationConnectionControl::receivedStationManagementFrame(
    Channel channel, std::span<const std::byte> frame) {
  lock();
  if (!shuttingDown_) {
    if (!hasTarget_ || !sameChannel(channel, target_.firmware.channel) ||
        !handleBlockAckAction(frame)) {
      orchestrator_.receivedStationManagementFrame(channel, frame);
      (void)reconcile();
    }
  }
  unlock();
}

void StationConnectionControl::receivedStationTransmitStatus() {
  lock();
  if (!shuttingDown_) {
    orchestrator_.receivedStationTransmitStatus();
    (void)reconcile();
  }
  unlock();
}

void StationConnectionControl::receivedStationTimer(
    std::uint64_t generation, std::uint64_t nowMilliseconds) {
  lock();
  if (!shuttingDown_) {
    orchestrator_.receivedStationTimer(generation, nowMilliseconds);
    (void)reconcile();
  }
  unlock();
}

void StationConnectionControl::receivedStationTransportFailure() noexcept {
  lock();
  if (!shuttingDown_ && hasTarget_) {
    const auto error = cleanupConnection(false);
    capabilityControl_.setState(error ? StationConnectionState::recoveryRequired
                                      : StationConnectionState::failed);
  }
  unlock();
}

void StationConnectionControl::beginShutdown() noexcept {
  lock();
  if (!shuttingDown_) {
    shuttingDown_ = true;
    acceptingEapol_.store(false, std::memory_order_release);
    (void)cleanupConnection(false);
    capabilityControl_.setState(StationConnectionState::idle);
  }
  unlock();
}

void StationConnectionControl::clearEapolQueue() noexcept {
  lockQueue();
  for (auto &entry : eapolQueue_) {
    secureZero(entry.frame);
    entry.length = 0;
    entry.sequence = 0;
  }
  eapolQueueHead_ = 0;
  eapolQueueCount_ = 0;
  eapolSequence_ = 0;
  unlockQueue();
}

bool StationConnectionControl::popEapol(EapolQueueEntry &entry) noexcept {
  lockQueue();
  if (eapolQueueCount_ == 0) {
    unlockQueue();
    return false;
  }
  auto &source = eapolQueue_[eapolQueueHead_];
  entry = source;
  secureZero(source.frame);
  source.length = 0;
  source.sequence = 0;
  eapolQueueHead_ = (eapolQueueHead_ + 1) % eapolQueue_.size();
  --eapolQueueCount_;
  unlockQueue();
  return true;
}

bool StationConnectionControl::isEapol(
    std::span<const std::byte> frame) noexcept {
  return frame.size() >= StationDataPlane::kEthernetHeaderSize &&
         frame[12] == std::byte{0x88} && frame[13] == std::byte{0x8e};
}

bool StationConnectionControl::sameAddress(std::span<const std::byte> bytes,
                                           const MacAddress &address) noexcept {
  return bytes.size() == address.bytes.size() &&
         std::ranges::equal(
             bytes, address.bytes, [](std::byte left, std::uint8_t right) {
               return std::to_integer<std::uint8_t>(left) == right;
             });
}

bool StationConnectionControl::sameChannel(Channel left,
                                           Channel right) noexcept {
  return left.number == right.number && left.band == right.band;
}

void StationConnectionControl::lock() const noexcept {
  while (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    operationInProgress_.wait(true, std::memory_order_acquire);
  }
}

void StationConnectionControl::unlock() const noexcept {
  operationInProgress_.clear(std::memory_order_release);
  operationInProgress_.notify_all();
}

void StationConnectionControl::lockQueue() const noexcept {
  while (queueInProgress_.test_and_set(std::memory_order_acquire)) {
    queueInProgress_.wait(true, std::memory_order_acquire);
  }
}

void StationConnectionControl::unlockQueue() const noexcept {
  queueInProgress_.clear(std::memory_order_release);
  queueInProgress_.notify_all();
}

} // namespace alfa
