#include "StationManagementFrames.hpp"

#include <algorithm>
#include <array>

namespace alfa {
namespace {

constexpr std::size_t kManagementHeaderSize = 24;
constexpr std::size_t kMaximumSsidLength = 32;
constexpr std::size_t kMaximumSupportedRatesLength = 8;
constexpr std::uint16_t kProbeRequestFrameControl = 0x0040;
constexpr std::uint16_t kAuthenticationFrameControl = 0x00b0;
constexpr std::uint16_t kAssociationRequestFrameControl = 0x0000;
constexpr std::uint16_t kDisassociationFrameControl = 0x00a0;
constexpr std::uint16_t kDeauthenticationFrameControl = 0x00c0;
constexpr std::uint16_t kActionFrameControl = 0x00d0;
constexpr std::uint8_t kAssociationResponseSubtype = 1;
constexpr std::uint8_t kReassociationResponseSubtype = 3;
constexpr std::uint8_t kDisassociationSubtype = 10;
constexpr std::uint8_t kAuthenticationSubtype = 11;
constexpr std::uint8_t kDeauthenticationSubtype = 12;
constexpr std::uint8_t kActionSubtype = 13;
constexpr std::uint8_t kBlockAckCategory = 3;
constexpr std::uint8_t kAddBlockAckRequestAction = 0;
constexpr std::uint8_t kAddBlockAckResponseAction = 1;
constexpr std::uint8_t kDeleteBlockAckAction = 2;
constexpr std::uint8_t kAddBlockAckExtensionElement = 159;
constexpr std::size_t kAddBlockAckActionSize = kManagementHeaderSize + 9;
constexpr std::uint16_t kCapabilityEss = 1U << 0U;
constexpr std::uint16_t kCapabilityPrivacy = 1U << 4U;
constexpr std::uint16_t kCapabilityShortPreamble = 1U << 5U;
constexpr std::uint16_t kCapabilitySpectrumManagement = 1U << 8U;
constexpr std::uint16_t kCapabilityShortSlotTime = 1U << 10U;
constexpr std::uint8_t kPowerCapabilityElement = 33;
constexpr std::uint8_t kSupportedChannelsElement = 36;
constexpr std::uint8_t kHtCapabilitiesElement = 45;
constexpr std::uint8_t kVhtCapabilitiesElement = 191;
constexpr std::uint8_t kExtensionElement = 255;
constexpr std::uint8_t kHeCapabilitiesExtension = 35;
constexpr std::uint8_t kVendorSpecificElement = 221;
constexpr std::int8_t kMinimumTransmitPowerDbm = 0;
constexpr std::int8_t kMaximumTransmitPowerDbm = 20;
constexpr std::array<std::uint8_t, 6> kBroadcastAddress{0xff, 0xff, 0xff,
                                                        0xff, 0xff, 0xff};
std::uint16_t read16(std::span<const std::byte> bytes,
                     std::size_t offset) noexcept {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

void append16(std::vector<std::byte> &output, std::uint16_t value) {
  output.push_back(static_cast<std::byte>(value));
  output.push_back(static_cast<std::byte>(value >> 8U));
}

void write16(std::span<std::byte> output, std::size_t offset,
             std::uint16_t value) {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void write32(std::span<std::byte> output, std::size_t offset,
             std::uint32_t value) {
  write16(output, offset, static_cast<std::uint16_t>(value));
  write16(output, offset + 2, static_cast<std::uint16_t>(value >> 16U));
}

void appendAddress(std::vector<std::byte> &output, const MacAddress &address) {
  for (const auto value : address.bytes) {
    output.push_back(static_cast<std::byte>(value));
  }
}

bool isUnicastAddress(const MacAddress &address) noexcept {
  return !std::all_of(address.bytes.begin(), address.bytes.end(),
                      [](std::uint8_t value) { return value == 0; }) &&
         (address.bytes[0] & 1U) == 0;
}

bool addressAtEquals(std::span<const std::byte> frame, std::size_t offset,
                     const MacAddress &address) noexcept {
  for (std::size_t index = 0; index < address.bytes.size(); ++index) {
    if (std::to_integer<std::uint8_t>(frame[offset + index]) !=
        address.bytes[index]) {
      return false;
    }
  }
  return true;
}

void appendHeader(std::vector<std::byte> &output, std::uint16_t frameControl,
                  const MacAddress &destination, const MacAddress &source,
                  const MacAddress &bssid, std::uint16_t sequenceNumber) {
  append16(output, frameControl);
  append16(output, 0);
  appendAddress(output, destination);
  appendAddress(output, source);
  appendAddress(output, bssid);
  append16(output, static_cast<std::uint16_t>(sequenceNumber << 4U));
}

void appendElement(std::vector<std::byte> &output, std::uint8_t identifier,
                   std::span<const std::byte> value) {
  output.push_back(static_cast<std::byte>(identifier));
  output.push_back(static_cast<std::byte>(value.size()));
  output.insert(output.end(), value.begin(), value.end());
}

void appendRateElement(std::vector<std::byte> &output, std::uint8_t identifier,
                       std::span<const std::uint8_t> rates) {
  output.push_back(static_cast<std::byte>(identifier));
  output.push_back(static_cast<std::byte>(rates.size()));
  for (const auto rate : rates) {
    output.push_back(static_cast<std::byte>(rate));
  }
}

bool suiteMatches(std::span<const std::byte> suite,
                  std::uint8_t type) noexcept {
  return suite.size() == 4 && suite[0] == std::byte{0x00} &&
         suite[1] == std::byte{0x0f} && suite[2] == std::byte{0xac} &&
         suite[3] == static_cast<std::byte>(type);
}

bool isValidWpa2PersonalCcmpRsn(
    std::span<const std::byte> information) noexcept {
  if (information.size() < 18 || read16(information, 0) != 1 ||
      !suiteMatches(information.subspan(2, 4), 4)) {
    return false;
  }

  std::size_t offset = 6;
  const std::uint16_t pairwiseCount = read16(information, offset);
  offset += 2;
  if (pairwiseCount == 0 || static_cast<std::size_t>(pairwiseCount) >
                                (information.size() - offset) / 4U) {
    return false;
  }
  bool hasCcmp = false;
  for (std::uint16_t index = 0; index < pairwiseCount; ++index) {
    hasCcmp |= suiteMatches(information.subspan(offset, 4), 4);
    offset += 4;
  }
  if (!hasCcmp || information.size() - offset < 2) {
    return false;
  }

  const std::uint16_t akmCount = read16(information, offset);
  offset += 2;
  if (akmCount == 0 ||
      static_cast<std::size_t>(akmCount) > (information.size() - offset) / 4U) {
    return false;
  }
  bool hasPsk = false;
  for (std::uint16_t index = 0; index < akmCount; ++index) {
    hasPsk |= suiteMatches(information.subspan(offset, 4), 2);
    offset += 4;
  }
  if (!hasPsk) {
    return false;
  }

  if (offset == information.size()) {
    return true;
  }
  if (information.size() - offset < 2) {
    return false;
  }
  constexpr std::uint16_t kManagementFrameProtectionRequired = 1U << 6U;
  const std::uint16_t capabilities = read16(information, offset);
  if ((capabilities & kManagementFrameProtectionRequired) != 0) {
    return false;
  }
  offset += 2;
  if (offset == information.size()) {
    return true;
  }
  if (information.size() - offset < 2) {
    return false;
  }

  const std::uint16_t pmkidCount = read16(information, offset);
  offset += 2;
  const std::size_t pmkidBytes = static_cast<std::size_t>(pmkidCount) * 16U;
  if (pmkidBytes > information.size() - offset) {
    return false;
  }
  offset += pmkidBytes;
  if (offset == information.size()) {
    return true;
  }
  if (information.size() - offset != 4) {
    return false;
  }
  return suiteMatches(information.subspan(offset, 4), 6);
}

std::uint16_t
stationCapabilityInformation(const StationAssociationRequest &request) {
  std::uint16_t capabilities = kCapabilityEss;
  if (!request.rsnInformation.empty()) {
    capabilities |= kCapabilityPrivacy;
  }
  if (request.channel.band == RadioBand::band2GHz) {
    capabilities |= kCapabilityShortPreamble | kCapabilityShortSlotTime;
  } else if (request.channel.band == RadioBand::band5GHz &&
             (request.capabilityInformation & kCapabilitySpectrumManagement) !=
                 0) {
    capabilities |= kCapabilitySpectrumManagement;
  }
  return capabilities;
}

void appendSpectrumManagementElements(std::vector<std::byte> &output,
                                      Channel channel) {
  const std::array powerCapability{
      static_cast<std::byte>(kMinimumTransmitPowerDbm),
      static_cast<std::byte>(kMaximumTransmitPowerDbm),
  };
  appendElement(output, kPowerCapabilityElement, powerCapability);

  const std::array channels{
      static_cast<std::byte>(channel.number),
      std::byte{1},
  };
  appendElement(output, kSupportedChannelsElement, channels);
}

void appendWmmInformation(std::vector<std::byte> &output) {
  constexpr std::array<std::byte, 7> information{
      std::byte{0x00}, std::byte{0x50}, std::byte{0xf2}, std::byte{0x02},
      std::byte{0x00}, std::byte{0x01}, std::byte{0x00},
  };
  appendElement(output, kVendorSpecificElement, information);
}

void appendHtCapabilities(std::vector<std::byte> &output) {
  std::array<std::byte, 26> capabilities{};
  constexpr std::uint16_t kCapabilities = 0x09ff;
  write16(capabilities, 0, kCapabilities);
  capabilities[2] = std::byte{0x03};
  capabilities[3] = std::byte{0xff};
  capabilities[4] = std::byte{0xff};
  capabilities[15] = std::byte{0x01};
  appendElement(output, kHtCapabilitiesElement, capabilities);
}

void appendVhtCapabilities(std::vector<std::byte> &output) {
  std::array<std::byte, 12> capabilities{};
  constexpr std::uint32_t kCapabilities = 0x339071b2;
  constexpr std::uint16_t kTwoStreamMcsMap = 0xfffa;
  write32(capabilities, 0, kCapabilities);
  write16(capabilities, 4, kTwoStreamMcsMap);
  write16(capabilities, 8, kTwoStreamMcsMap);
  appendElement(output, kVhtCapabilitiesElement, capabilities);
}

void appendHeCapabilities(std::vector<std::byte> &output, RadioBand band) {
  constexpr std::array<std::uint8_t, 6> kMacCapabilities{
      0x01, 0x08, 0x00, 0x1a, 0x40, 0x00,
  };
  constexpr std::array<std::uint8_t, 11> kFiveGhzPhyCapabilities{
      0x44, 0x70, 0xce, 0x12, 0x0d, 0xc0, 0x33, 0x06, 0x42, 0xbf, 0x00,
  };
  auto phyCapabilities = kFiveGhzPhyCapabilities;
  if (band == RadioBand::band2GHz) {
    phyCapabilities[0] = 0x22;
  }
  constexpr std::uint16_t kTwoStreamMcsMap = 0xfffa;
  std::array<std::byte, 22> capabilities{};
  capabilities[0] = static_cast<std::byte>(kHeCapabilitiesExtension);
  std::transform(kMacCapabilities.begin(), kMacCapabilities.end(),
                 capabilities.begin() + 1, [](std::uint8_t value) {
                   return static_cast<std::byte>(value);
                 });
  std::transform(
      phyCapabilities.begin(), phyCapabilities.end(), capabilities.begin() + 7,
      [](std::uint8_t value) { return static_cast<std::byte>(value); });
  write16(capabilities, 18, kTwoStreamMcsMap);
  write16(capabilities, 20, kTwoStreamMcsMap);
  appendElement(output, kExtensionElement, capabilities);
}

bool hasValidInformationElements(std::span<const std::byte> frame,
                                 std::size_t offset) noexcept {
  while (offset < frame.size()) {
    if (frame.size() - offset < 2) {
      return false;
    }
    const std::size_t length = std::to_integer<std::uint8_t>(frame[offset + 1]);
    offset += 2;
    if (length > frame.size() - offset) {
      return false;
    }
    offset += length;
  }
  return true;
}

struct AddBlockAckExtensionParseResult {
  bool valid{};
  std::optional<std::uint8_t> data;
};

AddBlockAckExtensionParseResult
parseAddBlockAckExtension(std::span<const std::byte> frame,
                          std::size_t offset) noexcept {
  AddBlockAckExtensionParseResult result{.valid = true};
  while (offset < frame.size()) {
    if (frame.size() - offset < 2) {
      return {};
    }
    const std::uint8_t identifier =
        std::to_integer<std::uint8_t>(frame[offset]);
    const std::size_t length = std::to_integer<std::uint8_t>(frame[offset + 1]);
    offset += 2;
    if (length > frame.size() - offset) {
      return {};
    }
    if (identifier == kAddBlockAckExtensionElement) {
      if (length != 1 || result.data.has_value()) {
        return {};
      }
      result.data = std::to_integer<std::uint8_t>(frame[offset]);
    }
    offset += length;
  }
  return result;
}

void appendAddBlockAckExtension(std::vector<std::byte> &output,
                                std::optional<std::uint8_t> extensionData) {
  if (!extensionData.has_value()) {
    return;
  }
  output.push_back(static_cast<std::byte>(kAddBlockAckExtensionElement));
  output.push_back(std::byte{1});
  output.push_back(static_cast<std::byte>(*extensionData));
}

std::optional<std::uint8_t>
managementSubtype(std::span<const std::byte> frame) noexcept {
  if (frame.size() < 2) {
    return std::nullopt;
  }
  const std::uint16_t control = read16(frame, 0);
  if ((control & 0x000fU) != 0 || (control & 0x0300U) != 0 ||
      (control & 0x4000U) != 0) {
    return std::nullopt;
  }
  return static_cast<std::uint8_t>((control >> 4U) & 0x0fU);
}

bool hasExpectedResponseHeader(std::span<const std::byte> frame,
                               const MacAddress &stationAddress,
                               const MacAddress &bssid) noexcept {
  return frame.size() >= kManagementHeaderSize &&
         (read16(frame, 22) & 0x000fU) == 0 &&
         addressAtEquals(frame, 4, stationAddress) &&
         addressAtEquals(frame, 10, bssid) && addressAtEquals(frame, 16, bssid);
}

} // namespace

std::optional<std::vector<std::byte>>
StationManagementFrameBuilder::wpa2PersonalCcmpRsn(
    std::span<const std::byte> information) {
  if (!isValidWpa2PersonalCcmpRsn(information)) {
    return std::nullopt;
  }

  std::size_t offset = 6;
  const std::uint16_t pairwiseCount = read16(information, offset);
  offset += 2;
  std::span<const std::byte> pairwiseSuite;
  for (std::uint16_t index = 0; index < pairwiseCount; ++index) {
    const auto suite = information.subspan(offset, 4);
    if (pairwiseSuite.empty() && suiteMatches(suite, 4)) {
      pairwiseSuite = suite;
    }
    offset += 4;
  }

  const std::uint16_t akmCount = read16(information, offset);
  offset += 2;
  std::span<const std::byte> pskSuite;
  for (std::uint16_t index = 0; index < akmCount; ++index) {
    const auto suite = information.subspan(offset, 4);
    if (pskSuite.empty() && suiteMatches(suite, 2)) {
      pskSuite = suite;
    }
    offset += 4;
  }
  if (pairwiseSuite.empty() || pskSuite.empty()) {
    return std::nullopt;
  }

  std::vector<std::byte> output;
  output.reserve(20);
  append16(output, 1);
  output.insert(output.end(), information.begin() + 2, information.begin() + 6);
  append16(output, 1);
  output.insert(output.end(), pairwiseSuite.begin(), pairwiseSuite.end());
  append16(output, 1);
  output.insert(output.end(), pskSuite.begin(), pskSuite.end());
  append16(output, 0);
  return output;
}

std::optional<std::vector<std::byte>>
StationManagementFrameBuilder::probeRequest(
    const MacAddress &stationAddress, std::span<const std::byte> ssid,
    std::span<const std::uint8_t> supportedRates,
    std::uint16_t sequenceNumber) {
  if (!isUnicastAddress(stationAddress) || ssid.size() > kMaximumSsidLength ||
      supportedRates.empty() ||
      supportedRates.size() > kMaximumSupportedRatesLength ||
      sequenceNumber > 0x0fffU) {
    return std::nullopt;
  }

  const MacAddress broadcast{kBroadcastAddress};
  std::vector<std::byte> output;
  output.reserve(kManagementHeaderSize + 4 + ssid.size() +
                 supportedRates.size());
  appendHeader(output, kProbeRequestFrameControl, broadcast, stationAddress,
               broadcast, sequenceNumber);
  appendElement(output, 0, ssid);
  appendRateElement(output, 1, supportedRates);
  return output;
}

std::optional<std::vector<std::byte>>
StationManagementFrameBuilder::openAuthenticationRequest(
    const MacAddress &stationAddress, const MacAddress &bssid,
    std::uint16_t sequenceNumber) {
  if (!isUnicastAddress(stationAddress) || !isUnicastAddress(bssid) ||
      sequenceNumber > 0x0fffU) {
    return std::nullopt;
  }

  std::vector<std::byte> output;
  output.reserve(kManagementHeaderSize + 6);
  appendHeader(output, kAuthenticationFrameControl, bssid, stationAddress,
               bssid, sequenceNumber);
  append16(output, 0);
  append16(output, 1);
  append16(output, 0);
  return output;
}

std::optional<std::vector<std::byte>>
StationManagementFrameBuilder::associationRequest(
    const StationAssociationRequest &request) {
  if (!isUnicastAddress(request.stationAddress) ||
      !isUnicastAddress(request.bssid) ||
      request.ssid.size() > kMaximumSsidLength ||
      request.supportedRates.empty() ||
      request.supportedRates.size() > kMaximumSupportedRatesLength ||
      request.extendedSupportedRates.size() > 255 ||
      !isManagedStationChannel(request.channel) ||
      request.sequenceNumber > 0x0fffU || request.listenInterval == 0 ||
      (request.vhtSupported &&
       (!request.htSupported || request.channel.band != RadioBand::band5GHz)) ||
      (request.heSupported &&
       (!request.htSupported ||
        (request.channel.band == RadioBand::band5GHz &&
         !request.vhtSupported) ||
        (request.channel.band != RadioBand::band2GHz &&
         request.channel.band != RadioBand::band5GHz))) ||
      (!request.rsnInformation.empty() &&
       !isValidWpa2PersonalCcmpRsn(request.rsnInformation))) {
    return std::nullopt;
  }

  const auto rsnInformation =
      request.rsnInformation.empty()
          ? std::optional<std::vector<std::byte>>(std::vector<std::byte>{})
          : wpa2PersonalCcmpRsn(request.rsnInformation);
  if (!rsnInformation) {
    return std::nullopt;
  }
  const std::uint16_t capabilities = stationCapabilityInformation(request);
  const bool spectrumManagement =
      (capabilities & kCapabilitySpectrumManagement) != 0;

  std::vector<std::byte> output;
  output.reserve(kManagementHeaderSize + 12 + request.ssid.size() +
                 request.supportedRates.size() +
                 request.extendedSupportedRates.size() +
                 rsnInformation->size() + (spectrumManagement ? 8 : 0));
  appendHeader(output, kAssociationRequestFrameControl, request.bssid,
               request.stationAddress, request.bssid, request.sequenceNumber);
  append16(output, capabilities);
  append16(output, request.listenInterval);
  appendElement(output, 0, request.ssid);
  appendRateElement(output, 1, request.supportedRates);
  if (!request.extendedSupportedRates.empty()) {
    appendRateElement(output, 50, request.extendedSupportedRates);
  }
  if (spectrumManagement) {
    appendSpectrumManagementElements(output, request.channel);
  }
  if (!rsnInformation->empty()) {
    appendElement(output, 48, *rsnInformation);
  }
  if (request.qosEnabled) {
    appendWmmInformation(output);
  }
  if (request.htSupported) {
    appendHtCapabilities(output);
  }
  if (request.vhtSupported) {
    appendVhtCapabilities(output);
  }
  if (request.heSupported) {
    appendHeCapabilities(output, request.channel.band);
  }
  return output;
}

std::optional<std::vector<std::byte>> StationManagementFrameBuilder::disconnect(
    StationDisconnectKind kind, const MacAddress &stationAddress,
    const MacAddress &bssid, std::uint16_t reasonCode,
    std::uint16_t sequenceNumber) {
  if (!isUnicastAddress(stationAddress) || !isUnicastAddress(bssid) ||
      reasonCode == 0 || sequenceNumber > 0x0fffU) {
    return std::nullopt;
  }

  const std::uint16_t frameControl =
      kind == StationDisconnectKind::deauthentication
          ? kDeauthenticationFrameControl
          : kDisassociationFrameControl;
  std::vector<std::byte> output;
  output.reserve(kManagementHeaderSize + 2);
  appendHeader(output, frameControl, bssid, stationAddress, bssid,
               sequenceNumber);
  append16(output, reasonCode);
  return output;
}

std::optional<std::vector<std::byte>>
StationManagementFrameBuilder::addBlockAckRequest(
    const MacAddress &stationAddress, const MacAddress &bssid,
    std::uint8_t dialogToken, std::uint8_t trafficIdentifier,
    std::uint16_t startingSequenceNumber, std::uint16_t windowSize,
    std::uint16_t sequenceNumber, bool amsduSupported,
    std::optional<std::uint8_t> extensionData) {
  if (!isUnicastAddress(stationAddress) || !isUnicastAddress(bssid) ||
      dialogToken == 0 || trafficIdentifier > 7 || windowSize == 0 ||
      windowSize > kMaximumStationBlockAckWindowSize ||
      startingSequenceNumber > 0x0fffU || sequenceNumber > 0x0fffU) {
    return std::nullopt;
  }

  std::vector<std::byte> output;
  output.reserve(kManagementHeaderSize + 9);
  appendHeader(output, kActionFrameControl, bssid, stationAddress, bssid,
               sequenceNumber);
  output.push_back(static_cast<std::byte>(kBlockAckCategory));
  output.push_back(static_cast<std::byte>(kAddBlockAckRequestAction));
  output.push_back(static_cast<std::byte>(dialogToken));
  const std::uint16_t parameters = static_cast<std::uint16_t>(
      (windowSize << 6U) | (trafficIdentifier << 2U) | (1U << 1U) |
      (amsduSupported ? 1U : 0U));
  append16(output, parameters);
  append16(output, 0);
  append16(output, static_cast<std::uint16_t>(startingSequenceNumber << 4U));
  appendAddBlockAckExtension(output, extensionData);
  return output;
}

std::optional<std::vector<std::byte>>
StationManagementFrameBuilder::addBlockAckResponse(
    const MacAddress &stationAddress, const MacAddress &bssid,
    std::uint8_t dialogToken, std::uint16_t statusCode,
    std::uint8_t trafficIdentifier, std::uint16_t windowSize,
    std::uint16_t sequenceNumber, bool amsduSupported,
    std::optional<std::uint8_t> extensionData) {
  if (!isUnicastAddress(stationAddress) || !isUnicastAddress(bssid) ||
      dialogToken == 0 || trafficIdentifier > 7 || windowSize == 0 ||
      windowSize > kMaximumStationBlockAckWindowSize ||
      sequenceNumber > 0x0fffU) {
    return std::nullopt;
  }

  std::vector<std::byte> output;
  output.reserve(kManagementHeaderSize + 9);
  appendHeader(output, kActionFrameControl, bssid, stationAddress, bssid,
               sequenceNumber);
  output.push_back(static_cast<std::byte>(kBlockAckCategory));
  output.push_back(static_cast<std::byte>(kAddBlockAckResponseAction));
  output.push_back(static_cast<std::byte>(dialogToken));
  append16(output, statusCode);
  const std::uint16_t parameters = static_cast<std::uint16_t>(
      (windowSize << 6U) | (trafficIdentifier << 2U) | (1U << 1U) |
      (amsduSupported ? 1U : 0U));
  append16(output, parameters);
  append16(output, 0);
  appendAddBlockAckExtension(output, extensionData);
  return output;
}

StationAuthenticationParseResult
StationManagementFrameParser::parseOpenAuthenticationResponse(
    std::span<const std::byte> frame, const MacAddress &stationAddress,
    const MacAddress &bssid) noexcept {
  const auto subtype = managementSubtype(frame);
  if (!subtype || *subtype != kAuthenticationSubtype) {
    return {};
  }
  if (!hasExpectedResponseHeader(frame, stationAddress, bssid) ||
      frame.size() < kManagementHeaderSize + 6 ||
      !hasValidInformationElements(frame, kManagementHeaderSize + 6)) {
    return {StationManagementParseDisposition::malformed, {}};
  }
  if (read16(frame, 24) != 0 || read16(frame, 26) != 2) {
    return {StationManagementParseDisposition::malformed, {}};
  }
  return {
      StationManagementParseDisposition::complete,
      {.statusCode = read16(frame, 28)},
  };
}

StationAssociationParseResult
StationManagementFrameParser::parseAssociationResponse(
    std::span<const std::byte> frame, const MacAddress &stationAddress,
    const MacAddress &bssid) noexcept {
  const auto subtype = managementSubtype(frame);
  if (!subtype || (*subtype != kAssociationResponseSubtype &&
                   *subtype != kReassociationResponseSubtype)) {
    return {};
  }
  if (!hasExpectedResponseHeader(frame, stationAddress, bssid) ||
      frame.size() < kManagementHeaderSize + 6 ||
      !hasValidInformationElements(frame, kManagementHeaderSize + 6)) {
    return {StationManagementParseDisposition::malformed, {}};
  }

  StationAssociationResponse response{
      .capabilityInformation = read16(frame, 24),
      .statusCode = read16(frame, 26),
      .associationIdentifier = 0,
  };
  if (response.statusCode == 0) {
    const std::uint16_t rawIdentifier = read16(frame, 28);
    const std::uint16_t identifier =
        static_cast<std::uint16_t>(rawIdentifier & 0x3fffU);
    if ((rawIdentifier & 0xc000U) != 0xc000U || identifier == 0 ||
        identifier > 2007) {
      return {StationManagementParseDisposition::malformed, {}};
    }
    response.associationIdentifier = identifier;
  }
  return {StationManagementParseDisposition::complete, response};
}

StationDisconnectParseResult StationManagementFrameParser::parseDisconnect(
    std::span<const std::byte> frame, const MacAddress &stationAddress,
    const MacAddress &bssid) noexcept {
  const auto subtype = managementSubtype(frame);
  if (!subtype || (*subtype != kDisassociationSubtype &&
                   *subtype != kDeauthenticationSubtype)) {
    return {};
  }
  if (!hasExpectedResponseHeader(frame, stationAddress, bssid) ||
      frame.size() != kManagementHeaderSize + 2) {
    return {StationManagementParseDisposition::malformed, {}};
  }
  return {
      StationManagementParseDisposition::complete,
      {
          .kind = *subtype == kDeauthenticationSubtype
                      ? StationDisconnectKind::deauthentication
                      : StationDisconnectKind::disassociation,
          .reasonCode = read16(frame, 24),
      },
  };
}

StationBlockAckParseResult StationManagementFrameParser::parseBlockAckAction(
    std::span<const std::byte> frame, const MacAddress &stationAddress,
    const MacAddress &bssid) noexcept {
  const auto subtype = managementSubtype(frame);
  if (!subtype || *subtype != kActionSubtype) {
    return {};
  }
  if (!hasExpectedResponseHeader(frame, stationAddress, bssid) ||
      frame.size() < kManagementHeaderSize + 2 ||
      std::to_integer<std::uint8_t>(frame[24]) != kBlockAckCategory) {
    return {StationManagementParseDisposition::malformed, {}};
  }

  const std::uint8_t action = std::to_integer<std::uint8_t>(frame[25]);
  if (action == kAddBlockAckRequestAction) {
    if (frame.size() < kAddBlockAckActionSize) {
      return {StationManagementParseDisposition::malformed, {}};
    }
    const auto extension =
        parseAddBlockAckExtension(frame, kAddBlockAckActionSize);
    if (!extension.valid) {
      return {StationManagementParseDisposition::malformed, {}};
    }
    const std::uint16_t parameters = read16(frame, 27);
    const std::uint16_t startingSequenceControl = read16(frame, 31);
    const std::uint16_t windowSize = parameters >> 6U;
    const std::uint8_t trafficIdentifier =
        static_cast<std::uint8_t>((parameters >> 2U) & 0x0fU);
    if ((parameters & (1U << 1U)) == 0 || windowSize == 0 ||
        windowSize > kMaximumStationBlockAckWindowSize ||
        trafficIdentifier > 7 || (startingSequenceControl & 0x000fU) != 0) {
      return {StationManagementParseDisposition::malformed, {}};
    }
    return {
        StationManagementParseDisposition::complete,
        {
            .kind = StationBlockAckActionKind::request,
            .dialogToken = std::to_integer<std::uint8_t>(frame[26]),
            .trafficIdentifier = trafficIdentifier,
            .startingSequenceNumber =
                static_cast<std::uint16_t>(startingSequenceControl >> 4U),
            .windowSize = windowSize,
            .amsduSupported = (parameters & 1U) != 0,
            .extensionData = extension.data,
        },
    };
  }

  if (action == kAddBlockAckResponseAction) {
    if (frame.size() < kAddBlockAckActionSize) {
      return {StationManagementParseDisposition::malformed, {}};
    }
    const auto extension =
        parseAddBlockAckExtension(frame, kAddBlockAckActionSize);
    if (!extension.valid) {
      return {StationManagementParseDisposition::malformed, {}};
    }
    const std::uint16_t parameters = read16(frame, 29);
    const std::uint16_t statusCode = read16(frame, 27);
    const std::uint16_t windowSize = parameters >> 6U;
    const std::uint8_t trafficIdentifier =
        static_cast<std::uint8_t>((parameters >> 2U) & 0x0fU);
    if ((parameters & (1U << 1U)) == 0 || windowSize == 0 ||
        windowSize > kMaximumStationBlockAckWindowSize ||
        trafficIdentifier > 7) {
      return {StationManagementParseDisposition::malformed, {}};
    }
    return {
        StationManagementParseDisposition::complete,
        {
            .kind = StationBlockAckActionKind::response,
            .dialogToken = std::to_integer<std::uint8_t>(frame[26]),
            .trafficIdentifier = trafficIdentifier,
            .statusCode = statusCode,
            .windowSize = windowSize,
            .amsduSupported = (parameters & 1U) != 0,
            .extensionData = extension.data,
        },
    };
  }

  if (action == kDeleteBlockAckAction) {
    if (frame.size() != kManagementHeaderSize + 6) {
      return {StationManagementParseDisposition::malformed, {}};
    }
    const std::uint16_t parameters = read16(frame, 26);
    const std::uint8_t trafficIdentifier =
        static_cast<std::uint8_t>((parameters >> 12U) & 0x0fU);
    if (trafficIdentifier > 7) {
      return {StationManagementParseDisposition::malformed, {}};
    }
    return {
        StationManagementParseDisposition::complete,
        {
            .kind = StationBlockAckActionKind::teardown,
            .trafficIdentifier = trafficIdentifier,
            .reasonCode = read16(frame, 28),
            .senderIsOriginator = (parameters & (1U << 11U)) != 0,
        },
    };
  }
  return {StationManagementParseDisposition::ignored, {}};
}

} // namespace alfa
