#include "PassiveScanParser.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

void append(std::vector<std::byte> &bytes,
            std::initializer_list<std::uint8_t> values) {
  for (const auto value : values) {
    bytes.push_back(static_cast<std::byte>(value));
  }
}

void appendElement(std::vector<std::byte> &bytes, std::uint8_t identifier,
                   std::initializer_list<std::uint8_t> value) {
  bytes.push_back(static_cast<std::byte>(identifier));
  bytes.push_back(static_cast<std::byte>(value.size()));
  append(bytes, value);
}

std::vector<std::byte> beacon(std::uint8_t subtype = 8) {
  std::vector<std::byte> bytes(36);
  bytes[0] = static_cast<std::byte>(subtype << 4U);
  for (std::size_t index = 0; index < 6; ++index) {
    bytes[16 + index] = static_cast<std::byte>(0x10U + index);
  }
  bytes[32] = std::byte{100};
  bytes[34] = std::byte{0x11};
  appendElement(bytes, 0, {'T', 'e', 's', 't'});
  appendElement(bytes, 1, {0x82, 0x84, 0x8b, 0x96});
  appendElement(bytes, 3, {6});
  appendElement(bytes, 5, {0, 2, 0, 0});
  return bytes;
}

alfa::Mt7921RxFrameView view(const std::vector<std::byte> &bytes) {
  alfa::Mt7921RxFrameView frame;
  frame.bytes = bytes;
  frame.channel = {1, alfa::RadioBand::band2GHz};
  frame.signalDbm = -37;
  return frame;
}

} // namespace

int main() {
  auto openBytes = beacon();
  const auto open = alfa::PassiveScanParser::parse(view(openBytes));
  assert(open.disposition == alfa::PassiveScanParseDisposition::complete);
  assert(open.network.ssidLength == 4);
  assert(open.network.ssid[0] == std::byte{'T'});
  assert(open.network.bssid.bytes[0] == 0x10);
  assert(open.network.channel.number == 6);
  assert(open.network.channel.band == alfa::RadioBand::band2GHz);
  assert(open.network.signalDbm == -37);
  assert(open.network.beaconIntervalTimeUnits == 100);
  assert(open.network.security == alfa::WifiSecurity::wep);
  assert(!open.network.probeResponse);
  assert(open.network.supportedRateCount == 4);
  assert(open.network.dtimPeriod == 2);
  assert(!open.network.associationMetadataComplete);

  auto wpa2Bytes = beacon(5);
  appendElement(wpa2Bytes, 48,
                {1, 0, 0x00, 0x0f, 0xac, 4, 1, 0, 0x00, 0x0f, 0xac, 4, 1, 0,
                 0x00, 0x0f, 0xac, 2});
  appendElement(wpa2Bytes, 50, {0x0c, 0x12, 0x18, 0x24});
  appendElement(wpa2Bytes, 221, {0x00, 0x50, 0xf2, 0x02, 0x01, 0x01});
  const auto wpa2 = alfa::PassiveScanParser::parse(view(wpa2Bytes));
  assert(wpa2.disposition == alfa::PassiveScanParseDisposition::complete);
  assert(wpa2.network.security == alfa::WifiSecurity::wpa2Personal);
  assert(wpa2.network.probeResponse);
  assert(wpa2.network.extendedSupportedRateCount == 4);
  assert(wpa2.network.rsnInformationLength == 18);
  assert(wpa2.network.qosEnabled);
  assert(wpa2.network.associationMetadataComplete);

  auto vhtBytes = beacon();
  appendElement(vhtBytes, 45,
                {0xf3, 0x09, 0x13, 0xff, 0xff, 0, 0, 0, 0, 0, 0, 0, 0,
                 0,    0,    1,    0,    0,    0, 0, 0, 0, 0, 0, 0, 0});
  appendElement(vhtBytes, 61, {100, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                               0,   0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
  appendElement(vhtBytes, 191,
                {0xb2, 0x71, 0x90, 0x33, 0xfa, 0xff, 0, 0, 0xfa, 0xff, 0, 0});
  appendElement(vhtBytes, 192, {1, 106, 0, 0xff, 0xff});
  appendElement(vhtBytes, 255,
                {35,   0x01, 0x08, 0x08, 0x1a, 0x44, 0x00, 0x44,
                 0x70, 0xce, 0x12, 0x0d, 0xc0, 0xb3, 0x06, 0x42,
                 0xbf, 0x00, 0xfa, 0xff, 0xfa, 0xff, 0x08, 0x00});
  auto heCapabilitiesOnlyView = view(vhtBytes);
  heCapabilitiesOnlyView.channel = {100, alfa::RadioBand::band5GHz};
  const auto heCapabilitiesOnly =
      alfa::PassiveScanParser::parse(heCapabilitiesOnlyView);
  assert(heCapabilitiesOnly.network.heCapabilitiesPresent);
  assert(!heCapabilitiesOnly.network.heOperationPresent);
  assert(!heCapabilitiesOnly.network.heSupported);
  appendElement(vhtBytes, 255, {36, 0x54, 0x15, 0x00, 0x11, 0xfa, 0xff});
  auto vhtView = view(vhtBytes);
  vhtView.channel = {100, alfa::RadioBand::band5GHz};
  const auto vht = alfa::PassiveScanParser::parse(vhtView);
  assert(vht.disposition == alfa::PassiveScanParseDisposition::complete);
  assert(vht.network.htSupported);
  assert(vht.network.vhtSupported);
  assert(vht.network.heSupported);
  assert(vht.network.heCapabilitiesPresent);
  assert(vht.network.heOperationPresent);
  assert(vht.network.htCapabilities == 0x09f3);
  assert(vht.network.htAmpduParameters == 0x13);
  assert(vht.network.htMcsReceiveMask[0] == 0xff);
  assert(vht.network.htMcsReceiveMask[1] == 0xff);
  assert(vht.network.vhtCapabilities == 0x339071b2);
  assert(vht.network.vhtReceiveMcsMap == 0xfffa);
  assert(vht.network.heMacCapabilities[3] == 0x1a);
  assert(vht.network.hePhyCapabilities[6] == 0xb3);
  assert(vht.network.heReceiveMcsMap80 == 0xfffa);
  assert(vht.network.heTransmitMcsMap80 == 0xfffa);
  assert(vht.network.heDefaultPeDuration == 4);
  assert(vht.network.heRtsThreshold == 341);
  assert(vht.network.heBssColorEnabled);
  assert(vht.network.heBssColor == 17);
  assert(vht.network.channelDefinition.primary.number == 100);
  assert(vht.network.channelDefinition.centerChannel == 106);
  assert(vht.network.channelDefinition.width == alfa::ChannelWidth::mhz80);

  auto malformedHeOperationBytes = vhtBytes;
  malformedHeOperationBytes.resize(malformedHeOperationBytes.size() - 9);
  appendElement(malformedHeOperationBytes, 255,
                {36, 0x00, 0x40, 0x00, 0x00, 0xfa, 0xff});
  auto malformedHeOperationView = view(malformedHeOperationBytes);
  malformedHeOperationView.channel = {100, alfa::RadioBand::band5GHz};
  const auto malformedHeOperation =
      alfa::PassiveScanParser::parse(malformedHeOperationView);
  assert(malformedHeOperation.disposition ==
         alfa::PassiveScanParseDisposition::complete);
  assert(malformedHeOperation.network.heCapabilitiesPresent);
  assert(!malformedHeOperation.network.heOperationPresent);
  assert(!malformedHeOperation.network.heSupported);

  alfa::PassiveScanDatabase heDatabase;
  heDatabase.observe(heCapabilitiesOnly.network, 1);
  auto operationOnly = vht.network;
  operationOnly.heMacCapabilities = {};
  operationOnly.hePhyCapabilities = {};
  operationOnly.heReceiveMcsMap80 = 0xffff;
  operationOnly.heTransmitMcsMap80 = 0xffff;
  operationOnly.heCapabilitiesPresent = false;
  operationOnly.heSupported = false;
  heDatabase.observe(operationOnly, 2);
  assert(heDatabase.records()[0].network.heSupported);
  assert(heDatabase.records()[0].network.heReceiveMcsMap80 == 0xfffa);

  auto transitionBytes = beacon();
  appendElement(transitionBytes, 48,
                {1, 0, 0x00, 0x0f, 0xac, 4,    1, 0,    0x00, 0x0f, 0xac,
                 4, 2, 0,    0x00, 0x0f, 0xac, 2, 0x00, 0x0f, 0xac, 8});
  const auto transition = alfa::PassiveScanParser::parse(view(transitionBytes));
  assert(transition.network.security == alfa::WifiSecurity::mixed);
  assert(transition.network.associationMetadataComplete);
  assert(alfa::supportsWpa2Personal(transition.network.security,
                                    transition.network.securityCapabilities));

  auto oweBytes = beacon();
  appendElement(oweBytes, 48,
                {1, 0, 0x00, 0x0f, 0xac, 4, 1, 0, 0x00, 0x0f, 0xac, 4, 1, 0,
                 0x00, 0x0f, 0xac, 18});
  const auto owe = alfa::PassiveScanParser::parse(view(oweBytes));
  assert(owe.network.security == alfa::WifiSecurity::owe);

  auto ignoredBytes = beacon();
  ignoredBytes[0] = std::byte{0x08};
  assert(alfa::PassiveScanParser::parse(view(ignoredBytes)).disposition ==
         alfa::PassiveScanParseDisposition::ignored);

  auto truncated = beacon();
  truncated.push_back(std::byte{48});
  assert(alfa::PassiveScanParser::parse(view(truncated)).disposition ==
         alfa::PassiveScanParseDisposition::malformed);

  alfa::PassiveScanDatabase database;
  database.observe(wpa2.network, 10);
  assert(database.size() == 1);
  auto hidden = wpa2.network;
  hidden.ssidLength = 0;
  hidden.signalDbm = -20;
  database.observe(hidden, 11);
  assert(database.size() == 1);
  assert(database.records()[0].observationCount == 2);
  assert(database.records()[0].network.signalDbm == -29);
  assert(database.records()[0].network.ssidLength == 4);
  database.observe(open.network, 12);
  assert(database.size() == 1);

  auto other = open.network;
  other.bssid.bytes[0] = 0x99;
  database.observe(other, 13);
  assert(database.size() == 2);

  alfa::PassiveScanDatabase signalDatabase;
  auto signalSample = wpa2.network;
  signalSample.signalDbm = -68;
  signalDatabase.observe(signalSample, 1);
  signalSample.signalDbm = -74;
  signalDatabase.observe(signalSample, 2);
  assert(signalDatabase.records()[0].network.signalDbm == -71);
  assert(signalDatabase.records()[0].cumulativeSignalSum == -142);
  assert(signalDatabase.records()[0].validSignalSampleCount == 2);
  signalSample.signalDbm = std::numeric_limits<std::int8_t>::min();
  signalDatabase.observe(signalSample, 3);
  assert(signalDatabase.records()[0].network.signalDbm == -71);
  signalSample.signalDbm = -80;
  for (std::uint64_t sequence = 4; sequence < 12; ++sequence) {
    signalDatabase.observe(signalSample, sequence);
  }
  assert(signalDatabase.records()[0].network.signalDbm == -80);
  assert(signalDatabase.records()[0].cumulativeSignalSum == -782);
  assert(signalDatabase.records()[0].validSignalSampleCount == 10);

  database.clear();
  assert(database.size() == 0);
  return 0;
}
