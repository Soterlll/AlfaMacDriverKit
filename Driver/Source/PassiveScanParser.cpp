#include "PassiveScanParser.hpp"

#include <algorithm>
#include <limits>

namespace alfa {
namespace {

constexpr std::uint16_t capability(WifiSecurityCapability value) {
  return static_cast<std::uint16_t>(value);
}

std::uint16_t readLittleEndian16(std::span<const std::byte> bytes,
                                 std::size_t offset) noexcept {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

std::uint32_t readLittleEndian32(std::span<const std::byte> bytes,
                                 std::size_t offset) noexcept {
  return readLittleEndian16(bytes, offset) |
         (static_cast<std::uint32_t>(readLittleEndian16(bytes, offset + 2))
          << 16U);
}

void refreshChannelDefinition(PassiveScanNetwork &network,
                              std::uint8_t htOperation,
                              std::uint8_t vhtOperationWidth,
                              std::uint8_t vhtCenterChannel) noexcept {
  network.channelDefinition = stationChannelDefinition(network.channel);
  if (!network.htSupported) {
    return;
  }

  const bool supportsFortyMegahertz =
      (network.htCapabilities & (1U << 1U)) != 0;
  if (supportsFortyMegahertz) {
    const std::uint8_t secondaryOffset = htOperation & 0x03U;
    if (secondaryOffset == 1) {
      network.channelDefinition = {
          .primary = network.channel,
          .centerChannel =
              static_cast<std::uint16_t>(network.channel.number + 2),
          .width = ChannelWidth::mhz40,
      };
    } else if (secondaryOffset == 3 && network.channel.number > 2) {
      network.channelDefinition = {
          .primary = network.channel,
          .centerChannel =
              static_cast<std::uint16_t>(network.channel.number - 2),
          .width = ChannelWidth::mhz40,
      };
    }
  }

  if (network.vhtSupported && network.channel.band == RadioBand::band5GHz &&
      vhtOperationWidth == 1 && vhtCenterChannel != 0) {
    const StationChannelDefinition vhtDefinition{
        .primary = network.channel,
        .centerChannel = vhtCenterChannel,
        .width = ChannelWidth::mhz80,
    };
    if (isManagedStationChannelDefinition(vhtDefinition)) {
      network.channelDefinition = vhtDefinition;
    }
  }
}

bool ouiMatches(std::span<const std::byte> suite, std::uint8_t first,
                std::uint8_t second, std::uint8_t third) noexcept {
  return suite.size() >= 4 &&
         std::to_integer<std::uint8_t>(suite[0]) == first &&
         std::to_integer<std::uint8_t>(suite[1]) == second &&
         std::to_integer<std::uint8_t>(suite[2]) == third;
}

void recordAkm(std::span<const std::byte> suite, bool rsn,
               std::uint16_t &capabilities) noexcept {
  const bool expectedOui = rsn ? ouiMatches(suite, 0x00, 0x0f, 0xac)
                               : ouiMatches(suite, 0x00, 0x50, 0xf2);
  if (!expectedOui) {
    return;
  }

  const auto type = std::to_integer<std::uint8_t>(suite[3]);
  if (!rsn) {
    capabilities |= capability(type == 1 ? WifiSecurityCapability::wpaEnterprise
                                         : WifiSecurityCapability::wpaPersonal);
    return;
  }

  switch (type) {
  case 1:
  case 3:
  case 5:
    capabilities |= capability(WifiSecurityCapability::rsnEnterprise);
    break;
  case 2:
  case 4:
  case 6:
    capabilities |= capability(WifiSecurityCapability::rsnPersonal);
    break;
  case 8:
  case 9:
    capabilities |= capability(WifiSecurityCapability::sae);
    break;
  case 11:
  case 12:
    capabilities |= capability(WifiSecurityCapability::suiteB);
    break;
  case 18:
    capabilities |= capability(WifiSecurityCapability::owe);
    break;
  default:
    break;
  }
}

bool parseSecurityElement(std::span<const std::byte> element, bool rsn,
                          std::uint16_t &capabilities) noexcept {
  std::size_t offset = 0;
  if (!rsn) {
    if (element.size() < 4 || !ouiMatches(element, 0x00, 0x50, 0xf2) ||
        std::to_integer<std::uint8_t>(element[3]) != 1) {
      return true;
    }
    offset = 4;
  }

  if (offset > element.size() || element.size() - offset < 8) {
    return false;
  }
  if (readLittleEndian16(element, offset) != 1) {
    return false;
  }
  offset += 2;
  offset += 4;

  if (offset > element.size() - 2) {
    return false;
  }
  const std::uint16_t pairwiseCount = readLittleEndian16(element, offset);
  offset += 2;
  const std::size_t pairwiseBytes =
      static_cast<std::size_t>(pairwiseCount) * 4U;
  if (pairwiseBytes > element.size() - offset) {
    return false;
  }
  offset += pairwiseBytes;

  if (offset > element.size() - 2) {
    return false;
  }
  const std::uint16_t akmCount = readLittleEndian16(element, offset);
  offset += 2;
  const std::size_t akmBytes = static_cast<std::size_t>(akmCount) * 4U;
  if (akmBytes > element.size() - offset) {
    return false;
  }
  for (std::uint16_t index = 0; index < akmCount; ++index) {
    recordAkm(
        element.subspan(offset + (static_cast<std::size_t>(index) * 4U), 4),
        rsn, capabilities);
  }
  return true;
}

WifiSecurity securityFromCapabilities(std::uint16_t values) noexcept {
  const auto has = [values](WifiSecurityCapability value) {
    return (values & capability(value)) != 0;
  };

  const bool personal = has(WifiSecurityCapability::wpaPersonal) ||
                        has(WifiSecurityCapability::rsnPersonal);
  const bool enterprise = has(WifiSecurityCapability::wpaEnterprise) ||
                          has(WifiSecurityCapability::rsnEnterprise);
  const bool modernPersonal = has(WifiSecurityCapability::sae);
  const bool modernEnterprise = has(WifiSecurityCapability::suiteB);

  if ((modernPersonal && personal) || (modernEnterprise && enterprise) ||
      (personal && enterprise)) {
    return WifiSecurity::mixed;
  }
  if (modernPersonal) {
    return WifiSecurity::wpa3Personal;
  }
  if (modernEnterprise) {
    return WifiSecurity::wpa3Enterprise;
  }
  if (has(WifiSecurityCapability::owe)) {
    return WifiSecurity::owe;
  }
  if (has(WifiSecurityCapability::rsnPersonal)) {
    return WifiSecurity::wpa2Personal;
  }
  if (has(WifiSecurityCapability::rsnEnterprise)) {
    return WifiSecurity::wpa2Enterprise;
  }
  if (has(WifiSecurityCapability::wpaPersonal)) {
    return WifiSecurity::wpaPersonal;
  }
  if (has(WifiSecurityCapability::wpaEnterprise)) {
    return WifiSecurity::wpaEnterprise;
  }
  if (has(WifiSecurityCapability::privacy)) {
    return WifiSecurity::wep;
  }
  return WifiSecurity::open;
}

bool addressEquals(const MacAddress &left, const MacAddress &right) noexcept {
  return left.bytes == right.bytes;
}

bool isWmmElement(std::span<const std::byte> element) noexcept {
  return element.size() >= 6 && ouiMatches(element, 0x00, 0x50, 0xf2) &&
         std::to_integer<std::uint8_t>(element[3]) == 2;
}

std::uint8_t bitCount(std::uint8_t value) noexcept {
  std::uint8_t count = 0;
  while (value != 0) {
    count = static_cast<std::uint8_t>(count + (value & 1U));
    value = static_cast<std::uint8_t>(value >> 1U);
  }
  return count;
}

bool validHeCapabilities(std::span<const std::byte> value) noexcept {
  constexpr std::size_t kFixedCapabilitiesSize = 18;
  constexpr std::uint8_t kChannelWidth160MHz = 0x08;
  constexpr std::uint8_t kChannelWidth80Plus80MHz = 0x10;
  constexpr std::uint8_t kPpeThresholdPresent = 0x80;
  constexpr std::uint8_t kPpeRuIndexMask = 0x78;
  constexpr std::uint8_t kPpeNssMask = 0x07;

  if (value.size() < kFixedCapabilitiesSize + 4) {
    return false;
  }
  const std::uint8_t phy0 = std::to_integer<std::uint8_t>(value[7]);
  std::size_t required = kFixedCapabilitiesSize + 4;
  if ((phy0 & kChannelWidth160MHz) != 0) {
    required += 4;
  }
  if ((phy0 & kChannelWidth80Plus80MHz) != 0) {
    required += 4;
  }
  if (value.size() < required) {
    return false;
  }

  const std::uint8_t phy6 = std::to_integer<std::uint8_t>(value[13]);
  if ((phy6 & kPpeThresholdPresent) == 0) {
    return true;
  }
  if (value.size() == required) {
    return false;
  }
  const std::uint8_t ppeHeader = std::to_integer<std::uint8_t>(value[required]);
  const std::size_t pairs =
      static_cast<std::size_t>(bitCount(ppeHeader & kPpeRuIndexMask)) *
      (1U + static_cast<std::size_t>(ppeHeader & kPpeNssMask));
  const std::size_t ppeSize = (pairs * 6U + 7U + 7U) / 8U;
  return value.size() >= required + ppeSize;
}

bool parseHeOperation(std::span<const std::byte> value,
                      PassiveScanNetwork &network) noexcept {
  constexpr std::uint32_t kDefaultPeDurationMask = 0x00000007U;
  constexpr std::uint32_t kRtsThresholdMask = 0x00003ff0U;
  constexpr std::uint32_t kVhtOperationPresent = 0x00004000U;
  constexpr std::uint32_t kCoHostedBssPresent = 0x00008000U;
  constexpr std::uint32_t kSixGhzOperationPresent = 0x00020000U;
  constexpr std::uint32_t kBssColorMask = 0x3f000000U;
  constexpr std::uint32_t kBssColorDisabled = 0x80000000U;
  constexpr std::size_t kBaseElementSize = 7;

  if (value.size() < kBaseElementSize) {
    return false;
  }
  const std::uint32_t parameters = readLittleEndian32(value, 1);
  std::size_t required = kBaseElementSize;
  if ((parameters & kVhtOperationPresent) != 0) {
    required += 3;
  }
  if ((parameters & kCoHostedBssPresent) != 0) {
    ++required;
  }
  if ((parameters & kSixGhzOperationPresent) != 0) {
    required += 5;
  }
  if (value.size() < required) {
    return false;
  }

  const std::uint8_t peDuration =
      static_cast<std::uint8_t>(parameters & kDefaultPeDurationMask);
  const std::uint16_t rtsThreshold =
      static_cast<std::uint16_t>((parameters & kRtsThresholdMask) >> 4U);
  network.heDefaultPeDuration = peDuration == 0 ? 4 : peDuration;
  network.heRtsThreshold = rtsThreshold == 0 ? 1023 : rtsThreshold;
  network.heBssColor =
      static_cast<std::uint8_t>((parameters & kBssColorMask) >> 24U);
  network.heBssColorEnabled =
      (parameters & kBssColorDisabled) == 0 && network.heBssColor != 0;
  network.heOperationPresent = true;
  return true;
}

void refreshAssociationMetadata(PassiveScanNetwork &network) noexcept {
  network.associationMetadataComplete =
      supportsWpa2Personal(network.security, network.securityCapabilities) &&
      network.ssidLength != 0 && network.supportedRateCount != 0 &&
      network.rsnInformationLength != 0 &&
      network.beaconIntervalTimeUnits != 0 && network.dtimPeriod != 0;
}

void updateSignalAverage(PassiveScanRecord &record,
                         std::int8_t sample) noexcept {
  if (sample != std::numeric_limits<std::int8_t>::min()) {
    if (record.validSignalSampleCount !=
            std::numeric_limits<std::uint64_t>::max() &&
        record.cumulativeSignalSum >=
            std::numeric_limits<std::int64_t>::min() - sample) {
      record.cumulativeSignalSum += sample;
      ++record.validSignalSampleCount;
    }
    record.signalSamples[record.nextSignalSample] = sample;
    record.nextSignalSample = static_cast<std::uint8_t>(
        (record.nextSignalSample + 1U) % record.signalSamples.size());
    if (record.signalSampleCount < record.signalSamples.size()) {
      ++record.signalSampleCount;
    }
  }

  if (record.signalSampleCount == 0) {
    record.network.signalDbm = std::numeric_limits<std::int8_t>::min();
    return;
  }

  int sum = 0;
  for (std::size_t index = 0; index < record.signalSampleCount; ++index) {
    sum += record.signalSamples[index];
  }
  const int count = record.signalSampleCount;
  const int roundedAverage =
      sum < 0 ? (sum - count / 2) / count : (sum + count / 2) / count;
  record.network.signalDbm = static_cast<std::int8_t>(roundedAverage);
}

} // namespace

PassiveScanParseResult
PassiveScanParser::parse(const Mt7921RxFrameView &frame) noexcept {
  constexpr std::size_t kManagementHeaderSize = 24;
  constexpr std::size_t kFixedParametersSize = 12;
  constexpr std::size_t kInformationElementOffset =
      kManagementHeaderSize + kFixedParametersSize;

  if (frame.bytes.size() < 2) {
    return {PassiveScanParseDisposition::malformed, {}};
  }

  const std::uint16_t frameControl = readLittleEndian16(frame.bytes, 0);
  const std::uint8_t version = static_cast<std::uint8_t>(frameControl & 0x03U);
  const std::uint8_t type =
      static_cast<std::uint8_t>((frameControl >> 2U) & 0x03U);
  const std::uint8_t subtype =
      static_cast<std::uint8_t>((frameControl >> 4U) & 0x0fU);
  if (version != 0 || type != 0 || (subtype != 5 && subtype != 8)) {
    return {PassiveScanParseDisposition::ignored, {}};
  }
  if (frame.bytes.size() < kInformationElementOffset) {
    return {PassiveScanParseDisposition::malformed, {}};
  }

  PassiveScanNetwork network;
  network.channel = frame.channel;
  network.channelDefinition = stationChannelDefinition(frame.channel);
  network.signalDbm = frame.signalDbm;
  network.probeResponse = subtype == 5;
  network.beaconIntervalTimeUnits =
      readLittleEndian16(frame.bytes, kManagementHeaderSize + 8);
  network.capabilityInformation =
      readLittleEndian16(frame.bytes, kManagementHeaderSize + 10);
  if ((network.capabilityInformation & (1U << 4U)) != 0) {
    network.securityCapabilities |= capability(WifiSecurityCapability::privacy);
  }
  for (std::size_t index = 0; index < network.bssid.bytes.size(); ++index) {
    network.bssid.bytes[index] =
        std::to_integer<std::uint8_t>(frame.bytes[16U + index]);
  }

  bool foundSsid = false;
  std::uint8_t htOperation = 0;
  std::uint8_t vhtOperationWidth = 0;
  std::uint8_t vhtCenterChannel = 0;
  std::size_t offset = kInformationElementOffset;
  while (offset < frame.bytes.size()) {
    if (frame.bytes.size() - offset < 2) {
      return {PassiveScanParseDisposition::malformed, {}};
    }
    const std::uint8_t identifier =
        std::to_integer<std::uint8_t>(frame.bytes[offset]);
    const std::size_t length =
        std::to_integer<std::uint8_t>(frame.bytes[offset + 1]);
    offset += 2;
    if (length > frame.bytes.size() - offset) {
      return {PassiveScanParseDisposition::malformed, {}};
    }
    const auto value = frame.bytes.subspan(offset, length);

    switch (identifier) {
    case 0:
      if (!foundSsid) {
        if (length > network.ssid.size()) {
          return {PassiveScanParseDisposition::malformed, {}};
        }
        std::copy(value.begin(), value.end(), network.ssid.begin());
        network.ssidLength = static_cast<std::uint8_t>(length);
        foundSsid = true;
      }
      break;
    case 1:
      if (length == 0 || length > PassiveScanNetwork::kMaximumSupportedRates) {
        return {PassiveScanParseDisposition::malformed, {}};
      }
      for (std::size_t index = 0; index < length; ++index) {
        network.supportedRates[index] =
            std::to_integer<std::uint8_t>(value[index]);
      }
      network.supportedRateCount = static_cast<std::uint8_t>(length);
      break;
    case 3:
      if (length >= 1 && frame.channel.band != RadioBand::band6GHz) {
        const std::uint8_t channel = std::to_integer<std::uint8_t>(value[0]);
        if (channel >= 1 && channel <= 14) {
          network.channel = {channel, RadioBand::band2GHz};
        } else if (channel <= 196) {
          network.channel = {channel, RadioBand::band5GHz};
        }
      }
      break;
    case 45:
      if (length == 26) {
        network.htCapabilities = readLittleEndian16(value, 0);
        network.htAmpduParameters = std::to_integer<std::uint8_t>(value[2]);
        for (std::size_t index = 0; index < network.htMcsReceiveMask.size();
             ++index) {
          network.htMcsReceiveMask[index] =
              std::to_integer<std::uint8_t>(value[3 + index]);
        }
        network.htSupported =
            std::ranges::any_of(network.htMcsReceiveMask,
                                [](std::uint8_t mask) { return mask != 0; });
      }
      break;
    case 61:
      if (length >= 2 && frame.channel.band != RadioBand::band6GHz) {
        const std::uint8_t channel = std::to_integer<std::uint8_t>(value[0]);
        if (channel >= 1 && channel <= 14) {
          network.channel = {channel, RadioBand::band2GHz};
        } else if (channel <= 196) {
          network.channel = {channel, RadioBand::band5GHz};
        }
        htOperation = std::to_integer<std::uint8_t>(value[1]);
      }
      break;
    case 5:
      if (length >= 4) {
        network.dtimPeriod = std::to_integer<std::uint8_t>(value[1]);
      }
      break;
    case 48:
      if (length <= PassiveScanNetwork::kMaximumRsnInformationSize) {
        std::copy(value.begin(), value.end(), network.rsnInformation.begin());
        network.rsnInformationLength = static_cast<std::uint8_t>(length);
      }
      if (!parseSecurityElement(value, true, network.securityCapabilities)) {
        return {PassiveScanParseDisposition::malformed, {}};
      }
      break;
    case 50:
      if (length <= PassiveScanNetwork::kMaximumExtendedSupportedRates) {
        for (std::size_t index = 0; index < length; ++index) {
          network.extendedSupportedRates[index] =
              std::to_integer<std::uint8_t>(value[index]);
        }
        network.extendedSupportedRateCount = static_cast<std::uint8_t>(length);
      }
      break;
    case 191:
      if (length == 12) {
        network.vhtCapabilities = readLittleEndian32(value, 0);
        network.vhtReceiveMcsMap = readLittleEndian16(value, 4);
        network.vhtTransmitMcsMap = readLittleEndian16(value, 8);
        network.vhtSupported = network.vhtReceiveMcsMap != 0xffff &&
                               network.vhtTransmitMcsMap != 0xffff;
      }
      break;
    case 192:
      if (length == 5) {
        vhtOperationWidth = std::to_integer<std::uint8_t>(value[0]);
        vhtCenterChannel = std::to_integer<std::uint8_t>(value[1]);
      }
      break;
    case 221:
      network.qosEnabled = network.qosEnabled || isWmmElement(value);
      if (!parseSecurityElement(value, false, network.securityCapabilities)) {
        return {PassiveScanParseDisposition::malformed, {}};
      }
      break;
    case 255:
      if (!value.empty() && std::to_integer<std::uint8_t>(value[0]) == 35 &&
          validHeCapabilities(value)) {
        for (std::size_t index = 0; index < network.heMacCapabilities.size();
             ++index) {
          network.heMacCapabilities[index] =
              std::to_integer<std::uint8_t>(value[1 + index]);
        }
        for (std::size_t index = 0; index < network.hePhyCapabilities.size();
             ++index) {
          network.hePhyCapabilities[index] =
              std::to_integer<std::uint8_t>(value[7 + index]);
        }
        network.heReceiveMcsMap80 = readLittleEndian16(value, 18);
        network.heTransmitMcsMap80 = readLittleEndian16(value, 20);
        network.heCapabilitiesPresent = true;
      } else if (!value.empty() &&
                 std::to_integer<std::uint8_t>(value[0]) == 36) {
        parseHeOperation(value, network);
      }
      break;
    default:
      break;
    }
    offset += length;
  }

  network.heSupported = network.heCapabilitiesPresent &&
                        network.heOperationPresent &&
                        network.heReceiveMcsMap80 != 0xffff &&
                        network.heTransmitMcsMap80 != 0xffff;
  if (!foundSsid) {
    return {PassiveScanParseDisposition::malformed, {}};
  }
  network.security = securityFromCapabilities(network.securityCapabilities);
  refreshChannelDefinition(network, htOperation, vhtOperationWidth,
                           vhtCenterChannel);
  refreshAssociationMetadata(network);
  return {PassiveScanParseDisposition::complete, network};
}

void PassiveScanDatabase::clear() noexcept {
  records_.fill({});
  size_ = 0;
}

void PassiveScanDatabase::observe(const PassiveScanNetwork &network,
                                  std::uint64_t observationSequence) noexcept {
  for (std::size_t index = 0; index < size_; ++index) {
    auto &record = records_[index];
    if (!addressEquals(record.network.bssid, network.bssid)) {
      continue;
    }

    if (record.observationCount != std::numeric_limits<std::uint64_t>::max()) {
      ++record.observationCount;
    }
    if (observationSequence < record.lastSeenSequence) {
      return;
    }

    const auto previous = record.network;
    record.network = network;
    updateSignalAverage(record, network.signalDbm);
    if (network.ssidLength == 0 && previous.ssidLength != 0) {
      record.network.ssid = previous.ssid;
      record.network.ssidLength = previous.ssidLength;
    }
    if (network.supportedRateCount == 0 && previous.supportedRateCount != 0) {
      record.network.supportedRates = previous.supportedRates;
      record.network.supportedRateCount = previous.supportedRateCount;
    }
    if (network.extendedSupportedRateCount == 0 &&
        previous.extendedSupportedRateCount != 0) {
      record.network.extendedSupportedRates = previous.extendedSupportedRates;
      record.network.extendedSupportedRateCount =
          previous.extendedSupportedRateCount;
    }
    if (network.rsnInformationLength == 0 &&
        previous.rsnInformationLength != 0) {
      record.network.rsnInformation = previous.rsnInformation;
      record.network.rsnInformationLength = previous.rsnInformationLength;
    }
    if (!network.htSupported && previous.htSupported) {
      record.network.htMcsReceiveMask = previous.htMcsReceiveMask;
      record.network.htCapabilities = previous.htCapabilities;
      record.network.htAmpduParameters = previous.htAmpduParameters;
      record.network.htSupported = true;
    }
    if (!network.vhtSupported && previous.vhtSupported) {
      record.network.vhtCapabilities = previous.vhtCapabilities;
      record.network.vhtReceiveMcsMap = previous.vhtReceiveMcsMap;
      record.network.vhtTransmitMcsMap = previous.vhtTransmitMcsMap;
      record.network.vhtSupported = true;
    }
    if (!network.heCapabilitiesPresent && previous.heCapabilitiesPresent) {
      record.network.heMacCapabilities = previous.heMacCapabilities;
      record.network.hePhyCapabilities = previous.hePhyCapabilities;
      record.network.heReceiveMcsMap80 = previous.heReceiveMcsMap80;
      record.network.heTransmitMcsMap80 = previous.heTransmitMcsMap80;
      record.network.heCapabilitiesPresent = true;
    }
    if (!network.heOperationPresent && previous.heOperationPresent) {
      record.network.heRtsThreshold = previous.heRtsThreshold;
      record.network.heDefaultPeDuration = previous.heDefaultPeDuration;
      record.network.heBssColor = previous.heBssColor;
      record.network.heBssColorEnabled = previous.heBssColorEnabled;
      record.network.heOperationPresent = true;
    }
    record.network.heSupported = record.network.heCapabilitiesPresent &&
                                 record.network.heOperationPresent &&
                                 record.network.heReceiveMcsMap80 != 0xffff &&
                                 record.network.heTransmitMcsMap80 != 0xffff;
    if (record.network.channelDefinition.centerChannel == 0 ||
        (!network.htSupported && previous.htSupported) ||
        (!network.vhtSupported && previous.vhtSupported) ||
        (!network.heSupported && previous.heSupported)) {
      record.network.channelDefinition = previous.channelDefinition;
    }
    if (network.dtimPeriod == 0 && previous.dtimPeriod != 0) {
      record.network.dtimPeriod = previous.dtimPeriod;
    }
    record.network.qosEnabled = network.qosEnabled || previous.qosEnabled;
    refreshAssociationMetadata(record.network);
    record.lastSeenSequence = observationSequence;
    return;
  }

  PassiveScanRecord incoming{
      .network = network,
      .lastSeenSequence = observationSequence,
      .observationCount = 1,
  };
  updateSignalAverage(incoming, network.signalDbm);
  if (size_ < records_.size()) {
    records_[size_++] = incoming;
    return;
  }

  auto oldest = records_.begin();
  for (auto iterator = records_.begin() + 1; iterator != records_.end();
       ++iterator) {
    if (iterator->lastSeenSequence < oldest->lastSeenSequence) {
      oldest = iterator;
    }
  }
  *oldest = incoming;
}

std::span<const PassiveScanRecord>
PassiveScanDatabase::records() const noexcept {
  return std::span<const PassiveScanRecord>(records_.data(), size_);
}

std::size_t PassiveScanDatabase::size() const noexcept { return size_; }

} // namespace alfa
