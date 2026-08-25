#include "Mt7921CaptureControl.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

std::uint16_t read16(std::span<const std::byte> bytes, std::size_t offset) {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

std::uint32_t read32(std::span<const std::byte> bytes, std::size_t offset) {
  return std::to_integer<std::uint32_t>(bytes[offset]) |
         (std::to_integer<std::uint32_t>(bytes[offset + 1]) << 8U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 16U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 3]) << 24U);
}

std::uint64_t read64(std::span<const std::byte> bytes, std::size_t offset) {
  std::uint64_t value = 0;
  for (std::size_t index = 0; index < 8; ++index) {
    value |= std::to_integer<std::uint64_t>(bytes[offset + index])
             << (index * 8U);
  }
  return value;
}

class FakeSource final : public alfa::Mt7921CaptureSource {
public:
  bool hasPacket{true};
  alfa::CapturedRadiotapPacket packet{
      {std::byte{0}, std::byte{0}, std::byte{8}, std::byte{0}}, 123};
  std::array<alfa::PassiveScanRecord, alfa::PassiveScanDatabase::kCapacity>
      records{};
  std::size_t count{1};
  alfa::Mt7921CaptureStatistics statistics{};
  alfa::Mt7921RxPhyDiagnosticsSnapshot phyDiagnostics{};
  alfa::StationBssRlmDiagnosticsSnapshot bssRlmDiagnostics{};
  alfa::RadioChannelCommandDiagnosticsSnapshot channelCommandDiagnostics{};
  alfa::Mt7921BlockAckDiagnosticsSnapshot blockAckSnapshot{};

  bool copyNextCapture(alfa::CapturedRadiotapPacket &output) noexcept override {
    if (!hasPacket) {
      return false;
    }
    output = packet;
    hasPacket = false;
    return true;
  }

  void copyScanSnapshot(
      std::array<alfa::PassiveScanRecord, alfa::PassiveScanDatabase::kCapacity>
          &output,
      std::size_t &outputCount) noexcept override {
    output = records;
    outputCount = count;
  }

  alfa::Mt7921CaptureStatistics captureStatistics() noexcept override {
    return statistics;
  }

  alfa::Mt7921RxPhyDiagnosticsSnapshot rxPhyDiagnostics() noexcept override {
    return phyDiagnostics;
  }

  alfa::StationBssRlmDiagnosticsSnapshot
  stationBssRlmDiagnostics() noexcept override {
    return bssRlmDiagnostics;
  }

  alfa::RadioChannelCommandDiagnosticsSnapshot
  radioChannelCommandDiagnostics() noexcept override {
    return channelCommandDiagnostics;
  }

  alfa::Mt7921BlockAckDiagnosticsSnapshot
  blockAckDiagnostics() noexcept override {
    return blockAckSnapshot;
  }
};

} // namespace

int main() {
  FakeSource source;
  auto &network = source.records[0].network;
  network.ssid[0] = std::byte{'A'};
  network.ssid[1] = std::byte{'P'};
  network.ssidLength = 2;
  network.security = alfa::WifiSecurity::wpa3Personal;
  network.channel = {36, alfa::RadioBand::band5GHz};
  network.signalDbm = -42;
  network.bssid.bytes = {0, 1, 2, 3, 4, 5};
  network.probeResponse = true;
  network.beaconIntervalTimeUnits = 100;
  network.securityCapabilities = 0x28;
  source.records[0].lastSeenSequence = 11;
  source.records[0].observationCount = 7;
  source.records[0].cumulativeSignalSum = -294;
  source.records[0].validSignalSampleCount = 7;
  source.statistics.pipeline.transfers = 12;
  source.statistics.pipeline.frames = 9;
  source.statistics.droppedCapturePackets = 3;
  source.statistics.lastIoError = -4;
  source.phyDiagnostics.snapshotSequence = 101;
  source.phyDiagnostics.targetDataFrames = 99;
  source.phyDiagnostics.ampduFrames = 98;
  source.phyDiagnostics.ampduGroups = 20;
  source.phyDiagnostics.ampduMpdus = 40;
  source.phyDiagnostics.ampduGroupCounts[1] = 20;
  source.phyDiagnostics.phyModeCounts[4] = 99;
  source.phyDiagnostics.bandwidthCounts[2] = 99;
  source.phyDiagnostics.spatialStreamCounts[1] = 99;
  source.phyDiagnostics.mcsCounts[7] = 99;
  source.phyDiagnostics.signalPathSampleCounts = {99, 99, 0, 0};
  source.phyDiagnostics.signalPathDbmSums = {-5940, -6237, 0, 0};
  source.phyDiagnostics.signalPathMinimumDbm = {-70, -73, 0, 0};
  source.phyDiagnostics.signalPathMaximumDbm = {-50, -54, 0, 0};
  source.phyDiagnostics.lastSignalPathDbm = {-61, -64, 0, 0};
  source.phyDiagnostics.lastEnabledSignalPaths = 3;
  source.phyDiagnostics.lastHardwareTimestamp = 1234;
  source.phyDiagnostics.lastSequenceNumber = 77;
  source.phyDiagnostics.lastSequenceNumberPresent = true;
  source.phyDiagnostics.lastAmpduStatus = alfa::Mt7921RxAmpduStatus::ampdu;
  source.phyDiagnostics.lastRateVectorPresent = true;
  source.phyDiagnostics.currentAmpduTimestamp = 1234;
  source.phyDiagnostics.currentAmpduDescriptorFrames = 3;
  source.phyDiagnostics.currentAmpduMpdus = 2;
  source.phyDiagnostics.targetDataRetryFrames = 7;
  source.phyDiagnostics.targetAmpduRetryFrames = 6;
  source.phyDiagnostics.blockAckRequestFrames = 5;
  source.phyDiagnostics.blockAckRequestRetryFrames = 4;
  source.phyDiagnostics.blockAckFrames = 3;
  source.phyDiagnostics.qosAckPolicyCounts = {90, 8, 1, 0};
  source.phyDiagnostics.observedFrameDescriptors = 100;
  source.phyDiagnostics.fcsErrorFrames = 11;
  source.phyDiagnostics.fcsErrorRateVectorFrames = 10;
  source.phyDiagnostics.peerFcsErrorFrames = 8;
  source.phyDiagnostics.fcsErrorBandwidthCounts[2] = 10;
  source.phyDiagnostics.fcsErrorMcsCounts[7] = 10;
  source.bssRlmDiagnostics = {
      .sequence = 7,
      .channelDefinition = {{116, alfa::RadioBand::band5GHz},
                            122,
                            alfa::ChannelWidth::mhz80},
      .firmwareError = 0,
      .encodedPrimaryChannel = 116,
      .encodedCenterChannel = 122,
      .encodedBandwidth = 2,
      .encodedHtOperation = 4,
      .encodedSecondaryOffset = 1,
      .encodedBand = 1,
      .valid = true,
      .firmwareAccepted = true,
  };
  source.channelCommandDiagnostics = {
      .sequence = 8,
      .channelDefinition = {{116, alfa::RadioBand::band5GHz},
                            122,
                            alfa::ChannelWidth::mhz80},
      .commandError = 0,
      .commandIdentifier = 0x08,
      .encodedControlChannel = 116,
      .encodedCenterChannel = 122,
      .encodedBandwidth = 2,
      .encodedTxStreams = 2,
      .encodedRxStreams = 2,
      .encodedSwitchReason = 0,
      .encodedBandIndex = 0,
      .encodedCenterChannel2 = 0,
      .encodedChannelBand = 1,
      .valid = true,
      .responseCompleted = true,
  };
  source.blockAckSnapshot.snapshotSequence = 2;
  source.blockAckSnapshot.request = {
      .transmission =
          {
              .action = alfa::Mt7921BlockAckActionType::request,
              .baselineSequence = 100,
              .frameSequenceNumber = 17,
              .startingSequenceNumber = 1,
              .windowSize = 64,
              .packetIdentifier = 5,
              .dialogToken = 1,
              .trafficIdentifier = 0,
              .extensionData = 1,
              .amsduSupported = true,
              .extensionPresent = true,
          },
      .txStatus =
          {
              .status =
                  {
                      .packetIdentifier = 5,
                      .state = 3,
                      .transmissionCount = 2,
                      .acknowledged = true,
                  },
              .sequence = 101,
          },
      .recordSequence = 1,
      .valid = true,
      .txStatusReceived = true,
  };
  source.blockAckSnapshot.response = {
      .transmission =
          {
              .action = alfa::Mt7921BlockAckActionType::response,
              .baselineSequence = 200,
              .frameSequenceNumber = 18,
              .statusCode = 0,
              .windowSize = 64,
              .packetIdentifier = 6,
              .dialogToken = 2,
              .trafficIdentifier = 0,
              .amsduSupported = true,
          },
      .recordSequence = 2,
      .valid = true,
  };

  alfa::Mt7921CaptureControl control{source};
  std::vector<std::byte> output;
  assert(!control.handle(alfa::kCaptureNextSelector, {}, output));
  assert(output.size() ==
         alfa::kCapturePacketHeaderWireSize + source.packet.bytes.size());
  assert(read32(output, 0) == alfa::kCapturePacketWireVersion);
  assert(read32(output, 4) == source.packet.bytes.size());
  assert(read64(output, 8) == source.packet.completionTimestamp);
  assert(std::equal(output.begin() + alfa::kCapturePacketHeaderWireSize,
                    output.end(), source.packet.bytes.begin(),
                    source.packet.bytes.end()));
  assert(control.handle(alfa::kCaptureNextSelector, {}, output) ==
         std::make_error_code(std::errc::resource_unavailable_try_again));

  assert(!control.handle(alfa::kScanSnapshotSelector, {}, output));
  assert(output.size() ==
         alfa::kScanSnapshotHeaderWireSize + alfa::kScanRecordWireSize);
  assert(read32(output, 0) == alfa::kScanSnapshotWireVersion);
  assert(read32(output, 4) == 1);
  assert(read32(output, 8) == alfa::kScanRecordWireSize);
  const std::size_t record = alfa::kScanSnapshotHeaderWireSize;
  assert(output[record] == std::byte{'A'});
  assert(output[record + 1] == std::byte{'P'});
  assert(output[record + 32] == std::byte{2});
  assert(output[record + 33] ==
         static_cast<std::byte>(alfa::WifiSecurity::wpa3Personal));
  assert(output[record + 34] == std::byte{1});
  assert(output[record + 35] == std::byte{1});
  assert(output[record + 42] == static_cast<std::byte>(-42));
  assert(output[record + 44] == std::byte{36});
  assert(read64(output, record + 52) == 11);
  assert(read64(output, record + 60) == 7);
  assert(read64(output, record + 68) ==
         static_cast<std::uint64_t>(std::int64_t{-294}));
  assert(read64(output, record + 76) == 7);

  assert(!control.handle(alfa::kCaptureStatisticsSelector, {}, output));
  assert(output.size() == alfa::kCaptureStatisticsWireSize);
  assert(read32(output, 0) == alfa::kCaptureControlVersion);
  assert(read32(output, 4) == 15);
  assert(read64(output, 8) == 12);
  assert(read64(output, 16) == 9);
  assert(read64(output, 88) == 3);
  assert(read32(output, 120) == static_cast<std::uint32_t>(-4));

  assert(!control.handle(alfa::kRxPhyDiagnosticsSelector, {}, output));
  assert(output.size() == alfa::kRxPhyDiagnosticsWireSize);
  assert(read32(output, 0) == alfa::kRxPhyDiagnosticsWireVersion);
  assert(read32(output, 4) == 131);
  assert(read64(output, 8) == 101);
  assert(read64(output, 16) == 99);
  assert(read64(output, 24) == 98);
  assert(read64(output, 72) == 20);
  assert(read64(output, 80) == 40);
  assert(read64(output, 128) == 20);
  assert(read64(output, 216) == 99);
  assert(read64(output, 264) == 99);
  assert(read64(output, 288) == 99);
  assert(read64(output, 400) == 99);
  assert(read32(output, 600) == 1234);
  assert(read32(output, 612) == 1234);
  assert(read64(output, 616) == 3);
  assert(read64(output, 624) == 2);
  assert(read64(output, 632) == 99);
  assert(read64(output, 640) == 99);
  assert(read64(output, 664) == static_cast<std::uint64_t>(-5940));
  assert(read64(output, 672) == static_cast<std::uint64_t>(-6237));
  assert(output[696] == static_cast<std::byte>(-70));
  assert(output[697] == static_cast<std::byte>(-73));
  assert(output[700] == static_cast<std::byte>(-50));
  assert(output[701] == static_cast<std::byte>(-54));
  assert(output[704] == static_cast<std::byte>(-61));
  assert(output[705] == static_cast<std::byte>(-64));
  assert(output[708] == std::byte{3});
  assert(read64(output, 720) == 7);
  assert(read64(output, 728) == 6);
  assert(read64(output, 736) == 5);
  assert(read64(output, 744) == 4);
  assert(read64(output, 752) == 3);
  assert(read64(output, 760) == 90);
  assert(read64(output, 768) == 8);
  assert(read64(output, 776) == 1);
  assert(read64(output, 792) == 100);
  assert(read64(output, 800) == 11);
  assert(read64(output, 808) == 10);
  assert(read64(output, 816) == 8);
  assert(read64(output, 840) == 10);
  assert(read64(output, 912) == 10);

  assert(!control.handle(alfa::kStationBssRlmDiagnosticsSelector, {}, output));
  assert(output.size() == alfa::kStationBssRlmDiagnosticsWireSize);
  assert(read32(output, 0) == alfa::kStationBssRlmDiagnosticsWireVersion);
  assert(read32(output, 4) == 13);
  assert(read64(output, 8) == 7);
  assert(read16(output, 16) == 116);
  assert(read16(output, 18) == 122);
  assert(read32(output, 20) == 0);
  assert(output[24] == std::byte{1});
  assert(output[25] == std::byte{2});
  assert(output[26] == std::byte{116});
  assert(output[27] == std::byte{122});
  assert(output[28] == std::byte{2});
  assert(output[29] == std::byte{4});
  assert(output[30] == std::byte{1});
  assert(output[31] == std::byte{1});
  assert(output[32] == std::byte{3});
  assert(std::all_of(output.begin() + 33, output.end(),
                     [](std::byte value) { return value == std::byte{0}; }));

  assert(!control.handle(alfa::kRadioChannelCommandDiagnosticsSelector, {},
                         output));
  assert(output.size() == alfa::kRadioChannelCommandDiagnosticsWireSize);
  assert(read32(output, 0) == alfa::kRadioChannelCommandDiagnosticsWireVersion);
  assert(read32(output, 4) == 17);
  assert(read64(output, 8) == 8);
  assert(read16(output, 16) == 116);
  assert(read16(output, 18) == 122);
  assert(read32(output, 20) == 0);
  assert(output[24] == std::byte{1});
  assert(output[25] == std::byte{2});
  assert(read16(output, 26) == 0x08);
  assert(output[28] == std::byte{116});
  assert(output[29] == std::byte{122});
  assert(output[30] == std::byte{2});
  assert(output[31] == std::byte{2});
  assert(output[32] == std::byte{2});
  assert(output[33] == std::byte{0});
  assert(output[34] == std::byte{0});
  assert(output[35] == std::byte{0});
  assert(output[36] == std::byte{1});
  assert(output[37] == std::byte{3});
  assert(std::all_of(output.begin() + 38, output.end(),
                     [](std::byte value) { return value == std::byte{0}; }));

  assert(!control.handle(alfa::kBlockAckDiagnosticsSelector, {}, output));
  assert(output.size() == alfa::kBlockAckDiagnosticsWireSize);
  assert(read32(output, 0) == alfa::kBlockAckDiagnosticsWireVersion);
  assert(read32(output, 4) == 27);
  assert(read64(output, 8) == 2);
  assert(read64(output, 16) == 1);
  assert(read64(output, 24) == 100);
  assert(read64(output, 32) == 101);
  assert(read16(output, 40) == 17);
  assert(read16(output, 44) == 1);
  assert(read16(output, 46) == 64);
  assert(output[48] == std::byte{5});
  assert(output[49] == std::byte{0});
  assert(output[50] == std::byte{1});
  assert(output[51] == std::byte{0});
  assert(output[52] == std::byte{1});
  assert(output[53] == std::byte{3});
  assert(output[54] == std::byte{2});
  assert(output[55] == std::byte{0x1f});
  assert(read64(output, 64) == 2);
  assert(read64(output, 72) == 200);
  assert(read16(output, 88) == 18);
  assert(read16(output, 94) == 64);
  assert(output[96] == std::byte{6});
  assert(output[97] == std::byte{1});
  assert(output[98] == std::byte{2});
  assert(output[103] == std::byte{0x09});

  const std::array invalidInput{std::byte{1}};
  assert(control.handle(alfa::kScanSnapshotSelector, invalidInput, output) ==
         std::make_error_code(std::errc::invalid_argument));
  assert(control.handle(99, {}, output) ==
         std::make_error_code(std::errc::function_not_supported));
  return 0;
}
