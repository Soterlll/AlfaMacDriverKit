#include "Mt7921StationManagementTransmitter.hpp"

#include "Mt7921StationFirmwareProtocol.hpp"

#include <array>
#include <optional>
#include <os/log.h>

namespace alfa {
namespace {

std::uint16_t read16(std::span<const std::byte> frame) noexcept {
  return std::to_integer<std::uint16_t>(frame[0]) |
         (std::to_integer<std::uint16_t>(frame[1]) << 8U);
}

std::uint8_t expectedSubtype(StationManagementFrameKind kind) noexcept {
  switch (kind) {
  case StationManagementFrameKind::probeRequest:
    return 4;
  case StationManagementFrameKind::authenticationRequest:
    return 11;
  case StationManagementFrameKind::associationRequest:
    return 0;
  case StationManagementFrameKind::disassociation:
    return 10;
  case StationManagementFrameKind::blockAckAction:
    return 13;
  case StationManagementFrameKind::none:
    return 0xff;
  }
  return 0xff;
}

constexpr Mt7921RuntimeCommand kRocCommand{Mt7921RuntimeCommandKind::unified,
                                           0x27, false};
constexpr std::uint8_t kRocEvent = 0x27;
constexpr std::uint16_t kRocAcquireTag = 0;
constexpr std::uint16_t kRocAbortTag = 1;
constexpr std::uint8_t kRocJoinRequest = 0;
constexpr std::size_t kRocPayloadHeaderSize = 4;
constexpr std::size_t kRocAcquireTlvSize = 24;
constexpr std::size_t kRocAbortTlvSize = 12;
constexpr std::size_t kRocGrantTlvSize = 20;

void write16(std::span<std::byte> bytes, std::size_t offset,
             std::uint16_t value) noexcept {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void write32(std::span<std::byte> bytes, std::size_t offset,
             std::uint32_t value) noexcept {
  for (std::size_t index = 0; index < 4; ++index) {
    bytes[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

std::uint16_t read16(std::span<const std::byte> bytes,
                     std::size_t offset) noexcept {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

std::uint8_t encodedBand(RadioBand band) noexcept {
  switch (band) {
  case RadioBand::band2GHz:
    return 1;
  case RadioBand::band5GHz:
    return 2;
  case RadioBand::band6GHz:
    return 3;
  }
  return 0;
}

std::optional<Mt7921BlockAckActionTransmission>
blockAckTransmission(std::span<const std::byte> frame,
                     std::uint8_t packetIdentifier,
                     std::uint64_t baselineSequence) noexcept {
  constexpr std::uint8_t kBlockAckCategory = 3;
  constexpr std::uint8_t kAddBlockAckRequest = 0;
  constexpr std::uint8_t kAddBlockAckResponse = 1;
  constexpr std::size_t kFixedActionSize = 33;
  constexpr std::uint8_t kExtensionElement = 159;
  if (frame.size() < kFixedActionSize ||
      std::to_integer<std::uint8_t>(frame[24]) != kBlockAckCategory) {
    return std::nullopt;
  }
  const std::uint8_t action = std::to_integer<std::uint8_t>(frame[25]);
  if (action != kAddBlockAckRequest && action != kAddBlockAckResponse) {
    return std::nullopt;
  }

  const std::size_t parametersOffset = action == kAddBlockAckRequest ? 27 : 29;
  const std::uint16_t parameters = read16(frame, parametersOffset);
  Mt7921BlockAckActionTransmission output{
      .action = action == kAddBlockAckRequest
                    ? Mt7921BlockAckActionType::request
                    : Mt7921BlockAckActionType::response,
      .baselineSequence = baselineSequence,
      .frameSequenceNumber =
          static_cast<std::uint16_t>(read16(frame, 22) >> 4U),
      .statusCode = static_cast<std::uint16_t>(
          action == kAddBlockAckResponse ? read16(frame, 27) : 0),
      .startingSequenceNumber = static_cast<std::uint16_t>(
          action == kAddBlockAckRequest ? read16(frame, 31) >> 4U : 0),
      .windowSize = static_cast<std::uint16_t>(parameters >> 6U),
      .packetIdentifier = packetIdentifier,
      .dialogToken = std::to_integer<std::uint8_t>(frame[26]),
      .trafficIdentifier =
          static_cast<std::uint8_t>((parameters >> 2U) & 0x0fU),
      .amsduSupported = (parameters & 1U) != 0,
  };
  if (frame.size() == kFixedActionSize + 3 &&
      std::to_integer<std::uint8_t>(frame[kFixedActionSize]) ==
          kExtensionElement &&
      std::to_integer<std::uint8_t>(frame[kFixedActionSize + 1]) == 1) {
    output.extensionData =
        std::to_integer<std::uint8_t>(frame[kFixedActionSize + 2]);
    output.extensionPresent = true;
  }
  return output;
}

} // namespace

Mt7921StationJoinController::Mt7921StationJoinController(
    RuntimeMcuCommandTransport &commandTransport,
    RuntimeMcuEventTransport &eventTransport, std::uint8_t bssIndex) noexcept
    : commandTransport_(commandTransport), eventTransport_(eventTransport),
      bssIndex_(bssIndex) {}

std::error_code Mt7921StationJoinController::acquireJoin(Channel channel) {
  if (!isManagedStationChannel(channel) || bssIndex_ >= 4) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (active_) {
    if (const auto error = releaseJoin()) {
      return error;
    }
  }

  const std::uint8_t token = nextToken();
  std::array<std::byte, kRocPayloadHeaderSize + kRocAcquireTlvSize> payload{};
  constexpr std::size_t tlv = kRocPayloadHeaderSize;
  write16(payload, tlv, kRocAcquireTag);
  write16(payload, tlv + 2, kRocAcquireTlvSize);
  payload[tlv + 4] = static_cast<std::byte>(bssIndex_);
  payload[tlv + 5] = static_cast<std::byte>(token);
  payload[tlv + 6] = static_cast<std::byte>(channel.number);
  payload[tlv + 8] = static_cast<std::byte>(encodedBand(channel.band));
  payload[tlv + 10] = static_cast<std::byte>(channel.number);
  payload[tlv + 12] = std::byte{0};
  payload[tlv + 13] = static_cast<std::byte>(channel.number);
  payload[tlv + 15] = static_cast<std::byte>(kRocJoinRequest);
  write32(payload, tlv + 16, kJoinDurationMilliseconds);
  payload[tlv + 20] = std::byte{0xff};

  OwnedMcuResponse event;
  const auto error = eventTransport_.executeRuntimeAndWaitForUnsolicited(
      kRocCommand, payload, kRocEvent, event);
  if (error) {
    (void)abortToken(token);
    return error;
  }

  constexpr std::size_t grant = kRocPayloadHeaderSize;
  if (event.payload.size() < grant + kRocGrantTlvSize ||
      read16(event.payload, grant) != kRocAcquireTag ||
      read16(event.payload, grant + 2) != kRocGrantTlvSize ||
      std::to_integer<std::uint8_t>(event.payload[grant + 4]) != bssIndex_ ||
      std::to_integer<std::uint8_t>(event.payload[grant + 5]) != token ||
      std::to_integer<std::uint8_t>(event.payload[grant + 6]) != 0 ||
      std::to_integer<std::uint8_t>(event.payload[grant + 7]) !=
          channel.number ||
      std::to_integer<std::uint8_t>(event.payload[grant + 9]) !=
          encodedBand(channel.band) ||
      std::to_integer<std::uint8_t>(event.payload[grant + 13]) !=
          kRocJoinRequest) {
    (void)abortToken(token);
    return std::make_error_code(std::errc::bad_message);
  }

  token_ = token;
  active_ = true;
  os_log(OS_LOG_DEFAULT,
         "AlfaUsbDriver: station ROC grant token=%u channel=%u band=%u",
         static_cast<unsigned>(token), static_cast<unsigned>(channel.number),
         static_cast<unsigned>(encodedBand(channel.band)));
  return {};
}

std::error_code Mt7921StationJoinController::releaseJoin() {
  if (!active_) {
    return {};
  }
  const auto error = abortToken(token_);
  if (!error) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: station ROC aborted token=%u",
           static_cast<unsigned>(token_));
    active_ = false;
  }
  return error;
}

std::uint8_t Mt7921StationJoinController::nextToken() noexcept {
  ++token_;
  if (token_ == 0) {
    ++token_;
  }
  return token_;
}

std::error_code Mt7921StationJoinController::abortToken(std::uint8_t token) {
  std::array<std::byte, kRocPayloadHeaderSize + kRocAbortTlvSize> payload{};
  constexpr std::size_t tlv = kRocPayloadHeaderSize;
  write16(payload, tlv, kRocAbortTag);
  write16(payload, tlv + 2, kRocAbortTlvSize);
  payload[tlv + 4] = static_cast<std::byte>(bssIndex_);
  payload[tlv + 5] = static_cast<std::byte>(token);
  payload[tlv + 6] = std::byte{0xff};
  return commandTransport_.executeRuntime(kRocCommand, payload, nullptr);
}

Mt7921StationManagementTransmitter::Mt7921StationManagementTransmitter(
    Mt7921RadioController &radio, Mt7921DataPacketSink &sink,
    std::uint16_t peerWcid, StationManagementChannelAccess &channelAccess,
    Mt7921TxStatusSource *statusSource) noexcept
    : radio_(radio), sink_(sink), peerWcid_(peerWcid),
      channelAccess_(channelAccess), statusSource_(statusSource) {}

std::error_code Mt7921StationManagementTransmitter::transmitManagementFrame(
    Channel channel, StationManagementFrameKind kind,
    std::span<const std::byte> frame) {
  const bool peerWcidInvalid =
      kind != StationManagementFrameKind::probeRequest &&
      (peerWcid_ == Mt7921StationResourceLayout::kGlobalManagementWcid ||
       peerWcid_ > Mt7921StationResourceLayout::kMaximumPeerWcid);
  if (!isManagedStationChannel(channel) || !frameMatchesKind(frame, kind) ||
      peerWcidInvalid) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  const bool requiresJoin =
      kind == StationManagementFrameKind::authenticationRequest ||
      kind == StationManagementFrameKind::associationRequest;
  if (requiresJoin) {
    if (const auto error = channelAccess_.acquireJoin(channel)) {
      return error;
    }
  }

  const std::uint8_t packetIdentifier = nextPacketIdentifier();
  std::uint64_t baselineSequence = 0;
  if (statusSource_ != nullptr) {
    Mt7921TxStatusSnapshot previous;
    if (statusSource_->copyTxStatus(packetIdentifier, previous)) {
      baselineSequence = previous.sequence;
    }
  }

  const Mt7921TxRate managementRate =
      channel.band == RadioBand::band5GHz
          ? Mt7921TxRate{Mt7921TxPhyMode::ofdm, 11, 1}
          : Mt7921TxRate{Mt7921TxPhyMode::cck, 0, 1};
  const Mt7921InjectionOptions options{
      .channel = channel,
      .rate = managementRate,
      .bandwidth = Mt7921TxBandwidth::mhz20,
      .guardInterval = Mt7921TxGuardInterval::ns800,
      .retryLimit = 3,
      .packetIdentifier = packetIdentifier,
      .wirelessClientIndex =
          kind == StationManagementFrameKind::probeRequest
              ? Mt7921StationResourceLayout::kGlobalManagementWcid
              : peerWcid_,
      .requestAcknowledgement =
          kind != StationManagementFrameKind::probeRequest,
      .requestTxStatus = true,
      .preserveSequenceNumber = true,
  };
  auto encoded = Mt7921TxwiEncoder::encode(frame, options);
  if (!encoded) {
    if (requiresJoin) {
      (void)channelAccess_.releaseJoin();
    }
    return std::make_error_code(std::errc::invalid_argument);
  }
  const auto error = radio_.transmitStationManagementPacket(
      channel, encoded.queue, encoded.usbPacket, sink_);
  if (error && requiresJoin) {
    (void)channelAccess_.releaseJoin();
  }
  while (receiptLock_.test_and_set(std::memory_order_acquire)) {
  }
  if (error) {
    latestReceipt_.reset();
  } else {
    latestReceipt_ = StationManagementTransmitReceipt{
        .packetIdentifier = packetIdentifier,
        .baselineSequence = baselineSequence,
        .acknowledgementRequired =
            kind != StationManagementFrameKind::probeRequest,
        .tracked = statusSource_ != nullptr,
    };
  }
  receiptLock_.clear(std::memory_order_release);
  if (!error && kind == StationManagementFrameKind::blockAckAction &&
      statusSource_ != nullptr) {
    if (const auto transmission =
            blockAckTransmission(frame, packetIdentifier, baselineSequence)) {
      statusSource_->observedBlockAckActionTransmission(*transmission);
    }
  }
  return error;
}

std::optional<StationManagementTransmitReceipt>
Mt7921StationManagementTransmitter::latestTransmitReceipt() const noexcept {
  while (receiptLock_.test_and_set(std::memory_order_acquire)) {
  }
  const auto receipt = latestReceipt_;
  receiptLock_.clear(std::memory_order_release);
  return receipt;
}

std::error_code
Mt7921StationManagementTransmitter::completeManagementExchange() {
  return channelAccess_.releaseJoin();
}

bool Mt7921StationManagementTransmitter::frameMatchesKind(
    std::span<const std::byte> frame,
    StationManagementFrameKind kind) noexcept {
  if (frame.size() < 24 || kind == StationManagementFrameKind::none) {
    return false;
  }
  const std::uint16_t control = read16(frame);
  if ((control & 0x000fU) != 0 || ((control >> 2U) & 0x03U) != 0 ||
      (control & 0x4300U) != 0) {
    return false;
  }
  return ((control >> 4U) & 0x0fU) == expectedSubtype(kind);
}

std::uint8_t
Mt7921StationManagementTransmitter::nextPacketIdentifier() noexcept {
  const std::uint16_t sequence =
      packetIdentifierSequence_.fetch_add(1, std::memory_order_acq_rel);
  return static_cast<std::uint8_t>((sequence % 125U) + 3U);
}

} // namespace alfa
