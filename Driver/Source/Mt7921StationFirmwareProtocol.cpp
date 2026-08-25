#include "Mt7921StationFirmwareProtocol.hpp"

#include <algorithm>
#include <limits>
#include <span>

namespace alfa {
namespace {

constexpr std::uint16_t kMaximumAssociationIdentifier = 2007;
constexpr std::uint16_t kLegacyRateMask = 0x0fff;
constexpr std::uint32_t kConnectionInfrastructureStation =
    (1U << 0U) | (1U << 16U);
constexpr std::uint32_t kConnectionInfrastructureAccessPoint =
    (1U << 1U) | (1U << 16U);

constexpr std::uint8_t kConnectionDisconnected = 0;
constexpr std::uint8_t kConnectionPortSecure = 2;

constexpr std::uint8_t kStationInfoNone = 0;
constexpr std::uint8_t kStationInfoAssociated = 2;
constexpr std::uint8_t kPhyModeA = 1U << 0U;
constexpr std::uint8_t kPhyModeBAndG = (1U << 1U) | (1U << 2U);
constexpr std::uint8_t kPhyModeGn = 1U << 3U;
constexpr std::uint8_t kPhyModeAn = 1U << 4U;
constexpr std::uint8_t kPhyModeAc = 1U << 5U;
constexpr std::uint8_t kPhyModeAx2GHz = 1U << 6U;
constexpr std::uint8_t kPhyModeAx5GHz = 1U << 7U;
constexpr std::uint8_t kPhyTypeHrDsssAndErp = (1U << 0U) | (1U << 1U);
constexpr std::uint8_t kPhyTypeOfdm = 1U << 3U;
constexpr std::uint8_t kPhyTypeHt = 1U << 4U;
constexpr std::uint8_t kPhyTypeVht = 1U << 5U;
constexpr std::uint8_t kPhyTypeHe = 1U << 6U;

constexpr std::uint16_t kBssBasicTag = 0;
constexpr std::uint16_t kBssRlmTag = 2;
constexpr std::uint16_t kBssColorTag = 4;
constexpr std::uint16_t kBssHeBasicTag = 5;
constexpr std::uint16_t kBssQosTag = 15;
constexpr std::uint16_t kStationBasicTag = 0;
constexpr std::uint16_t kStationRateAdaptationTag = 1;
constexpr std::uint16_t kStationHtTag = 9;
constexpr std::uint16_t kStationVhtTag = 10;
constexpr std::uint16_t kStationHeTag = 14;
constexpr std::uint16_t kStationHardwareAmsduTag = 15;
constexpr std::uint16_t kStationHeV2Tag = 25;
constexpr std::uint16_t kStationBlockAckTag = 6;
constexpr std::uint16_t kStationStateTag = 7;
constexpr std::uint16_t kStationWtblTag = 13;
constexpr std::uint16_t kStationKeyV2Tag = 17;
constexpr std::uint16_t kStationPhyTag = 0x15;
constexpr std::uint16_t kWtblGenericTag = 0;
constexpr std::uint16_t kWtblRxTag = 1;
constexpr std::uint16_t kWtblHtTag = 2;
constexpr std::uint16_t kWtblVhtTag = 3;
constexpr std::uint16_t kWtblBlockAckTag = 8;
constexpr std::uint16_t kWtblHeaderTranslationTag = 6;
constexpr std::uint16_t kWtblSmpsTag = 13;

constexpr std::size_t kBssHeaderSize = 4;
constexpr std::size_t kBssBasicSize = 32;
constexpr std::size_t kBssRlmSize = 16;
constexpr std::size_t kBssHeBasicSize = 16;
constexpr std::size_t kBssColorSize = 8;
constexpr std::size_t kBssQosSize = 8;
constexpr std::size_t kStationHeaderSize = 8;
constexpr std::size_t kStationBasicSize = 20;
constexpr std::size_t kStationHtSize = 8;
constexpr std::size_t kStationVhtSize = 16;
constexpr std::size_t kStationHeSize = 28;
constexpr std::size_t kStationHardwareAmsduSize = 8;
constexpr std::size_t kStationHeV2Size = 28;
constexpr std::size_t kStationBlockAckSize = 12;
constexpr std::size_t kStationPhySize = 12;
constexpr std::size_t kStationRateAdaptationSize = 16;
constexpr std::size_t kStationStateSize = 12;
constexpr std::size_t kStationWtblHeaderSize = 4;
constexpr std::size_t kWtblRequestHeaderSize = 8;
constexpr std::size_t kWtblGenericSize = 20;
constexpr std::size_t kWtblRxSize = 12;
constexpr std::size_t kWtblHtSize = 12;
constexpr std::size_t kWtblVhtSize = 12;
constexpr std::size_t kWtblBlockAckSize = 32;
constexpr std::size_t kWtblHeaderTranslationSize = 8;
constexpr std::size_t kWtblSmpsSize = 8;
constexpr std::size_t kStationSecuritySize = 80;
constexpr std::size_t kSecurityKeySize = 36;
constexpr std::uint8_t kCipherAesCcmp = 5;
constexpr std::uint8_t kBlockAckOriginator = 1;
constexpr std::uint8_t kBlockAckRecipient = 2;

Mt7921RadioCommand command(std::size_t payloadSize) {
  return {
      .command =
          {
              .kind = Mt7921RuntimeCommandKind::unified,
              .identifier = 0x03,
              .query = false,
          },
      .payload = std::vector<std::byte>(payloadSize),
      .expectsResponse = true,
  };
}

void write16(std::span<std::byte> output, std::size_t offset,
             std::uint16_t value) noexcept {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void write32(std::span<std::byte> output, std::size_t offset,
             std::uint32_t value) noexcept {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8U);
  output[offset + 2] = static_cast<std::byte>(value >> 16U);
  output[offset + 3] = static_cast<std::byte>(value >> 24U);
}

void writeAddress(std::span<std::byte> output, std::size_t offset,
                  const MacAddress &address) noexcept {
  std::transform(
      address.bytes.begin(), address.bytes.end(), output.begin() + offset,
      [](std::uint8_t value) { return static_cast<std::byte>(value); });
}

bool isUnicast(const MacAddress &address) noexcept {
  const bool allZero = std::ranges::all_of(
      address.bytes, [](std::uint8_t value) { return value == 0; });
  return !allZero && (address.bytes[0] & 1U) == 0;
}

bool validTarget(const StationFirmwareTarget &target) noexcept {
  const bool validRateBand = target.channel.band != RadioBand::band5GHz ||
                             (target.supportedRateMask & 0x000fU) == 0;
  const StationChannelDefinition channelDefinition =
      target.channelDefinition.centerChannel == 0
          ? stationChannelDefinition(target.channel)
          : target.channelDefinition;
  const bool matchingChannel =
      channelDefinition.primary.number == target.channel.number &&
      channelDefinition.primary.band == target.channel.band;
  const bool validHt =
      !target.htSupported ||
      std::ranges::any_of(target.htMcsReceiveMask,
                          [](std::uint8_t mask) { return mask != 0; });
  const bool validVht =
      !target.vhtSupported ||
      (target.htSupported && target.channel.band == RadioBand::band5GHz &&
       target.vhtReceiveMcsMap != 0xffff && target.vhtTransmitMcsMap != 0xffff);
  const bool validHeBand =
      (target.channel.band == RadioBand::band2GHz && target.htSupported) ||
      (target.channel.band == RadioBand::band5GHz && target.vhtSupported);
  const bool validHe =
      !target.heSupported ||
      (validHeBand && target.heReceiveMcsMap80 != 0xffff &&
       target.heTransmitMcsMap80 != 0xffff && target.heRtsThreshold <= 1023 &&
       target.heDefaultPeDuration <= 7 && target.heBssColor <= 63 &&
       (!target.heBssColorEnabled || target.heBssColor != 0));
  return isManagedStationChannel(target.channel) && matchingChannel &&
         isManagedStationChannelDefinition(channelDefinition) &&
         validRateBand && validHt && validVht && validHe &&
         isUnicast(target.stationAddress) && isUnicast(target.bssid) &&
         target.stationAddress.bytes != target.bssid.bytes &&
         target.beaconInterval != 0 && target.dtimPeriod != 0 &&
         target.basicRateMask != 0 && target.supportedRateMask != 0 &&
         (target.basicRateMask & ~kLegacyRateMask) == 0 &&
         (target.supportedRateMask & ~kLegacyRateMask) == 0 &&
         (target.basicRateMask & ~target.supportedRateMask) == 0;
}

std::uint16_t firmwareLegacyRates(std::uint16_t rateMask) noexcept {
  const std::uint16_t cck = rateMask & 0x000fU;
  const std::uint16_t ofdm = static_cast<std::uint16_t>((rateMask >> 4U) << 6U);
  return static_cast<std::uint16_t>(cck | ofdm);
}

std::uint16_t firmwareBasicRates(const StationFirmwareTarget &target) noexcept {
  return target.channel.band == RadioBand::band5GHz
             ? static_cast<std::uint16_t>(target.basicRateMask >> 4U)
             : target.basicRateMask;
}

std::uint8_t bssPhyMode(const StationFirmwareTarget &target) noexcept {
  std::uint8_t mode =
      target.channel.band == RadioBand::band5GHz ? kPhyModeA : kPhyModeBAndG;
  if (target.htSupported) {
    mode |=
        target.channel.band == RadioBand::band5GHz ? kPhyModeAn : kPhyModeGn;
  }
  if (target.vhtSupported) {
    mode |= kPhyModeAc;
  }
  if (target.heSupported) {
    mode |= target.channel.band == RadioBand::band2GHz ? kPhyModeAx2GHz
                                                       : kPhyModeAx5GHz;
  }
  return mode;
}

std::uint8_t stationPhyType(const StationFirmwareTarget &target) noexcept {
  std::uint8_t type = target.channel.band == RadioBand::band5GHz
                          ? kPhyTypeOfdm
                          : kPhyTypeHrDsssAndErp;
  if (target.htSupported) {
    type |= kPhyTypeHt;
  }
  if (target.vhtSupported) {
    type |= kPhyTypeVht;
  }
  if (target.heSupported) {
    type |= kPhyTypeHe;
  }
  return type;
}

std::uint8_t firmwareBand(RadioBand band) noexcept {
  switch (band) {
  case RadioBand::band2GHz:
    return 0;
  case RadioBand::band5GHz:
    return 1;
  case RadioBand::band6GHz:
    return 3;
  }
  return 0;
}

std::uint8_t firmwareBandwidth(ChannelWidth width) noexcept {
  switch (width) {
  case ChannelWidth::mhz20:
    return 0;
  case ChannelWidth::mhz40:
    return 1;
  case ChannelWidth::mhz80:
    return 2;
  }
  return 0;
}

std::uint32_t heCapability(const StationFirmwareTarget &target) noexcept {
  const auto &mac = target.heMacCapabilities;
  const auto &phy = target.hePhyCapabilities;
  std::uint32_t capability = 0;
  capability |= (mac[0] & 0x01U) != 0 ? 1U << 0U : 0;
  capability |= (mac[4] & 0x04U) != 0 ? 1U << 1U : 0;
  capability |= (mac[2] & 0x08U) != 0 ? 1U << 2U : 0;
  capability |= (mac[3] & 0x02U) != 0 ? 1U << 3U : 0;
  capability |= (mac[4] & 0x40U) != 0 ? 1U << 4U : 0;
  capability |= (phy[1] & 0x20U) != 0 ? 1U << 6U : 0;
  capability |= (phy[9] & 0x02U) != 0 ? 1U << 7U : 0;
  capability |= (phy[6] & 0x20U) != 0 ? 1U << 8U : 0;
  capability |= (phy[2] & 0x04U) != 0 ? 1U << 9U : 0;
  capability |= (phy[2] & 0x08U) != 0 ? 1U << 10U : 0;
  capability |= (phy[7] & 0x20U) != 0 ? 1U << 11U : 0;
  capability |= (phy[7] & 0x40U) != 0 ? 1U << 12U : 0;
  capability |= (phy[1] & 0x40U) != 0 ? 1U << 13U : 0;
  capability |= (phy[7] & 0x04U) != 0 ? 1U << 14U : 0;
  capability |= (phy[8] & 0x10U) != 0 ? 1U << 15U : 0;
  capability |= (phy[8] & 0x01U) != 0 ? 1U << 16U : 0;
  capability |= (phy[2] & 0x02U) != 0 ? 1U << 17U : 0;
  capability |= (phy[0] & 0x60U) != 0 ? 1U << 18U : 0;
  capability |= (phy[9] & 0x04U) != 0 ? 1U << 19U : 0;
  capability |= (phy[9] & 0x08U) != 0 ? 1U << 20U : 0;
  return capability;
}

std::uint8_t peerConnectionState(Mt7921StationPeerState state) noexcept {
  switch (state) {
  case Mt7921StationPeerState::removed:
    return kConnectionDisconnected;
  case Mt7921StationPeerState::connected:
  case Mt7921StationPeerState::portSecure:
    // An enabled host-managed peer must use the firmware's PORT_SECURE state.
    // WPA controlled-port authorization is tracked separately by the driver.
    return kConnectionPortSecure;
  }
  return kConnectionDisconnected;
}

} // namespace

bool Mt7921StationFirmwareProtocol::validResourceLayout(
    const Mt7921StationResourceLayout &resources) noexcept {
  const std::uint16_t expectedBroadcastWcid = static_cast<std::uint16_t>(
      Mt7921StationResourceLayout::kReservedWcid - resources.bssIndex);
  return resources.bssIndex < 4 && resources.omacIndex < 4 &&
         resources.hardwareBssIndex < 4 && resources.bandIndex == 0 &&
         resources.wmmIndex < 4 &&
         resources.broadcastWcid == expectedBroadcastWcid &&
         resources.peerWcid !=
             Mt7921StationResourceLayout::kGlobalManagementWcid &&
         resources.peerWcid <= Mt7921StationResourceLayout::kMaximumPeerWcid &&
         resources.broadcastWcid != resources.peerWcid;
}

std::error_code Mt7921StationFirmwareProtocol::bssUpdate(
    const StationFirmwareTarget &target,
    const Mt7921StationResourceLayout &resources, Mt7921StationBssState state,
    Mt7921RadioCommand &output) {
  output = {};
  if (!validTarget(target) || !validResourceLayout(resources)) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  const bool associated = state == Mt7921StationBssState::associated;
  const bool active = state != Mt7921StationBssState::removed;
  const std::size_t payloadSize =
      kBssHeaderSize + kBssBasicSize + (associated ? kBssQosSize : 0);
  output = {
      .command =
          {
              .kind = Mt7921RuntimeCommandKind::unified,
              .identifier = 0x02,
              .query = false,
          },
      .payload = std::vector<std::byte>(payloadSize),
      .expectsResponse = true,
  };

  output.payload[0] = static_cast<std::byte>(resources.bssIndex);
  constexpr std::size_t basic = kBssHeaderSize;
  write16(output.payload, basic, kBssBasicTag);
  write16(output.payload, basic + 2, kBssBasicSize);
  output.payload[basic + 4] = static_cast<std::byte>(active ? 1U : 0U);
  output.payload[basic + 5] = static_cast<std::byte>(resources.omacIndex);
  output.payload[basic + 6] =
      static_cast<std::byte>(resources.hardwareBssIndex);
  output.payload[basic + 7] = static_cast<std::byte>(resources.bandIndex);
  write32(output.payload, basic + 8, kConnectionInfrastructureStation);
  output.payload[basic + 12] = static_cast<std::byte>(associated ? 0U : 1U);
  output.payload[basic + 13] = static_cast<std::byte>(resources.wmmIndex);
  if (associated) {
    writeAddress(output.payload, basic + 14, target.bssid);
  }
  write16(output.payload, basic + 20, resources.broadcastWcid);
  write16(output.payload, basic + 26, resources.broadcastWcid);
  if (associated) {
    write16(output.payload, basic + 22, target.beaconInterval);
    output.payload[basic + 24] = static_cast<std::byte>(target.dtimPeriod);
    output.payload[basic + 25] = static_cast<std::byte>(bssPhyMode(target));
    write16(output.payload, basic + 28, stationPhyType(target));
  }

  if (associated) {
    constexpr std::size_t qos = kBssHeaderSize + kBssBasicSize;
    write16(output.payload, qos, kBssQosTag);
    write16(output.payload, qos + 2, kBssQosSize);
    output.payload[qos + 4] =
        static_cast<std::byte>(target.qosEnabled ? 1U : 0U);
  }
  return {};
}

std::error_code Mt7921StationFirmwareProtocol::heBssUpdate(
    const StationFirmwareTarget &target,
    const Mt7921StationResourceLayout &resources, bool associated,
    Mt7921RadioCommand &output) {
  output = {};
  if (!validTarget(target) || !target.heSupported ||
      !validResourceLayout(resources)) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  output = {
      .command =
          {
              .kind = Mt7921RuntimeCommandKind::unified,
              .identifier = 0x02,
              .query = false,
          },
      .payload = std::vector<std::byte>(kBssHeaderSize + kBssHeBasicSize +
                                        kBssColorSize),
      .expectsResponse = true,
  };
  output.payload[0] = static_cast<std::byte>(resources.bssIndex);

  constexpr std::size_t he = kBssHeaderSize;
  write16(output.payload, he, kBssHeBasicTag);
  write16(output.payload, he + 2, kBssHeBasicSize);
  write16(output.payload, he + 4, target.heRtsThreshold);
  output.payload[he + 6] = static_cast<std::byte>(target.heDefaultPeDuration);
  constexpr std::uint16_t kLocalTwoStreamMcsMap = 0xfffa;
  write16(output.payload, he + 8, kLocalTwoStreamMcsMap);

  constexpr std::size_t color = kBssHeaderSize + kBssHeBasicSize;
  write16(output.payload, color, kBssColorTag);
  write16(output.payload, color + 2, kBssColorSize);
  const bool colorEnabled = associated && target.heBssColorEnabled;
  output.payload[color + 4] = static_cast<std::byte>(colorEnabled ? 1U : 0U);
  output.payload[color + 5] =
      static_cast<std::byte>(colorEnabled ? target.heBssColor : 0U);
  return {};
}

std::error_code Mt7921StationFirmwareProtocol::channelContextUpdate(
    const StationFirmwareTarget &target,
    const Mt7921StationResourceLayout &resources, Mt7921RadioCommand &output) {
  output = {};
  if (!validTarget(target) || !validResourceLayout(resources)) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  const StationChannelDefinition channelDefinition =
      target.channelDefinition.centerChannel == 0
          ? stationChannelDefinition(target.channel)
          : target.channelDefinition;
  output = {
      .command =
          {
              .kind = Mt7921RuntimeCommandKind::unified,
              .identifier = 0x02,
              .query = false,
          },
      .payload = std::vector<std::byte>(kBssHeaderSize + kBssRlmSize),
      .expectsResponse = true,
  };

  output.payload[0] = static_cast<std::byte>(resources.bssIndex);
  constexpr std::size_t rlm = kBssHeaderSize;
  write16(output.payload, rlm, kBssRlmTag);
  write16(output.payload, rlm + 2, kBssRlmSize);
  output.payload[rlm + 4] =
      static_cast<std::byte>(channelDefinition.primary.number);
  output.payload[rlm + 5] =
      static_cast<std::byte>(channelDefinition.centerChannel);
  output.payload[rlm + 7] =
      static_cast<std::byte>(firmwareBandwidth(channelDefinition.width));
  output.payload[rlm + 8] = std::byte{2};
  output.payload[rlm + 9] = std::byte{3};
  output.payload[rlm + 10] = std::byte{1};
  output.payload[rlm + 11] = static_cast<std::byte>(
      channelDefinition.width == ChannelWidth::mhz20 ? 0U : 4U);
  if (channelDefinition.primary.number < channelDefinition.centerChannel) {
    output.payload[rlm + 12] = std::byte{1};
  } else if (channelDefinition.primary.number >
             channelDefinition.centerChannel) {
    output.payload[rlm + 12] = std::byte{3};
  }
  output.payload[rlm + 13] =
      static_cast<std::byte>(firmwareBand(channelDefinition.primary.band));
  return {};
}

std::error_code Mt7921StationFirmwareProtocol::peerUpdate(
    const StationFirmwareTarget &target,
    const Mt7921StationResourceLayout &resources, Mt7921StationPeerState state,
    std::uint16_t associationIdentifier, bool newly,
    Mt7921RadioCommand &output) {
  output = {};
  if (!validTarget(target) || !validResourceLayout(resources) ||
      associationIdentifier > kMaximumAssociationIdentifier ||
      (state == Mt7921StationPeerState::portSecure &&
       associationIdentifier == 0)) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  const bool removed = state == Mt7921StationPeerState::removed;
  const std::size_t enabledPayloadSize =
      kStationHeaderSize + kStationBasicSize + kStationPhySize +
      kStationRateAdaptationSize + kStationStateSize + kStationWtblHeaderSize +
      kWtblRequestHeaderSize + kWtblGenericSize + kWtblRxSize +
      kWtblHeaderTranslationSize + kWtblSmpsSize +
      (target.htSupported
           ? kStationHtSize + kStationHardwareAmsduSize + kWtblHtSize
           : 0) +
      (target.vhtSupported ? kStationVhtSize + kWtblVhtSize : 0) +
      (target.heSupported ? kStationHeSize + kStationHeV2Size : 0);
  constexpr std::size_t removedPayloadSize =
      kStationHeaderSize + kStationBasicSize + kStationWtblHeaderSize +
      kWtblRequestHeaderSize;
  output = command(removed ? removedPayloadSize : enabledPayloadSize);

  output.payload[0] = static_cast<std::byte>(resources.bssIndex);
  output.payload[1] = static_cast<std::byte>(resources.peerWcid & 0xffU);
  write16(output.payload, 2,
          removed
              ? 2
              : static_cast<std::uint16_t>(5 + (target.htSupported ? 1 : 0) +
                                           (target.htSupported ? 1 : 0) +
                                           (target.vhtSupported ? 1 : 0) +
                                           (target.heSupported ? 2 : 0)));
  output.payload[4] = std::byte{1};
  output.payload[5] = static_cast<std::byte>(resources.omacIndex);
  output.payload[6] =
      static_cast<std::byte>((resources.peerWcid >> 8U) & 0x07U);

  std::size_t offset = kStationHeaderSize;
  write16(output.payload, offset, kStationBasicTag);
  write16(output.payload, offset + 2, kStationBasicSize);
  write32(output.payload, offset + 4, kConnectionInfrastructureAccessPoint);
  output.payload[offset + 8] =
      static_cast<std::byte>(peerConnectionState(state));
  output.payload[offset + 9] =
      static_cast<std::byte>(target.qosEnabled ? 1U : 0U);
  write16(output.payload, offset + 10, associationIdentifier);
  writeAddress(output.payload, offset + 12, target.bssid);
  write16(output.payload, offset + 18,
          static_cast<std::uint16_t>(1U | ((!removed && newly) ? 2U : 0U)));
  offset += kStationBasicSize;

  if (!removed) {
    if (target.htSupported) {
      write16(output.payload, offset, kStationHtTag);
      write16(output.payload, offset + 2, kStationHtSize);
      write16(output.payload, offset + 4, target.htCapabilities);
      offset += kStationHtSize;
    }

    if (target.vhtSupported) {
      write16(output.payload, offset, kStationVhtTag);
      write16(output.payload, offset + 2, kStationVhtSize);
      write32(output.payload, offset + 4, target.vhtCapabilities);
      write16(output.payload, offset + 8, target.vhtReceiveMcsMap);
      write16(output.payload, offset + 10, target.vhtTransmitMcsMap);
      offset += kStationVhtSize;
    }

    if (target.htSupported) {
      write16(output.payload, offset, kStationHardwareAmsduTag);
      write16(output.payload, offset + 2, kStationHardwareAmsduSize);
      output.payload[offset + 4] = std::byte{8};
      output.payload[offset + 5] = static_cast<std::byte>(
          target.vhtSupported && (target.vhtCapabilities & 0x03U) != 0U ? 1U
                                                                        : 0U);
      output.payload[offset + 6] = std::byte{1};
      offset += kStationHardwareAmsduSize;
    }

    if (target.heSupported) {
      write16(output.payload, offset, kStationHeTag);
      write16(output.payload, offset + 2, kStationHeSize);
      write32(output.payload, offset + 4, heCapability(target));
      output.payload[offset + 8] =
          static_cast<std::byte>((target.heMacCapabilities[1] & 0x0cU) >> 2U);
      output.payload[offset + 9] =
          static_cast<std::byte>((target.heMacCapabilities[3] & 0x18U) >> 3U);
      output.payload[offset + 10] =
          static_cast<std::byte>((target.hePhyCapabilities[0] & 0xfeU) >> 1U);
      output.payload[offset + 11] =
          static_cast<std::byte>((target.hePhyCapabilities[1] & 0x10U) >> 4U);
      output.payload[offset + 12] =
          static_cast<std::byte>(target.hePhyCapabilities[3] & 0x03U);
      output.payload[offset + 13] =
          static_cast<std::byte>((target.hePhyCapabilities[3] & 0x04U) >> 2U);
      output.payload[offset + 14] =
          static_cast<std::byte>((target.hePhyCapabilities[3] & 0x18U) >> 3U);
      output.payload[offset + 15] =
          static_cast<std::byte>((target.hePhyCapabilities[3] & 0x20U) >> 5U);
      output.payload[offset + 16] =
          static_cast<std::byte>((target.hePhyCapabilities[8] & 0xc0U) >> 6U);
      output.payload[offset + 17] =
          static_cast<std::byte>(target.hePhyCapabilities[1] & 0x0fU);
      output.payload[offset + 18] = std::byte{2};
      write16(output.payload, offset + 20, target.heReceiveMcsMap80);
      offset += kStationHeSize;

      write16(output.payload, offset, kStationHeV2Tag);
      write16(output.payload, offset + 2, kStationHeV2Size);
      std::transform(
          target.heMacCapabilities.begin(), target.heMacCapabilities.end(),
          output.payload.begin() + offset + 4,
          [](std::uint8_t value) { return static_cast<std::byte>(value); });
      std::transform(
          target.hePhyCapabilities.begin(), target.hePhyCapabilities.end(),
          output.payload.begin() + offset + 10,
          [](std::uint8_t value) { return static_cast<std::byte>(value); });
      output.payload[offset + 21] = std::byte{2};
      write16(output.payload, offset + 22, target.heReceiveMcsMap80);
      offset += kStationHeV2Size;
    }

    write16(output.payload, offset, kStationPhyTag);
    write16(output.payload, offset + 2, kStationPhySize);
    write16(output.payload, offset + 4, firmwareBasicRates(target));
    output.payload[offset + 6] = static_cast<std::byte>(stationPhyType(target));
    output.payload[offset + 7] =
        static_cast<std::byte>(target.htAmpduParameters);
    output.payload[offset + 9] = static_cast<std::byte>(target.rcpi);
    offset += kStationPhySize;

    write16(output.payload, offset, kStationRateAdaptationTag);
    write16(output.payload, offset + 2, kStationRateAdaptationSize);
    write16(output.payload, offset + 4,
            firmwareLegacyRates(target.supportedRateMask));
    if (target.htSupported) {
      std::transform(
          target.htMcsReceiveMask.begin(), target.htMcsReceiveMask.end(),
          output.payload.begin() + offset + 6,
          [](std::uint8_t value) { return static_cast<std::byte>(value); });
    }
    offset += kStationRateAdaptationSize;

    write16(output.payload, offset, kStationStateTag);
    write16(output.payload, offset + 2, kStationStateSize);
    output.payload[offset + 8] = static_cast<std::byte>(
        associationIdentifier == 0 ? kStationInfoNone : kStationInfoAssociated);
    if (target.vhtSupported) {
      const auto width = target.channelDefinition.centerChannel == 0
                             ? ChannelWidth::mhz20
                             : target.channelDefinition.width;
      output.payload[offset + 9] =
          static_cast<std::byte>(static_cast<std::uint8_t>(width) | (1U << 4U));
    }
    offset += kStationStateSize;
  }

  const std::size_t stationWtbl = offset;
  write16(output.payload, stationWtbl, kStationWtblTag);
  const std::uint16_t stationWtblLength = static_cast<std::uint16_t>(
      kStationWtblHeaderSize + kWtblRequestHeaderSize +
      (removed ? 0
               : kWtblGenericSize + kWtblRxSize + kWtblHeaderTranslationSize +
                     kWtblSmpsSize + (target.htSupported ? kWtblHtSize : 0) +
                     (target.vhtSupported ? kWtblVhtSize : 0)));
  write16(output.payload, stationWtbl + 2, stationWtblLength);
  offset += kStationWtblHeaderSize;

  output.payload[offset] = static_cast<std::byte>(resources.peerWcid & 0xffU);
  output.payload[offset + 1] = std::byte{1};
  write16(output.payload, offset + 2,
          removed
              ? 0
              : static_cast<std::uint16_t>(4 + (target.htSupported ? 1 : 0) +
                                           (target.vhtSupported ? 1 : 0)));
  output.payload[offset + 4] =
      static_cast<std::byte>((resources.peerWcid >> 8U) & 0x07U);
  offset += kWtblRequestHeaderSize;

  if (removed) {
    return {};
  }

  write16(output.payload, offset, kWtblGenericTag);
  write16(output.payload, offset + 2, kWtblGenericSize);
  writeAddress(output.payload, offset + 4, target.bssid);
  output.payload[offset + 10] = static_cast<std::byte>(resources.omacIndex);
  output.payload[offset + 13] =
      static_cast<std::byte>(target.qosEnabled ? 1U : 0U);
  write16(output.payload, offset + 16, associationIdentifier);
  offset += kWtblGenericSize;

  write16(output.payload, offset, kWtblRxTag);
  write16(output.payload, offset + 2, kWtblRxSize);
  output.payload[offset + 5] = std::byte{1};
  output.payload[offset + 6] = std::byte{1};
  output.payload[offset + 7] = std::byte{1};
  offset += kWtblRxSize;

  write16(output.payload, offset, kWtblHeaderTranslationTag);
  write16(output.payload, offset + 2, kWtblHeaderTranslationSize);
  output.payload[offset + 4] = std::byte{1};
  output.payload[offset + 6] =
      static_cast<std::byte>(resources.receiveHeaderTranslation ? 0U : 1U);
  offset += kWtblHeaderTranslationSize;

  if (target.htSupported) {
    write16(output.payload, offset, kWtblHtTag);
    write16(output.payload, offset + 2, kWtblHtSize);
    output.payload[offset + 4] = std::byte{1};
    output.payload[offset + 5] =
        static_cast<std::byte>((target.htCapabilities & 1U) != 0 ? 1U : 0U);
    output.payload[offset + 6] =
        static_cast<std::byte>(target.htAmpduParameters & 0x03U);
    output.payload[offset + 7] =
        static_cast<std::byte>((target.htAmpduParameters >> 2U) & 0x07U);
    offset += kWtblHtSize;
  }

  if (target.vhtSupported) {
    write16(output.payload, offset, kWtblVhtTag);
    write16(output.payload, offset + 2, kWtblVhtSize);
    output.payload[offset + 4] = static_cast<std::byte>(
        (target.vhtCapabilities & (1U << 4U)) != 0 ? 1U : 0U);
    output.payload[offset + 6] = std::byte{1};
    offset += kWtblVhtSize;
  }

  write16(output.payload, offset, kWtblSmpsTag);
  write16(output.payload, offset + 2, kWtblSmpsSize);
  return {};
}

std::error_code Mt7921StationFirmwareProtocol::keyUpdate(
    const Mt7921StationResourceLayout &resources, StationTemporalKeyKind kind,
    bool install, std::uint8_t keyIndex, std::span<const std::byte> key,
    Mt7921RadioCommand &output) {
  output = {};
  if (!validResourceLayout(resources) ||
      (kind != StationTemporalKeyKind::pairwise &&
       kind != StationTemporalKeyKind::group) ||
      (install && (key.size() != 16 || keyIndex > 3)) ||
      (!install && (!key.empty() || keyIndex != 0))) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  output = command(kStationHeaderSize + kStationSecuritySize);
  const std::uint16_t wcid = kind == StationTemporalKeyKind::pairwise
                                 ? resources.peerWcid
                                 : resources.broadcastWcid;
  output.payload[0] = static_cast<std::byte>(resources.bssIndex);
  output.payload[1] = static_cast<std::byte>(wcid & 0xffU);
  write16(output.payload, 2, 1);
  output.payload[4] = std::byte{1};
  output.payload[5] = static_cast<std::byte>(resources.omacIndex);
  output.payload[6] = static_cast<std::byte>((wcid >> 8U) & 0x07U);

  constexpr std::size_t security = kStationHeaderSize;
  write16(output.payload, security, kStationKeyV2Tag);
  write16(output.payload, security + 2, install ? 8 + kSecurityKeySize : 8);
  output.payload[security + 4] = static_cast<std::byte>(install ? 0U : 1U);
  output.payload[security + 5] = static_cast<std::byte>(install ? 1U : 0U);
  if (install) {
    constexpr std::size_t cipher = security + 8;
    output.payload[cipher] = std::byte{kCipherAesCcmp};
    output.payload[cipher + 1] = std::byte{kSecurityKeySize};
    output.payload[cipher + 2] = static_cast<std::byte>(keyIndex);
    output.payload[cipher + 3] = std::byte{16};
    std::copy(key.begin(), key.end(), output.payload.begin() + cipher + 4);
  }
  return {};
}

std::error_code Mt7921StationFirmwareProtocol::blockAckUpdate(
    const StationFirmwareTarget &target,
    const Mt7921StationResourceLayout &resources,
    StationBlockAckConfiguration configuration,
    std::array<Mt7921RadioCommand, 2> &output) {
  output = {};
  if (!validTarget(target) || !validResourceLayout(resources) ||
      !target.htSupported || !target.qosEnabled ||
      configuration.trafficIdentifier > 7 || configuration.windowSize == 0 ||
      configuration.windowSize > kMaximumStationBlockAckWindowSize ||
      configuration.startingSequenceNumber > 0x0fffU) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  const bool transmit =
      configuration.direction == StationBlockAckDirection::transmit;
  const std::uint8_t type = transmit ? kBlockAckOriginator : kBlockAckRecipient;

  constexpr std::size_t wtblPayloadSize =
      kStationHeaderSize + kStationWtblHeaderSize + kWtblRequestHeaderSize +
      kWtblBlockAckSize;
  output[0] = command(wtblPayloadSize);
  output[0].payload[0] = static_cast<std::byte>(resources.bssIndex);
  output[0].payload[1] = static_cast<std::byte>(resources.peerWcid & 0xffU);
  write16(output[0].payload, 2, 1);
  output[0].payload[4] = std::byte{1};
  output[0].payload[5] = static_cast<std::byte>(resources.omacIndex);
  output[0].payload[6] =
      static_cast<std::byte>((resources.peerWcid >> 8U) & 0x07U);

  constexpr std::size_t stationWtbl = kStationHeaderSize;
  write16(output[0].payload, stationWtbl, kStationWtblTag);
  write16(output[0].payload, stationWtbl + 2,
          kStationWtblHeaderSize + kWtblRequestHeaderSize + kWtblBlockAckSize);
  constexpr std::size_t wtblRequest = stationWtbl + kStationWtblHeaderSize;
  output[0].payload[wtblRequest] =
      static_cast<std::byte>(resources.peerWcid & 0xffU);
  output[0].payload[wtblRequest + 1] = std::byte{2};
  write16(output[0].payload, wtblRequest + 2, 1);
  output[0].payload[wtblRequest + 4] =
      static_cast<std::byte>((resources.peerWcid >> 8U) & 0x07U);

  constexpr std::size_t blockAck = wtblRequest + kWtblRequestHeaderSize;
  write16(output[0].payload, blockAck, kWtblBlockAckTag);
  write16(output[0].payload, blockAck + 2, kWtblBlockAckSize);
  output[0].payload[blockAck + 4] =
      static_cast<std::byte>(configuration.trafficIdentifier);
  output[0].payload[blockAck + 5] = static_cast<std::byte>(type);
  if (transmit) {
    write16(output[0].payload, blockAck + 8,
            configuration.enabled ? configuration.startingSequenceNumber : 0);
    output[0].payload[blockAck + 10] =
        static_cast<std::byte>(configuration.enabled ? 1U : 0U);
    output[0].payload[blockAck + 11] = std::byte{0};
  } else {
    writeAddress(output[0].payload, blockAck + 14, target.bssid);
    output[0].payload[blockAck + 20] =
        static_cast<std::byte>(configuration.trafficIdentifier);
    output[0].payload[blockAck + 21] = std::byte{0};
    output[0].payload[blockAck + 22] = std::byte{1};
    output[0].payload[blockAck + 23] =
        static_cast<std::byte>(resources.bandIndex);
  }
  write16(output[0].payload, blockAck + 12,
          configuration.enabled ? configuration.windowSize : 0);

  output[1] = command(kStationHeaderSize + kStationBlockAckSize);
  output[1].payload[0] = static_cast<std::byte>(resources.bssIndex);
  output[1].payload[1] = static_cast<std::byte>(resources.peerWcid & 0xffU);
  write16(output[1].payload, 2, 1);
  output[1].payload[4] = std::byte{1};
  output[1].payload[5] = static_cast<std::byte>(resources.omacIndex);
  output[1].payload[6] =
      static_cast<std::byte>((resources.peerWcid >> 8U) & 0x07U);
  constexpr std::size_t stationBlockAck = kStationHeaderSize;
  write16(output[1].payload, stationBlockAck, kStationBlockAckTag);
  write16(output[1].payload, stationBlockAck + 2, kStationBlockAckSize);
  output[1].payload[stationBlockAck + 4] =
      static_cast<std::byte>(configuration.trafficIdentifier);
  output[1].payload[stationBlockAck + 5] = static_cast<std::byte>(type);
  output[1].payload[stationBlockAck + 6] = static_cast<std::byte>(
      configuration.enabled && configuration.amsdu ? 1U : 0U);
  output[1].payload[stationBlockAck + 7] = static_cast<std::byte>(
      configuration.enabled ? 1U << configuration.trafficIdentifier : 0U);
  write16(output[1].payload, stationBlockAck + 8,
          configuration.startingSequenceNumber);
  write16(output[1].payload, stationBlockAck + 10, configuration.windowSize);
  return {};
}

Mt7921StationFirmwareBackend::Mt7921StationFirmwareBackend(
    RuntimeMcuCommandTransport &mcu, Mt7921StationResourceLayout resources,
    StationBssRlmDiagnosticsObserver *diagnosticsObserver) noexcept
    : mcu_(mcu), resources_(resources),
      diagnosticsObserver_(diagnosticsObserver) {}

std::error_code
Mt7921StationFirmwareBackend::prepareBss(const StationFirmwareTarget &target) {
  if (bssPresent_) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  if (const auto error =
          updateBss(target, Mt7921StationBssState::preAssociation)) {
    return error;
  }
  bssPresent_ = true;

  Mt7921RadioCommand channelContext;
  auto error = Mt7921StationFirmwareProtocol::channelContextUpdate(
      target, resources_, channelContext);
  if (!error) {
    error = execute(channelContext);
    recordChannelContext(target, channelContext, error);
  }
  if (!error) {
    return {};
  }

  const auto rollbackError = updateBss(target, Mt7921StationBssState::removed);
  if (!rollbackError) {
    bssPresent_ = false;
  }
  return rollbackError ? rollbackError : error;
}

std::error_code Mt7921StationFirmwareBackend::preparePeers(
    const StationFirmwareTarget &target) {
  if (!bssPresent_ || peerPresent_) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  const auto error =
      updatePeer(target, Mt7921StationPeerState::connected, 0, true);
  if (!error) {
    peerPresent_ = true;
  }
  return error;
}

std::error_code Mt7921StationFirmwareBackend::activateAssociation(
    const StationFirmwareTarget &target, std::uint16_t associationIdentifier) {
  if (!bssPresent_ || bssAssociated_ || !peerPresent_ ||
      associationIdentifier == 0 ||
      associationIdentifier > kMaximumAssociationIdentifier) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  if (const auto error = updateBss(target, Mt7921StationBssState::associated)) {
    return error;
  }
  bssAssociated_ = true;
  if (const auto error = updatePeer(target, Mt7921StationPeerState::portSecure,
                                    associationIdentifier, false)) {
    const auto rollbackError =
        updateBss(target, Mt7921StationBssState::preAssociation);
    if (!rollbackError) {
      bssAssociated_ = false;
    }
    return rollbackError ? rollbackError : error;
  }
  associationIdentifier_ = associationIdentifier;
  return {};
}

std::error_code Mt7921StationFirmwareBackend::deactivateAssociation(
    const StationFirmwareTarget &target) {
  if (peerPresent_) {
    if (const auto error = updatePeer(target, Mt7921StationPeerState::removed,
                                      associationIdentifier_, false)) {
      return error;
    }
    peerPresent_ = false;
    portSecured_ = false;
    associationIdentifier_ = 0;
  }
  if (bssAssociated_) {
    if (const auto error =
            updateBss(target, Mt7921StationBssState::preAssociation)) {
      return error;
    }
    bssAssociated_ = false;
  }
  return {};
}

std::error_code
Mt7921StationFirmwareBackend::removePeers(const StationFirmwareTarget &target) {
  if (!peerPresent_) {
    return {};
  }
  const auto error = updatePeer(target, Mt7921StationPeerState::removed,
                                associationIdentifier_, false);
  if (!error) {
    peerPresent_ = false;
    portSecured_ = false;
    associationIdentifier_ = 0;
  }
  return error;
}

std::error_code
Mt7921StationFirmwareBackend::removeBss(const StationFirmwareTarget &target) {
  if (!bssPresent_) {
    return {};
  }
  const auto error = updateBss(target, Mt7921StationBssState::removed);
  if (!error) {
    bssPresent_ = false;
    bssAssociated_ = false;
    pairwiseKeyInstalled_ = false;
    groupKeyInstalled_ = false;
    groupKeyIndex_ = 0;
    portSecured_ = false;
  }
  return error;
}

std::error_code Mt7921StationFirmwareBackend::configureBlockAck(
    const StationFirmwareTarget &target, std::uint16_t associationIdentifier,
    StationBlockAckConfiguration configuration) {
  if (!peerPresent_ || !bssAssociated_ || associationIdentifier == 0 ||
      associationIdentifier != associationIdentifier_) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  std::array<Mt7921RadioCommand, 2> commands;
  if (const auto error = Mt7921StationFirmwareProtocol::blockAckUpdate(
          target, resources_, configuration, commands)) {
    return error;
  }
  for (const auto &entry : commands) {
    if (const auto error = execute(entry)) {
      return error;
    }
  }
  return {};
}

std::error_code Mt7921StationFirmwareBackend::setPortSecured(
    const StationFirmwareTarget &target, std::uint16_t associationIdentifier,
    bool secured) {
  if (!peerPresent_ || !bssAssociated_ ||
      associationIdentifier != associationIdentifier_ ||
      associationIdentifier == 0 ||
      (secured && (!pairwiseKeyInstalled_ || !groupKeyInstalled_))) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  // The peer WTBL must not be reset after installing its temporal key.
  const auto error = secured
                         ? std::error_code{}
                         : updatePeer(target, Mt7921StationPeerState::connected,
                                      associationIdentifier, false);
  if (!error) {
    portSecured_ = secured;
  }
  return error;
}

std::error_code Mt7921StationFirmwareBackend::installKey(
    const StationFirmwareTarget &target, std::uint16_t associationIdentifier,
    StationTemporalKeyKind kind, std::uint8_t keyIndex,
    std::span<const std::byte> key) {
  (void)target;
  const bool alreadyInstalled = kind == StationTemporalKeyKind::pairwise
                                    ? pairwiseKeyInstalled_
                                    : groupKeyInstalled_;
  if (!peerPresent_ || !bssAssociated_ || portSecured_ ||
      associationIdentifier == 0 ||
      associationIdentifier != associationIdentifier_ || alreadyInstalled ||
      (kind == StationTemporalKeyKind::pairwise && keyIndex != 0) ||
      (kind == StationTemporalKeyKind::group && keyIndex > 3)) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  Mt7921RadioCommand command;
  if (const auto error = Mt7921StationFirmwareProtocol::keyUpdate(
          resources_, kind, true, keyIndex, key, command)) {
    return error;
  }
  const auto error = execute(command);
  secureZero(command.payload);
  if (!error) {
    if (kind == StationTemporalKeyKind::pairwise) {
      pairwiseKeyInstalled_ = true;
    } else {
      groupKeyInstalled_ = true;
      groupKeyIndex_ = keyIndex;
    }
  }
  return error;
}

std::error_code Mt7921StationFirmwareBackend::replaceGroupKey(
    const StationFirmwareTarget &target, std::uint16_t associationIdentifier,
    std::uint8_t keyIndex, std::span<const std::byte> key) {
  (void)target;
  if (!peerPresent_ || !bssAssociated_ || !portSecured_ ||
      !pairwiseKeyInstalled_ || !groupKeyInstalled_ ||
      associationIdentifier == 0 ||
      associationIdentifier != associationIdentifier_ || keyIndex > 3) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }
  Mt7921RadioCommand command;
  if (const auto error = Mt7921StationFirmwareProtocol::keyUpdate(
          resources_, StationTemporalKeyKind::group, true, keyIndex, key,
          command)) {
    return error;
  }
  const auto error = execute(command);
  secureZero(command.payload);
  if (!error) {
    groupKeyIndex_ = keyIndex;
  }
  return error;
}

std::error_code
Mt7921StationFirmwareBackend::removeKeys(const StationFirmwareTarget &target,
                                         std::uint16_t associationIdentifier) {
  (void)target;
  if (!peerPresent_ || !bssAssociated_ ||
      associationIdentifier != associationIdentifier_ ||
      associationIdentifier == 0) {
    return std::make_error_code(std::errc::operation_not_permitted);
  }

  std::error_code firstError;
  const auto remove = [this, &firstError](StationTemporalKeyKind kind,
                                          bool &installed) {
    if (!installed) {
      return;
    }
    Mt7921RadioCommand command;
    auto error = Mt7921StationFirmwareProtocol::keyUpdate(
        resources_, kind, false, 0, {}, command);
    if (!error) {
      error = execute(command);
    }
    if (!error) {
      installed = false;
      if (kind == StationTemporalKeyKind::group) {
        groupKeyIndex_ = 0;
      }
    } else if (!firstError) {
      firstError = error;
    }
  };
  remove(StationTemporalKeyKind::pairwise, pairwiseKeyInstalled_);
  remove(StationTemporalKeyKind::group, groupKeyInstalled_);
  return firstError;
}

std::error_code
Mt7921StationFirmwareBackend::execute(const Mt7921RadioCommand &command) {
  OwnedMcuResponse response;
  return mcu_.executeRuntime(command.command, command.payload,
                             command.expectsResponse ? &response : nullptr);
}

void Mt7921StationFirmwareBackend::recordChannelContext(
    const StationFirmwareTarget &target, const Mt7921RadioCommand &command,
    const std::error_code &firmwareError) noexcept {
  if (diagnosticsObserver_ == nullptr ||
      command.payload.size() < kBssHeaderSize + kBssRlmSize) {
    return;
  }

  if (diagnosticsSequence_ != std::numeric_limits<std::uint64_t>::max()) {
    ++diagnosticsSequence_;
  }
  const StationChannelDefinition channelDefinition =
      target.channelDefinition.centerChannel == 0
          ? stationChannelDefinition(target.channel)
          : target.channelDefinition;
  constexpr std::size_t rlm = kBssHeaderSize;
  diagnosticsObserver_->observedStationBssRlm({
      .sequence = diagnosticsSequence_,
      .channelDefinition = channelDefinition,
      .firmwareError = static_cast<std::int32_t>(firmwareError.value()),
      .encodedPrimaryChannel =
          std::to_integer<std::uint8_t>(command.payload[rlm + 4]),
      .encodedCenterChannel =
          std::to_integer<std::uint8_t>(command.payload[rlm + 5]),
      .encodedBandwidth =
          std::to_integer<std::uint8_t>(command.payload[rlm + 7]),
      .encodedHtOperation =
          std::to_integer<std::uint8_t>(command.payload[rlm + 11]),
      .encodedSecondaryOffset =
          std::to_integer<std::uint8_t>(command.payload[rlm + 12]),
      .encodedBand = std::to_integer<std::uint8_t>(command.payload[rlm + 13]),
      .valid = true,
      .firmwareAccepted = !firmwareError,
  });
}

std::error_code
Mt7921StationFirmwareBackend::updateBss(const StationFirmwareTarget &target,
                                        Mt7921StationBssState state) {
  Mt7921RadioCommand command;
  if (const auto error = Mt7921StationFirmwareProtocol::bssUpdate(
          target, resources_, state, command)) {
    return error;
  }
  if (const auto error = execute(command)) {
    return error;
  }

  const bool associated = state == Mt7921StationBssState::associated;
  if (!target.heSupported || (!associated && !bssAssociated_)) {
    return {};
  }
  if (const auto error = Mt7921StationFirmwareProtocol::heBssUpdate(
          target, resources_, associated, command)) {
    return error;
  }
  if (const auto error = execute(command)) {
    if (!associated || bssAssociated_) {
      return error;
    }
    Mt7921RadioCommand rollback;
    const auto buildError = Mt7921StationFirmwareProtocol::bssUpdate(
        target, resources_, Mt7921StationBssState::preAssociation, rollback);
    const auto rollbackError = buildError ? buildError : execute(rollback);
    return rollbackError ? rollbackError : error;
  }
  return {};
}

std::error_code Mt7921StationFirmwareBackend::updatePeer(
    const StationFirmwareTarget &target, Mt7921StationPeerState state,
    std::uint16_t associationIdentifier, bool newly) {
  Mt7921RadioCommand command;
  if (const auto error = Mt7921StationFirmwareProtocol::peerUpdate(
          target, resources_, state, associationIdentifier, newly, command)) {
    return error;
  }
  return execute(command);
}

} // namespace alfa
