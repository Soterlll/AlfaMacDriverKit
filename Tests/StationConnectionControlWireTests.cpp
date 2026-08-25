#include "StationConnectionControl.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <vector>

namespace {

void write16(std::span<std::byte> bytes, std::size_t offset,
             std::uint16_t value) {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void write32(std::span<std::byte> bytes, std::size_t offset,
             std::uint32_t value) {
  for (std::size_t index = 0; index < 4; ++index) {
    bytes[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

std::uint32_t read32(std::span<const std::byte> bytes, std::size_t offset) {
  std::uint32_t value = 0;
  for (std::size_t index = 0; index < 4; ++index) {
    value |= std::to_integer<std::uint32_t>(bytes[offset + index])
             << (index * 8U);
  }
  return value;
}

std::uint64_t read64(std::span<const std::byte> bytes, std::size_t offset) {
  std::uint64_t value = 0;
  for (std::size_t index = 0; index < 8; ++index) {
    value |= std::to_integer<std::uint64_t>(bytes[offset + index])
             << (index * 8U);
  }
  return value;
}

std::vector<std::byte> connectRequest() {
  constexpr std::array ssid{std::byte{'T'}, std::byte{'e'}, std::byte{'s'},
                            std::byte{'t'}};
  std::vector<std::byte> request(alfa::kStationConnectRequestHeaderWireSize +
                                 ssid.size());
  write32(request, 0, alfa::kStationConnectionControlVersion);
  write32(request, 4, static_cast<std::uint32_t>(request.size()));
  request[8] = std::byte{6};
  request[10] = static_cast<std::byte>(alfa::RadioBand::band2GHz);
  constexpr std::array<std::uint8_t, 6> bssid{0x10, 0x20, 0x30,
                                              0x40, 0x50, 0x60};
  std::transform(
      bssid.begin(), bssid.end(), request.begin() + 12,
      [](std::uint8_t value) { return static_cast<std::byte>(value); });
  request[18] = static_cast<std::byte>(ssid.size());
  std::copy(ssid.begin(), ssid.end(),
            request.begin() + alfa::kStationConnectRequestHeaderWireSize);
  return request;
}

} // namespace

int main() {
  {
    alfa::StationNetworkSelection selection;
    auto request = connectRequest();
    assert(alfa::StationConnectionControlWire::decodeConnectRequest(request,
                                                                    selection));
    assert(selection.channel.number == 6);
    assert(selection.bssid.bytes[5] == 0x60);
    assert(selection.ssidBytes().size() == 4);

    write16(request, 8, 36);
    request[10] = static_cast<std::byte>(alfa::RadioBand::band5GHz);
    assert(alfa::StationConnectionControlWire::decodeConnectRequest(request,
                                                                    selection));
    assert(selection.channel.number == 36);
    assert(selection.channel.band == alfa::RadioBand::band5GHz);

    write16(request, 8, 35);
    assert(!alfa::StationConnectionControlWire::decodeConnectRequest(
        request, selection));

    write16(request, 8, 5);
    request[10] = static_cast<std::byte>(alfa::RadioBand::band6GHz);
    assert(!alfa::StationConnectionControlWire::decodeConnectRequest(
        request, selection));

    request = connectRequest();
    request[19] = std::byte{1};
    assert(!alfa::StationConnectionControlWire::decodeConnectRequest(
        request, selection));
  }

  {
    std::vector<std::byte> ethernet(99, std::byte{0});
    ethernet[12] = std::byte{0x88};
    ethernet[13] = std::byte{0x8e};
    const auto encoded =
        alfa::StationConnectionControlWire::encodeEapolFrame(ethernet, 42);
    assert(read32(encoded, 0) == alfa::kStationConnectionControlVersion);
    assert(read32(encoded, 4) == ethernet.size());
    assert(read64(encoded, 8) == 42);
    assert(std::equal(ethernet.begin(), ethernet.end(),
                      encoded.begin() + alfa::kStationEapolHeaderWireSize));
  }

  {
    std::vector<std::byte> request(alfa::kStationKeyRequestWireSize);
    write32(request, 0, alfa::kStationConnectionControlVersion);
    write32(request, 4, alfa::kStationKeyRequestWireSize);
    request[8] = std::byte{2};
    std::fill(request.begin() + 16, request.begin() + 32, std::byte{0x11});
    std::fill(request.begin() + 32, request.begin() + 48, std::byte{0x22});
    request[48] = std::byte{0x34};
    request[49] = std::byte{0x12};
    alfa::StationKeyMaterial keys;
    assert(alfa::StationConnectionControlWire::decodeKeyRequest(request, keys));
    assert(keys.groupKeyIndex == 2);
    assert(keys.pairwiseTemporalKey[0] == std::byte{0x11});
    assert(keys.groupTemporalKey[0] == std::byte{0x22});
    assert(keys.groupReceiveSequenceCounter[0] == std::byte{0x34});
    keys.clear();
    assert(std::ranges::all_of(keys.pairwiseTemporalKey, [](std::byte value) {
      return value == std::byte{0};
    }));
  }

  {
    std::vector<std::byte> request(alfa::kStationGroupKeyRequestWireSize);
    write32(request, 0, alfa::kStationConnectionControlVersion);
    write32(request, 4, alfa::kStationGroupKeyRequestWireSize);
    request[8] = std::byte{3};
    std::fill(request.begin() + 16, request.begin() + 32, std::byte{0x33});
    request[32] = std::byte{0x78};
    request[33] = std::byte{0x56};
    alfa::StationGroupKeyMaterial key;
    assert(alfa::StationConnectionControlWire::decodeGroupKeyRequest(request,
                                                                     key));
    assert(key.keyIndex == 3);
    assert(key.temporalKey[0] == std::byte{0x33});
    assert(key.receiveSequenceCounter[0] == std::byte{0x78});
    key.clear();
    assert(std::ranges::all_of(key.temporalKey, [](std::byte value) {
      return value == std::byte{0};
    }));

    request[9] = std::byte{1};
    assert(!alfa::StationConnectionControlWire::decodeGroupKeyRequest(request,
                                                                      key));
  }

  {
    constexpr std::array supplicantRsnInformation{
        std::byte{0x01}, std::byte{0x00}, std::byte{0x00}, std::byte{0x0f},
        std::byte{0xac}, std::byte{0x04}, std::byte{0x01}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x0f}, std::byte{0xac}, std::byte{0x04},
        std::byte{0x01}, std::byte{0x00}, std::byte{0x00}, std::byte{0x0f},
        std::byte{0xac}, std::byte{0x02}, std::byte{0x0c}, std::byte{0x00},
    };
    auto authenticatorRsnInformation = supplicantRsnInformation;
    authenticatorRsnInformation.back() = std::byte{0x8c};
    std::vector<std::byte> profile;
    assert(alfa::StationConnectionControlWire::encodeSecurityProfile(
        supplicantRsnInformation, authenticatorRsnInformation, profile));
    assert(profile.size() == alfa::kStationSecurityProfileWireSize);
    assert(read32(profile, 0) == alfa::kStationSecurityProfileWireVersion);
    assert(read32(profile, 4) == alfa::kStationSecurityProfileWireSize);
    assert(profile[8] ==
           static_cast<std::byte>(supplicantRsnInformation.size()));
    assert(profile[9] == std::byte{0});
    assert(profile[10] == std::byte{2});
    assert(profile[11] == std::byte{4});
    assert(profile[12] == std::byte{4});
    assert(profile[14] ==
           static_cast<std::byte>(authenticatorRsnInformation.size()));
    assert(profile[15] == std::byte{0});
    assert(std::equal(
        supplicantRsnInformation.begin(), supplicantRsnInformation.end(),
        profile.begin() + alfa::kStationSecurityProfileHeaderWireSize));
    assert(std::ranges::all_of(
        profile.begin() + alfa::kStationSecurityProfileHeaderWireSize +
            supplicantRsnInformation.size(),
        profile.begin() + alfa::kStationSecurityProfileHeaderWireSize +
            alfa::kStationSecurityProfileRsnSlotWireSize,
        [](std::byte value) { return value == std::byte{0}; }));
    const auto authenticatorOffset =
        alfa::kStationSecurityProfileHeaderWireSize +
        alfa::kStationSecurityProfileRsnSlotWireSize;
    assert(std::equal(authenticatorRsnInformation.begin(),
                      authenticatorRsnInformation.end(),
                      profile.begin() + authenticatorOffset));
    assert(std::ranges::all_of(
        profile.begin() + authenticatorOffset +
            authenticatorRsnInformation.size(),
        profile.end(), [](std::byte value) { return value == std::byte{0}; }));
  }

  return 0;
}
