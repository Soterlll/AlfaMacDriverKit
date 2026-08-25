#pragma once

#include "RadioTypes.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace alfa {

enum class StationDisconnectKind : std::uint8_t;

struct StationAssociationRequest {
  MacAddress stationAddress;
  MacAddress bssid;
  Channel channel;
  std::span<const std::byte> ssid;
  std::span<const std::uint8_t> supportedRates;
  std::span<const std::uint8_t> extendedSupportedRates;
  std::span<const std::byte> rsnInformation;
  std::uint16_t capabilityInformation;
  std::uint16_t listenInterval;
  std::uint16_t sequenceNumber;
  bool qosEnabled{};
  bool htSupported{};
  bool vhtSupported{};
  bool heSupported{};
};

class StationManagementFrameBuilder {
public:
  static std::optional<std::vector<std::byte>>
  wpa2PersonalCcmpRsn(std::span<const std::byte> information);

  static std::optional<std::vector<std::byte>>
  probeRequest(const MacAddress &stationAddress,
               std::span<const std::byte> ssid,
               std::span<const std::uint8_t> supportedRates,
               std::uint16_t sequenceNumber);

  static std::optional<std::vector<std::byte>>
  openAuthenticationRequest(const MacAddress &stationAddress,
                            const MacAddress &bssid,
                            std::uint16_t sequenceNumber);

  static std::optional<std::vector<std::byte>>
  associationRequest(const StationAssociationRequest &request);

  static std::optional<std::vector<std::byte>>
  disconnect(StationDisconnectKind kind, const MacAddress &stationAddress,
             const MacAddress &bssid, std::uint16_t reasonCode,
             std::uint16_t sequenceNumber);

  static std::optional<std::vector<std::byte>>
  addBlockAckRequest(const MacAddress &stationAddress, const MacAddress &bssid,
                     std::uint8_t dialogToken, std::uint8_t trafficIdentifier,
                     std::uint16_t startingSequenceNumber,
                     std::uint16_t windowSize, std::uint16_t sequenceNumber,
                     bool amsduSupported,
                     std::optional<std::uint8_t> extensionData = std::nullopt);

  static std::optional<std::vector<std::byte>>
  addBlockAckResponse(const MacAddress &stationAddress, const MacAddress &bssid,
                      std::uint8_t dialogToken, std::uint16_t statusCode,
                      std::uint8_t trafficIdentifier, std::uint16_t windowSize,
                      std::uint16_t sequenceNumber, bool amsduSupported,
                      std::optional<std::uint8_t> extensionData = std::nullopt);
};

enum class StationManagementParseDisposition : std::uint8_t {
  ignored,
  malformed,
  complete,
};

struct StationAuthenticationResponse {
  std::uint16_t statusCode{};
};

struct StationAuthenticationParseResult {
  StationManagementParseDisposition disposition{
      StationManagementParseDisposition::ignored};
  StationAuthenticationResponse response{};
};

struct StationAssociationResponse {
  std::uint16_t capabilityInformation{};
  std::uint16_t statusCode{};
  std::uint16_t associationIdentifier{};
};

struct StationAssociationParseResult {
  StationManagementParseDisposition disposition{
      StationManagementParseDisposition::ignored};
  StationAssociationResponse response{};
};

enum class StationDisconnectKind : std::uint8_t {
  disassociation,
  deauthentication,
};

struct StationDisconnectEvent {
  StationDisconnectKind kind{StationDisconnectKind::disassociation};
  std::uint16_t reasonCode{};
};

struct StationDisconnectParseResult {
  StationManagementParseDisposition disposition{
      StationManagementParseDisposition::ignored};
  StationDisconnectEvent event{};
};

enum class StationBlockAckActionKind : std::uint8_t {
  request,
  response,
  teardown,
};

struct StationBlockAckAction {
  StationBlockAckActionKind kind{StationBlockAckActionKind::request};
  std::uint8_t dialogToken{};
  std::uint8_t trafficIdentifier{};
  std::uint16_t statusCode{};
  std::uint16_t startingSequenceNumber{};
  std::uint16_t windowSize{};
  bool amsduSupported{};
  std::uint16_t reasonCode{};
  std::optional<std::uint8_t> extensionData;
  bool senderIsOriginator{};
};

struct StationBlockAckParseResult {
  StationManagementParseDisposition disposition{
      StationManagementParseDisposition::ignored};
  StationBlockAckAction action{};
};

class StationManagementFrameParser {
public:
  static StationAuthenticationParseResult
  parseOpenAuthenticationResponse(std::span<const std::byte> frame,
                                  const MacAddress &stationAddress,
                                  const MacAddress &bssid) noexcept;

  static StationAssociationParseResult
  parseAssociationResponse(std::span<const std::byte> frame,
                           const MacAddress &stationAddress,
                           const MacAddress &bssid) noexcept;

  static StationDisconnectParseResult
  parseDisconnect(std::span<const std::byte> frame,
                  const MacAddress &stationAddress,
                  const MacAddress &bssid) noexcept;

  static StationBlockAckParseResult
  parseBlockAckAction(std::span<const std::byte> frame,
                      const MacAddress &stationAddress,
                      const MacAddress &bssid) noexcept;
};

} // namespace alfa
