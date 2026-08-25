#include "StationManagementFrames.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

constexpr alfa::MacAddress kStation{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};
constexpr alfa::MacAddress kBssid{{0x10, 0x20, 0x30, 0x40, 0x50, 0x60}};

void write16(std::vector<std::byte> &bytes, std::size_t offset,
             std::uint16_t value) {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8U);
}

std::uint16_t read16(const std::vector<std::byte> &bytes, std::size_t offset) {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

void writeAddress(std::vector<std::byte> &bytes, std::size_t offset,
                  const alfa::MacAddress &address) {
  for (std::size_t index = 0; index < address.bytes.size(); ++index) {
    bytes[offset + index] = static_cast<std::byte>(address.bytes[index]);
  }
}

std::vector<std::byte> response(std::uint8_t subtype, std::size_t bodySize) {
  std::vector<std::byte> bytes(24 + bodySize);
  bytes[0] = static_cast<std::byte>(subtype << 4U);
  writeAddress(bytes, 4, kStation);
  writeAddress(bytes, 10, kBssid);
  writeAddress(bytes, 16, kBssid);
  return bytes;
}

std::vector<std::byte> wpa2PskCcmpRsn() {
  return {
      std::byte{1},    std::byte{0},    std::byte{0x00}, std::byte{0x0f},
      std::byte{0xac}, std::byte{4},    std::byte{1},    std::byte{0},
      std::byte{0x00}, std::byte{0x0f}, std::byte{0xac}, std::byte{4},
      std::byte{1},    std::byte{0},    std::byte{0x00}, std::byte{0x0f},
      std::byte{0xac}, std::byte{2},    std::byte{0},    std::byte{0},
  };
}

bool containsAssociationElement(std::span<const std::byte> frame,
                                std::uint8_t identifier) {
  std::size_t offset = 28;
  while (offset + 2 <= frame.size()) {
    const auto elementIdentifier = std::to_integer<std::uint8_t>(frame[offset]);
    const auto length = std::to_integer<std::uint8_t>(frame[offset + 1]);
    if (offset + 2 + length > frame.size()) {
      return false;
    }
    if (elementIdentifier == identifier) {
      return true;
    }
    offset += 2 + length;
  }
  return false;
}

std::span<const std::byte>
associationElementValue(std::span<const std::byte> frame,
                        std::uint8_t identifier) {
  std::size_t offset = 28;
  while (offset + 2 <= frame.size()) {
    const auto elementIdentifier = std::to_integer<std::uint8_t>(frame[offset]);
    const auto length = std::to_integer<std::uint8_t>(frame[offset + 1]);
    if (offset + 2 + length > frame.size()) {
      return {};
    }
    if (elementIdentifier == identifier) {
      return frame.subspan(offset + 2, length);
    }
    offset += 2 + length;
  }
  return {};
}

} // namespace

int main() {
  const std::array ssid{std::byte{'T'}, std::byte{'e'}, std::byte{'s'},
                        std::byte{'t'}};
  const std::array rates{std::uint8_t{0x82}, std::uint8_t{0x84},
                         std::uint8_t{0x8b}, std::uint8_t{0x96}};

  const auto probe = alfa::StationManagementFrameBuilder::probeRequest(
      kStation, ssid, rates, 7);
  assert(probe);
  assert(probe->size() == 24 + 2 + ssid.size() + 2 + rates.size());
  assert((*probe)[0] == std::byte{0x40});
  assert((*probe)[4] == std::byte{0xff});
  assert((*probe)[10] == std::byte{0x02});
  assert((*probe)[22] == std::byte{0x70});
  assert((*probe)[24] == std::byte{0});
  assert((*probe)[25] == std::byte{4});
  assert((*probe)[30] == std::byte{1});

  const auto authentication =
      alfa::StationManagementFrameBuilder::openAuthenticationRequest(kStation,
                                                                     kBssid, 8);
  assert(authentication);
  assert(authentication->size() == 30);
  assert((*authentication)[0] == std::byte{0xb0});
  assert((*authentication)[24] == std::byte{0});
  assert((*authentication)[26] == std::byte{1});
  assert((*authentication)[28] == std::byte{0});

  const auto disassociation = alfa::StationManagementFrameBuilder::disconnect(
      alfa::StationDisconnectKind::disassociation, kStation, kBssid, 3, 9);
  assert(disassociation);
  assert(disassociation->size() == 26);
  assert((*disassociation)[0] == std::byte{0xa0});
  assert((*disassociation)[24] == std::byte{3});
  assert((*disassociation)[25] == std::byte{0});

  const auto deauthentication = alfa::StationManagementFrameBuilder::disconnect(
      alfa::StationDisconnectKind::deauthentication, kStation, kBssid, 4, 10);
  assert(deauthentication);
  assert((*deauthentication)[0] == std::byte{0xc0});
  assert((*deauthentication)[24] == std::byte{4});
  assert(!alfa::StationManagementFrameBuilder::disconnect(
      alfa::StationDisconnectKind::disassociation, kStation, kBssid, 0, 11));

  const auto rsn = wpa2PskCcmpRsn();
  const std::array extendedRates{std::uint8_t{0x0c}, std::uint8_t{0x12}};
  const alfa::StationAssociationRequest associationRequest{
      .stationAddress = kStation,
      .bssid = kBssid,
      .channel = {6, alfa::RadioBand::band2GHz},
      .ssid = ssid,
      .supportedRates = rates,
      .extendedSupportedRates = extendedRates,
      .rsnInformation = rsn,
      .capabilityInformation = 0x0431,
      .listenInterval = 10,
      .sequenceNumber = 9,
  };
  const auto association =
      alfa::StationManagementFrameBuilder::associationRequest(
          associationRequest);
  assert(association);
  assert((*association)[0] == std::byte{0});
  assert((*association)[24] == std::byte{0x31});
  assert((*association)[25] == std::byte{0x04});
  assert((*association)[26] == std::byte{10});
  assert((*association)[28] == std::byte{0});
  assert(std::find(association->begin(), association->end(), std::byte{48}) !=
         association->end());

  const std::vector<std::byte> transitionRsn{
      std::byte{1},    std::byte{0},    std::byte{0x00}, std::byte{0x0f},
      std::byte{0xac}, std::byte{4},    std::byte{1},    std::byte{0},
      std::byte{0x00}, std::byte{0x0f}, std::byte{0xac}, std::byte{4},
      std::byte{2},    std::byte{0},    std::byte{0x00}, std::byte{0x0f},
      std::byte{0xac}, std::byte{2},    std::byte{0x00}, std::byte{0x0f},
      std::byte{0xac}, std::byte{8},    std::byte{0x80}, std::byte{0},
  };
  const auto selectedRsn =
      alfa::StationManagementFrameBuilder::wpa2PersonalCcmpRsn(transitionRsn);
  assert(selectedRsn);
  assert(selectedRsn->size() == 20);
  assert((*selectedRsn)[12] == std::byte{1});
  assert((*selectedRsn)[17] == std::byte{2});
  assert((*selectedRsn)[18] == std::byte{0});
  assert((*selectedRsn)[19] == std::byte{0});

  auto protectionRequiredRsn = transitionRsn;
  protectionRequiredRsn.push_back(std::byte{0xc0});
  protectionRequiredRsn.push_back(std::byte{0});
  assert(!alfa::StationManagementFrameBuilder::wpa2PersonalCcmpRsn(
      protectionRequiredRsn));

  auto fiveGhzRequest = associationRequest;
  fiveGhzRequest.channel = {100, alfa::RadioBand::band5GHz};
  fiveGhzRequest.rsnInformation = transitionRsn;
  fiveGhzRequest.capabilityInformation = 0x1511;
  fiveGhzRequest.qosEnabled = true;
  fiveGhzRequest.htSupported = true;
  fiveGhzRequest.vhtSupported = true;
  fiveGhzRequest.heSupported = true;
  const auto fiveGhzAssociation =
      alfa::StationManagementFrameBuilder::associationRequest(fiveGhzRequest);
  assert(fiveGhzAssociation);
  assert((*fiveGhzAssociation)[24] == std::byte{0x11});
  assert((*fiveGhzAssociation)[25] == std::byte{0x01});
  assert((*fiveGhzAssociation)[44] == std::byte{33});
  assert((*fiveGhzAssociation)[45] == std::byte{2});
  assert((*fiveGhzAssociation)[46] == std::byte{0});
  assert((*fiveGhzAssociation)[47] == std::byte{20});
  assert((*fiveGhzAssociation)[48] == std::byte{36});
  assert((*fiveGhzAssociation)[49] == std::byte{2});
  assert((*fiveGhzAssociation)[50] == std::byte{100});
  assert((*fiveGhzAssociation)[51] == std::byte{1});
  assert((*fiveGhzAssociation)[52] == std::byte{48});
  assert((*fiveGhzAssociation)[53] == std::byte{20});
  assert(fiveGhzAssociation->size() == 149);
  assert((*fiveGhzAssociation)[74] == std::byte{221});
  assert((*fiveGhzAssociation)[83] == std::byte{45});
  assert((*fiveGhzAssociation)[85] == std::byte{0xff});
  assert((*fiveGhzAssociation)[86] == std::byte{0x09});
  assert((*fiveGhzAssociation)[111] == std::byte{191});
  assert((*fiveGhzAssociation)[113] == std::byte{0xb2});
  assert((*fiveGhzAssociation)[114] == std::byte{0x71});
  assert((*fiveGhzAssociation)[125] == std::byte{255});
  assert((*fiveGhzAssociation)[126] == std::byte{22});
  assert((*fiveGhzAssociation)[127] == std::byte{35});
  assert((*fiveGhzAssociation)[128] == std::byte{0x01});
  assert((*fiveGhzAssociation)[132] == std::byte{0x40});
  assert((*fiveGhzAssociation)[134] == std::byte{0x44});
  assert((*fiveGhzAssociation)[143] == std::byte{0xbf});
  assert((*fiveGhzAssociation)[145] == std::byte{0xfa});
  assert((*fiveGhzAssociation)[146] == std::byte{0xff});

  auto twoGhzHeRequest = associationRequest;
  twoGhzHeRequest.qosEnabled = true;
  twoGhzHeRequest.htSupported = true;
  twoGhzHeRequest.heSupported = true;
  const auto twoGhzHeAssociation =
      alfa::StationManagementFrameBuilder::associationRequest(twoGhzHeRequest);
  assert(twoGhzHeAssociation);
  assert(containsAssociationElement(*twoGhzHeAssociation, 45));
  assert(!containsAssociationElement(*twoGhzHeAssociation, 191));
  assert(containsAssociationElement(*twoGhzHeAssociation, 255));
  const auto twoGhzHeCapabilities =
      associationElementValue(*twoGhzHeAssociation, 255);
  assert(twoGhzHeCapabilities.size() == 22);
  assert(twoGhzHeCapabilities[0] == std::byte{35});
  assert(twoGhzHeCapabilities[7] == std::byte{0x22});

  auto invalidHeRequest = fiveGhzRequest;
  invalidHeRequest.vhtSupported = false;
  assert(!alfa::StationManagementFrameBuilder::associationRequest(
      invalidHeRequest));

  auto badRsn = rsn;
  badRsn[5] = std::byte{2};
  auto invalidAssociation = associationRequest;
  invalidAssociation.rsnInformation = badRsn;
  assert(!alfa::StationManagementFrameBuilder::associationRequest(
      invalidAssociation));

  auto authenticationResponse = response(11, 6);
  write16(authenticationResponse, 24, 0);
  write16(authenticationResponse, 26, 2);
  write16(authenticationResponse, 28, 0);
  const auto parsedAuthentication =
      alfa::StationManagementFrameParser::parseOpenAuthenticationResponse(
          authenticationResponse, kStation, kBssid);
  assert(parsedAuthentication.disposition ==
         alfa::StationManagementParseDisposition::complete);
  assert(parsedAuthentication.response.statusCode == 0);

  auto authenticationWithVendorElement = authenticationResponse;
  authenticationWithVendorElement.insert(
      authenticationWithVendorElement.end(),
      {std::byte{221}, std::byte{9}, std::byte{0x00}, std::byte{0x10},
       std::byte{0x18}, std::byte{0x02}, std::byte{0x00}, std::byte{0x00},
       std::byte{0x9c}, std::byte{0x00}, std::byte{0x00}});
  assert(alfa::StationManagementFrameParser::parseOpenAuthenticationResponse(
             authenticationWithVendorElement, kStation, kBssid)
             .disposition == alfa::StationManagementParseDisposition::complete);

  authenticationWithVendorElement.pop_back();
  assert(alfa::StationManagementFrameParser::parseOpenAuthenticationResponse(
             authenticationWithVendorElement, kStation, kBssid)
             .disposition ==
         alfa::StationManagementParseDisposition::malformed);

  write16(authenticationResponse, 26, 1);
  assert(alfa::StationManagementFrameParser::parseOpenAuthenticationResponse(
             authenticationResponse, kStation, kBssid)
             .disposition ==
         alfa::StationManagementParseDisposition::malformed);

  auto associationResponse = response(1, 9);
  write16(associationResponse, 24, 0x0431);
  write16(associationResponse, 26, 0);
  write16(associationResponse, 28, 0xc02a);
  associationResponse[30] = std::byte{1};
  associationResponse[31] = std::byte{1};
  associationResponse[32] = std::byte{0x82};
  const auto parsedAssociation =
      alfa::StationManagementFrameParser::parseAssociationResponse(
          associationResponse, kStation, kBssid);
  assert(parsedAssociation.disposition ==
         alfa::StationManagementParseDisposition::complete);
  assert(parsedAssociation.response.associationIdentifier == 42);
  assert(parsedAssociation.response.statusCode == 0);

  auto badIdentifier = associationResponse;
  write16(badIdentifier, 28, 0x002a);
  assert(alfa::StationManagementFrameParser::parseAssociationResponse(
             badIdentifier, kStation, kBssid)
             .disposition ==
         alfa::StationManagementParseDisposition::malformed);
  auto truncatedElement = associationResponse;
  truncatedElement[31] = std::byte{5};
  assert(alfa::StationManagementFrameParser::parseAssociationResponse(
             truncatedElement, kStation, kBssid)
             .disposition ==
         alfa::StationManagementParseDisposition::malformed);

  auto receivedDeauthentication = response(12, 2);
  write16(receivedDeauthentication, 24, 3);
  const auto disconnect = alfa::StationManagementFrameParser::parseDisconnect(
      receivedDeauthentication, kStation, kBssid);
  assert(disconnect.disposition ==
         alfa::StationManagementParseDisposition::complete);
  assert(disconnect.event.kind ==
         alfa::StationDisconnectKind::deauthentication);
  assert(disconnect.event.reasonCode == 3);

  auto wrongDestination = receivedDeauthentication;
  wrongDestination[4] = std::byte{0xff};
  assert(alfa::StationManagementFrameParser::parseDisconnect(wrongDestination,
                                                             kStation, kBssid)
             .disposition ==
         alfa::StationManagementParseDisposition::malformed);

  auto dataFrame = associationResponse;
  dataFrame[0] = std::byte{0x08};
  assert(alfa::StationManagementFrameParser::parseAssociationResponse(
             dataFrame, kStation, kBssid)
             .disposition == alfa::StationManagementParseDisposition::ignored);

  const auto addBlockAckRequest =
      alfa::StationManagementFrameBuilder::addBlockAckRequest(
          kStation, kBssid, 7, 3, 42, 256, 11, true);
  assert(addBlockAckRequest);
  assert(addBlockAckRequest->size() == 33);
  assert((*addBlockAckRequest)[0] == std::byte{0xd0});
  assert((*addBlockAckRequest)[24] == std::byte{3});
  assert((*addBlockAckRequest)[25] == std::byte{0});
  assert((*addBlockAckRequest)[26] == std::byte{7});
  assert(read16(*addBlockAckRequest, 27) ==
         static_cast<std::uint16_t>((256U << 6U) | (3U << 2U) | 3U));
  assert(!alfa::StationManagementFrameBuilder::addBlockAckRequest(
      kStation, kBssid, 7, 3, 42, 257, 11, true));

  const auto extendedAddBlockAckRequest =
      alfa::StationManagementFrameBuilder::addBlockAckRequest(
          kStation, kBssid, 7, 3, 42, 256, 11, true, 1);
  assert(extendedAddBlockAckRequest);
  assert(extendedAddBlockAckRequest->size() == 36);
  assert((*extendedAddBlockAckRequest)[33] == std::byte{159});
  assert((*extendedAddBlockAckRequest)[34] == std::byte{1});
  assert((*extendedAddBlockAckRequest)[35] == std::byte{1});

  auto receivedAddBlockAckRequest = response(13, 9);
  receivedAddBlockAckRequest[24] = std::byte{3};
  receivedAddBlockAckRequest[25] = std::byte{0};
  receivedAddBlockAckRequest[26] = std::byte{7};
  write16(receivedAddBlockAckRequest, 27,
          static_cast<std::uint16_t>((256U << 6U) | (3U << 2U) | 3U));
  write16(receivedAddBlockAckRequest, 29, 0);
  write16(receivedAddBlockAckRequest, 31, 42U << 4U);
  receivedAddBlockAckRequest.push_back(std::byte{159});
  receivedAddBlockAckRequest.push_back(std::byte{1});
  receivedAddBlockAckRequest.push_back(std::byte{1});
  const auto parsedBlockAck =
      alfa::StationManagementFrameParser::parseBlockAckAction(
          receivedAddBlockAckRequest, kStation, kBssid);
  assert(parsedBlockAck.disposition ==
         alfa::StationManagementParseDisposition::complete);
  assert(parsedBlockAck.action.kind ==
         alfa::StationBlockAckActionKind::request);
  assert(parsedBlockAck.action.dialogToken == 7);
  assert(parsedBlockAck.action.trafficIdentifier == 3);
  assert(parsedBlockAck.action.startingSequenceNumber == 42);
  assert(parsedBlockAck.action.windowSize == 256);
  assert(parsedBlockAck.action.amsduSupported);
  assert(parsedBlockAck.action.extensionData == 1);

  auto truncatedAddBlockAckExtension = receivedAddBlockAckRequest;
  truncatedAddBlockAckExtension.pop_back();
  assert(alfa::StationManagementFrameParser::parseBlockAckAction(
             truncatedAddBlockAckExtension, kStation, kBssid)
             .disposition ==
         alfa::StationManagementParseDisposition::malformed);

  auto oversizedAddBlockAckRequest = receivedAddBlockAckRequest;
  write16(oversizedAddBlockAckRequest, 27,
          static_cast<std::uint16_t>((257U << 6U) | (3U << 2U) | 2U));
  assert(alfa::StationManagementFrameParser::parseBlockAckAction(
             oversizedAddBlockAckRequest, kStation, kBssid)
             .disposition ==
         alfa::StationManagementParseDisposition::malformed);

  const auto addBlockAckResponse =
      alfa::StationManagementFrameBuilder::addBlockAckResponse(
          kStation, kBssid, 7, 0, 3, 256, 12, true);
  assert(addBlockAckResponse);
  assert((*addBlockAckResponse)[25] == std::byte{1});
  assert(read16(*addBlockAckResponse, 29) ==
         static_cast<std::uint16_t>((256U << 6U) | (3U << 2U) | 3U));
  assert(!alfa::StationManagementFrameBuilder::addBlockAckResponse(
      kStation, kBssid, 7, 0, 3, 257, 12, true));

  auto receivedAddBlockAckResponse = response(13, 9);
  receivedAddBlockAckResponse[24] = std::byte{3};
  receivedAddBlockAckResponse[25] = std::byte{1};
  receivedAddBlockAckResponse[26] = std::byte{7};
  write16(receivedAddBlockAckResponse, 27, 0);
  write16(receivedAddBlockAckResponse, 29,
          static_cast<std::uint16_t>((256U << 6U) | (3U << 2U) | 3U));
  write16(receivedAddBlockAckResponse, 31, 0);
  const auto parsedBlockAckResponse =
      alfa::StationManagementFrameParser::parseBlockAckAction(
          receivedAddBlockAckResponse, kStation, kBssid);
  assert(parsedBlockAckResponse.disposition ==
         alfa::StationManagementParseDisposition::complete);
  assert(parsedBlockAckResponse.action.kind ==
         alfa::StationBlockAckActionKind::response);
  assert(parsedBlockAckResponse.action.amsduSupported);

  const auto extendedAddBlockAckResponse =
      alfa::StationManagementFrameBuilder::addBlockAckResponse(
          kStation, kBssid, 7, 0, 3, 256, 12, true, 1);
  assert(extendedAddBlockAckResponse);
  assert(extendedAddBlockAckResponse->size() == 36);
  assert((*extendedAddBlockAckResponse)[33] == std::byte{159});
  assert((*extendedAddBlockAckResponse)[34] == std::byte{1});
  assert((*extendedAddBlockAckResponse)[35] == std::byte{1});
}
