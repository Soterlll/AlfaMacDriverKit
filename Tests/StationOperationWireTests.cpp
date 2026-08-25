#include "StationOperationWire.hpp"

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

void write32(std::vector<std::byte> &bytes, std::size_t offset,
             std::uint32_t value) {
  for (std::size_t index = 0; index < sizeof(value); ++index) {
    bytes[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

void writeAddress(std::vector<std::byte> &bytes, std::size_t offset,
                  const alfa::MacAddress &address) {
  for (std::size_t index = 0; index < address.bytes.size(); ++index) {
    bytes[offset + index] = static_cast<std::byte>(address.bytes[index]);
  }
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

std::vector<std::byte> request() {
  const std::array ssid{std::byte{'T'}, std::byte{'e'}, std::byte{'s'},
                        std::byte{'t'}};
  const std::array rates{std::uint8_t{0x82}, std::uint8_t{0x84},
                         std::uint8_t{0x8b}, std::uint8_t{0x96}};
  const auto rsn = wpa2PskCcmpRsn();
  const std::size_t size = alfa::kStationStartRequestHeaderWireSize +
                           ssid.size() + rates.size() + rsn.size();
  std::vector<std::byte> bytes(size);
  write32(bytes, 0, alfa::kStationOperationWireVersion);
  write32(bytes, 4, static_cast<std::uint32_t>(size));
  write16(bytes, 8, 6);
  bytes[10] = static_cast<std::byte>(alfa::RadioBand::band2GHz);
  bytes[11] = std::byte{1};
  writeAddress(bytes, 12, kStation);
  writeAddress(bytes, 18, kBssid);
  write16(bytes, 24, 0x0431);
  write16(bytes, 26, 10);
  bytes[28] = std::byte{2};
  bytes[29] = std::byte{3};
  bytes[30] = std::byte{3};
  bytes[31] = std::byte{2};
  bytes[32] = static_cast<std::byte>(ssid.size());
  bytes[33] = static_cast<std::byte>(rates.size());
  bytes[34] = std::byte{0};
  bytes[35] = static_cast<std::byte>(rsn.size());

  std::size_t offset = alfa::kStationStartRequestHeaderWireSize;
  std::copy(ssid.begin(), ssid.end(), bytes.begin() + offset);
  offset += ssid.size();
  for (const auto rate : rates) {
    bytes[offset++] = static_cast<std::byte>(rate);
  }
  std::copy(rsn.begin(), rsn.end(), bytes.begin() + offset);
  return bytes;
}

std::uint16_t read16(std::span<const std::byte> bytes, std::size_t offset) {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

std::uint32_t read32(std::span<const std::byte> bytes, std::size_t offset) {
  std::uint32_t value = 0;
  for (std::size_t index = 0; index < sizeof(value); ++index) {
    value |= std::to_integer<std::uint32_t>(bytes[offset + index])
             << (index * 8U);
  }
  return value;
}

std::uint64_t read64(std::span<const std::byte> bytes, std::size_t offset) {
  std::uint64_t value = 0;
  for (std::size_t index = 0; index < sizeof(value); ++index) {
    value |= std::to_integer<std::uint64_t>(bytes[offset + index])
             << (index * 8U);
  }
  return value;
}

} // namespace

int main() {
  {
    const auto decoded =
        alfa::StationOperationWire::decodeStartRequest(request());
    assert(decoded);
    assert(decoded->channel.number == 6);
    assert(decoded->channel.band == alfa::RadioBand::band2GHz);
    assert(decoded->management.stationAddress.bytes == kStation.bytes);
    assert(decoded->management.bssid.bytes == kBssid.bytes);
    assert(decoded->management.ssid.size() == 4);
    assert(decoded->management.supportedRates.size() == 4);
    assert(decoded->management.extendedSupportedRates.empty());
    assert(decoded->management.rsnInformation == wpa2PskCcmpRsn());
    assert(decoded->management.activeProbeRequired);
    assert(decoded->retryLimits.authenticationAttempts == 3);
  }

  {
    auto bytes = request();
    write32(bytes, 0, 2);
    assert(!alfa::StationOperationWire::decodeStartRequest(bytes));
  }
  {
    auto bytes = request();
    write32(bytes, 4, static_cast<std::uint32_t>(bytes.size() - 1));
    assert(!alfa::StationOperationWire::decodeStartRequest(bytes));
  }
  {
    auto bytes = request();
    bytes[10] = static_cast<std::byte>(alfa::RadioBand::band5GHz);
    assert(!alfa::StationOperationWire::decodeStartRequest(bytes));
  }
  {
    auto bytes = request();
    write16(bytes, 8, 36);
    bytes[10] = static_cast<std::byte>(alfa::RadioBand::band5GHz);
    const auto decoded = alfa::StationOperationWire::decodeStartRequest(bytes);
    assert(decoded);
    assert(decoded->channel.number == 36);
    assert(decoded->channel.band == alfa::RadioBand::band5GHz);
  }
  {
    auto bytes = request();
    write16(bytes, 8, 14);
    assert(alfa::StationOperationWire::decodeStartRequest(bytes));
  }
  {
    auto bytes = request();
    write16(bytes, 8, 15);
    assert(!alfa::StationOperationWire::decodeStartRequest(bytes));
  }
  {
    auto bytes = request();
    bytes[11] = std::byte{0x80};
    assert(!alfa::StationOperationWire::decodeStartRequest(bytes));
  }
  {
    auto bytes = request();
    bytes[36] = std::byte{1};
    assert(!alfa::StationOperationWire::decodeStartRequest(bytes));
  }
  {
    auto bytes = request();
    bytes[12] = std::byte{1};
    assert(!alfa::StationOperationWire::decodeStartRequest(bytes));
  }
  {
    auto bytes = request();
    write16(bytes, 24, 0x0421);
    assert(!alfa::StationOperationWire::decodeStartRequest(bytes));
  }
  {
    auto bytes = request();
    bytes[28] = std::byte{9};
    assert(!alfa::StationOperationWire::decodeStartRequest(bytes));
  }
  {
    auto bytes = request();
    bytes[bytes.size() - 3] = std::byte{3};
    assert(!alfa::StationOperationWire::decodeStartRequest(bytes));
  }
  {
    auto bytes = request();
    bytes[alfa::kStationStartRequestHeaderWireSize + 4] = std::byte{0};
    assert(!alfa::StationOperationWire::decodeStartRequest(bytes));
  }

  {
    const alfa::StationManagementSessionStatus status{
        .connectionState =
            alfa::StationConnectionState::performingWPA2Handshake,
        .phase = alfa::StationManagementPhase::associated,
        .lastOutcome = alfa::StationManagementOutcome::associationSucceeded,
        .lastFailure = alfa::StationManagementFailure::none,
        .lastFrameKind = alfa::StationManagementFrameKind::associationRequest,
        .channel = {6, alfa::RadioBand::band2GHz},
        .stationAddress = kStation,
        .bssid = kBssid,
        .statusCode = 17,
        .associationIdentifier = 42,
        .reasonCode = 3,
        .currentAttempt = 2,
        .active = true,
        .shuttingDown = false,
        .operationSequence = 9,
        .transmittedFrames = 3,
        .timeoutEvents = 1,
    };
    const auto encoded = alfa::StationOperationWire::encodeStatus(status);
    assert(read32(encoded, 0) == alfa::kStationOperationWireVersion);
    assert(read32(encoded, 4) == alfa::kStationOperationStatusWireSize);
    assert(read32(encoded, 8) ==
           static_cast<std::uint32_t>(
               alfa::StationConnectionState::performingWPA2Handshake));
    assert(encoded[17] == std::byte{1});
    assert(encoded[18] == std::byte{0});
    assert(read16(encoded, 20) == 17);
    assert(read16(encoded, 22) == 42);
    assert(read16(encoded, 26) == 6);
    assert(read64(encoded, 44) == 9);
    assert(read32(encoded, 52) == 3);
    assert(read32(encoded, 56) == 1);
    assert(std::ranges::all_of(
        std::span<const std::byte>(encoded).subspan(60),
        [](std::byte value) { return value == std::byte{0}; }));
  }
}
