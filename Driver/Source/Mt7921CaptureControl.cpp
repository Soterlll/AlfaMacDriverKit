#include "Mt7921CaptureControl.hpp"

#include <algorithm>

namespace alfa {
namespace {

void write16(std::span<std::byte> output, std::size_t offset,
             std::uint16_t value) noexcept {
  output[offset] = static_cast<std::byte>(value);
  output[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void write32(std::span<std::byte> output, std::size_t offset,
             std::uint32_t value) noexcept {
  for (std::size_t index = 0; index < 4; ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

void write64(std::span<std::byte> output, std::size_t offset,
             std::uint64_t value) noexcept {
  for (std::size_t index = 0; index < 8; ++index) {
    output[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

void encodeScanRecord(std::span<std::byte> output,
                      const PassiveScanRecord &record) {
  std::copy(record.network.ssid.begin(), record.network.ssid.end(),
            output.begin());
  output[32] = static_cast<std::byte>(record.network.ssidLength);
  output[33] = static_cast<std::byte>(record.network.security);
  output[34] = static_cast<std::byte>(record.network.channel.band);
  output[35] = static_cast<std::byte>(record.network.probeResponse ? 1U : 0U);
  std::transform(
      record.network.bssid.bytes.begin(), record.network.bssid.bytes.end(),
      output.begin() + 36,
      [](std::uint8_t value) { return static_cast<std::byte>(value); });
  output[42] = static_cast<std::byte>(record.network.signalDbm);
  write16(output, 44, record.network.channel.number);
  write16(output, 46, record.network.beaconIntervalTimeUnits);
  write16(output, 48, record.network.capabilityInformation);
  write16(output, 50, record.network.securityCapabilities);
  write64(output, 52, record.lastSeenSequence);
  write64(output, 60, record.observationCount);
  write64(output, 68, static_cast<std::uint64_t>(record.cumulativeSignalSum));
  write64(output, 76, record.validSignalSampleCount);
}

void encodeBlockAckRecord(std::span<std::byte> output, std::size_t offset,
                          const Mt7921BlockAckActionTxRecord &record) noexcept {
  write64(output, offset, record.recordSequence);
  write64(output, offset + 8, record.transmission.baselineSequence);
  write64(output, offset + 16, record.txStatus.sequence);
  write16(output, offset + 24, record.transmission.frameSequenceNumber);
  write16(output, offset + 26, record.transmission.statusCode);
  write16(output, offset + 28, record.transmission.startingSequenceNumber);
  write16(output, offset + 30, record.transmission.windowSize);
  output[offset + 32] =
      static_cast<std::byte>(record.transmission.packetIdentifier);
  output[offset + 33] = static_cast<std::byte>(record.transmission.action);
  output[offset + 34] = static_cast<std::byte>(record.transmission.dialogToken);
  output[offset + 35] =
      static_cast<std::byte>(record.transmission.trafficIdentifier);
  output[offset + 36] =
      static_cast<std::byte>(record.transmission.extensionData);
  output[offset + 37] = static_cast<std::byte>(record.txStatus.status.state);
  output[offset + 38] =
      static_cast<std::byte>(record.txStatus.status.transmissionCount);
  output[offset + 39] = static_cast<std::byte>(
      (record.valid ? 1U : 0U) | (record.txStatusReceived ? 2U : 0U) |
      (record.txStatus.status.acknowledged ? 4U : 0U) |
      (record.transmission.amsduSupported ? 8U : 0U) |
      (record.transmission.extensionPresent ? 16U : 0U));
}

} // namespace

std::vector<std::byte>
Mt7921CaptureControlWire::encodePacket(std::span<const std::byte> packet,
                                       std::uint64_t completionTimestamp) {
  std::vector<std::byte> output(kCapturePacketHeaderWireSize + packet.size());
  write32(output, 0, kCapturePacketWireVersion);
  write32(output, 4, static_cast<std::uint32_t>(packet.size()));
  write64(output, 8, completionTimestamp);
  std::copy(packet.begin(), packet.end(),
            output.begin() + kCapturePacketHeaderWireSize);
  return output;
}

std::vector<std::byte> Mt7921CaptureControlWire::encodeScanSnapshot(
    std::span<const PassiveScanRecord> records) {
  const std::size_t count =
      std::min(records.size(), PassiveScanDatabase::kCapacity);
  std::vector<std::byte> output(kScanSnapshotHeaderWireSize +
                                count * kScanRecordWireSize);
  write32(output, 0, kScanSnapshotWireVersion);
  write32(output, 4, static_cast<std::uint32_t>(count));
  write32(output, 8, kScanRecordWireSize);
  for (std::size_t index = 0; index < count; ++index) {
    encodeScanRecord(
        std::span<std::byte>(output).subspan(kScanSnapshotHeaderWireSize +
                                                 index * kScanRecordWireSize,
                                             kScanRecordWireSize),
        records[index]);
  }
  return output;
}

std::array<std::byte, kCaptureStatisticsWireSize>
Mt7921CaptureControlWire::encodeStatistics(
    const Mt7921CaptureStatistics &statistics) noexcept {
  std::array<std::byte, kCaptureStatisticsWireSize> output{};
  write32(output, 0, kCaptureControlVersion);
  write32(output, 4, 15);
  write64(output, 8, statistics.pipeline.transfers);
  write64(output, 16, statistics.pipeline.frames);
  write64(output, 24, statistics.pipeline.scanObservations);
  write64(output, 32, statistics.pipeline.txStatuses);
  write64(output, 40, statistics.pipeline.mcuEvents);
  write64(output, 48, statistics.pipeline.auxiliaryPackets);
  write64(output, 56, statistics.pipeline.malformedTransfers);
  write64(output, 64, statistics.pipeline.incompleteTransfers);
  write64(output, 72, statistics.pipeline.radiotapFailures);
  write64(output, 80, statistics.droppedMcuPackets);
  write64(output, 88, statistics.droppedCapturePackets);
  write64(output, 96, statistics.receivedTxStatuses);
  write64(output, 104, statistics.auxiliaryPackets);
  write64(output, 112, statistics.lastTxStatusWord);
  write32(output, 120, static_cast<std::uint32_t>(statistics.lastIoError));
  return output;
}

std::array<std::byte, kRxPhyDiagnosticsWireSize>
Mt7921CaptureControlWire::encodeRxPhyDiagnostics(
    const Mt7921RxPhyDiagnosticsSnapshot &diagnostics) noexcept {
  std::array<std::byte, kRxPhyDiagnosticsWireSize> output{};
  write32(output, 0, kRxPhyDiagnosticsWireVersion);
  write32(output, 4, 131);

  const std::array baseCounters{
      diagnostics.snapshotSequence,
      diagnostics.targetDataFrames,
      diagnostics.ampduFrames,
      diagnostics.nonAmpduFrames,
      diagnostics.missingAmpduStatusFrames,
      diagnostics.rateVectorFrames,
      diagnostics.missingRateVectorFrames,
      diagnostics.missingSequenceFrames,
      diagnostics.ampduGroups,
      diagnostics.ampduMpdus,
      diagnostics.ampduDescriptorFrames,
      diagnostics.maximumMpdusPerAmpdu,
      diagnostics.ampduFramesMissingTimestamp,
      diagnostics.uncountedMcsFrames,
  };
  std::size_t offset = 8;
  const auto writeCounters = [&output, &offset](const auto &counters) {
    for (const std::uint64_t value : counters) {
      write64(output, offset, value);
      offset += sizeof(std::uint64_t);
    }
  };
  writeCounters(baseCounters);
  writeCounters(diagnostics.ampduGroupCounts);
  writeCounters(diagnostics.phyModeCounts);
  writeCounters(diagnostics.bandwidthCounts);
  writeCounters(diagnostics.spatialStreamCounts);
  writeCounters(diagnostics.mcsCounts);

  write32(output, 600, diagnostics.lastHardwareTimestamp);
  write16(output, 604, diagnostics.lastSequenceNumber);
  output[606] = static_cast<std::byte>(diagnostics.lastAmpduStatus);
  output[607] = static_cast<std::byte>(diagnostics.lastSpatialStreams);
  output[608] = static_cast<std::byte>(diagnostics.lastMcs);
  output[609] = static_cast<std::byte>(diagnostics.lastBandwidth);
  output[610] = static_cast<std::byte>(diagnostics.lastPhyMode);
  output[611] =
      static_cast<std::byte>((diagnostics.lastSequenceNumberPresent ? 1U : 0U) |
                             (diagnostics.lastRateVectorPresent ? 2U : 0U) |
                             (diagnostics.currentAmpduMpdus != 0 ? 4U : 0U));
  write32(output, 612, diagnostics.currentAmpduTimestamp);
  write64(output, 616, diagnostics.currentAmpduDescriptorFrames);
  write64(output, 624, diagnostics.currentAmpduMpdus);
  std::size_t signalOffset = 632;
  for (const std::uint64_t count : diagnostics.signalPathSampleCounts) {
    write64(output, signalOffset, count);
    signalOffset += sizeof(std::uint64_t);
  }
  for (const std::int64_t sum : diagnostics.signalPathDbmSums) {
    write64(output, signalOffset, static_cast<std::uint64_t>(sum));
    signalOffset += sizeof(std::uint64_t);
  }
  for (const std::int8_t signal : diagnostics.signalPathMinimumDbm) {
    output[signalOffset++] = static_cast<std::byte>(signal);
  }
  for (const std::int8_t signal : diagnostics.signalPathMaximumDbm) {
    output[signalOffset++] = static_cast<std::byte>(signal);
  }
  for (const std::int8_t signal : diagnostics.lastSignalPathDbm) {
    output[signalOffset++] = static_cast<std::byte>(signal);
  }
  output[signalOffset] =
      static_cast<std::byte>(diagnostics.lastEnabledSignalPaths);
  const std::array retryAndBlockAckCounters{
      diagnostics.targetDataRetryFrames, diagnostics.targetAmpduRetryFrames,
      diagnostics.blockAckRequestFrames, diagnostics.blockAckRequestRetryFrames,
      diagnostics.blockAckFrames,
  };
  offset = 720;
  writeCounters(retryAndBlockAckCounters);
  writeCounters(diagnostics.qosAckPolicyCounts);
  const std::array fcsErrorCounters{
      diagnostics.observedFrameDescriptors,
      diagnostics.fcsErrorFrames,
      diagnostics.fcsErrorRateVectorFrames,
      diagnostics.peerFcsErrorFrames,
  };
  offset = 792;
  writeCounters(fcsErrorCounters);
  writeCounters(diagnostics.fcsErrorBandwidthCounts);
  writeCounters(diagnostics.fcsErrorMcsCounts);
  return output;
}

std::array<std::byte, kStationBssRlmDiagnosticsWireSize>
Mt7921CaptureControlWire::encodeStationBssRlmDiagnostics(
    const StationBssRlmDiagnosticsSnapshot &diagnostics) noexcept {
  std::array<std::byte, kStationBssRlmDiagnosticsWireSize> output{};
  write32(output, 0, kStationBssRlmDiagnosticsWireVersion);
  write32(output, 4, 13);
  write64(output, 8, diagnostics.sequence);
  write16(output, 16, diagnostics.channelDefinition.primary.number);
  write16(output, 18, diagnostics.channelDefinition.centerChannel);
  write32(output, 20, static_cast<std::uint32_t>(diagnostics.firmwareError));
  output[24] =
      static_cast<std::byte>(diagnostics.channelDefinition.primary.band);
  output[25] = static_cast<std::byte>(diagnostics.channelDefinition.width);
  output[26] = static_cast<std::byte>(diagnostics.encodedPrimaryChannel);
  output[27] = static_cast<std::byte>(diagnostics.encodedCenterChannel);
  output[28] = static_cast<std::byte>(diagnostics.encodedBandwidth);
  output[29] = static_cast<std::byte>(diagnostics.encodedHtOperation);
  output[30] = static_cast<std::byte>(diagnostics.encodedSecondaryOffset);
  output[31] = static_cast<std::byte>(diagnostics.encodedBand);
  output[32] = static_cast<std::byte>((diagnostics.valid ? 1U : 0U) |
                                      (diagnostics.firmwareAccepted ? 2U : 0U));
  return output;
}

std::array<std::byte, kRadioChannelCommandDiagnosticsWireSize>
Mt7921CaptureControlWire::encodeRadioChannelCommandDiagnostics(
    const RadioChannelCommandDiagnosticsSnapshot &diagnostics) noexcept {
  std::array<std::byte, kRadioChannelCommandDiagnosticsWireSize> output{};
  write32(output, 0, kRadioChannelCommandDiagnosticsWireVersion);
  write32(output, 4, 17);
  write64(output, 8, diagnostics.sequence);
  write16(output, 16, diagnostics.channelDefinition.primary.number);
  write16(output, 18, diagnostics.channelDefinition.centerChannel);
  write32(output, 20, static_cast<std::uint32_t>(diagnostics.commandError));
  output[24] =
      static_cast<std::byte>(diagnostics.channelDefinition.primary.band);
  output[25] = static_cast<std::byte>(diagnostics.channelDefinition.width);
  write16(output, 26, diagnostics.commandIdentifier);
  output[28] = static_cast<std::byte>(diagnostics.encodedControlChannel);
  output[29] = static_cast<std::byte>(diagnostics.encodedCenterChannel);
  output[30] = static_cast<std::byte>(diagnostics.encodedBandwidth);
  output[31] = static_cast<std::byte>(diagnostics.encodedTxStreams);
  output[32] = static_cast<std::byte>(diagnostics.encodedRxStreams);
  output[33] = static_cast<std::byte>(diagnostics.encodedSwitchReason);
  output[34] = static_cast<std::byte>(diagnostics.encodedBandIndex);
  output[35] = static_cast<std::byte>(diagnostics.encodedCenterChannel2);
  output[36] = static_cast<std::byte>(diagnostics.encodedChannelBand);
  output[37] =
      static_cast<std::byte>((diagnostics.valid ? 1U : 0U) |
                             (diagnostics.responseCompleted ? 2U : 0U));
  return output;
}

std::array<std::byte, kBlockAckDiagnosticsWireSize>
Mt7921CaptureControlWire::encodeBlockAckDiagnostics(
    const Mt7921BlockAckDiagnosticsSnapshot &diagnostics) noexcept {
  std::array<std::byte, kBlockAckDiagnosticsWireSize> output{};
  write32(output, 0, kBlockAckDiagnosticsWireVersion);
  write32(output, 4, 27);
  write64(output, 8, diagnostics.snapshotSequence);
  encodeBlockAckRecord(output, 16, diagnostics.request);
  encodeBlockAckRecord(output, 64, diagnostics.response);
  return output;
}

Mt7921CaptureControl::Mt7921CaptureControl(Mt7921CaptureSource &source) noexcept
    : source_(source) {}

std::error_code Mt7921CaptureControl::handle(std::uint64_t selector,
                                             std::span<const std::byte> input,
                                             std::vector<std::byte> &output) {
  output.clear();
  if (!input.empty()) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  switch (selector) {
  case kCaptureNextSelector: {
    CapturedRadiotapPacket packet;
    if (!source_.copyNextCapture(packet)) {
      return std::make_error_code(std::errc::resource_unavailable_try_again);
    }
    if (packet.bytes.empty() ||
        packet.bytes.size() > kMaximumRadiotapPacketSize) {
      return std::make_error_code(std::errc::message_size);
    }
    output = Mt7921CaptureControlWire::encodePacket(packet.bytes,
                                                    packet.completionTimestamp);
    return {};
  }
  case kScanSnapshotSelector: {
    std::array<PassiveScanRecord, PassiveScanDatabase::kCapacity> records{};
    std::size_t count = 0;
    source_.copyScanSnapshot(records, count);
    if (count > records.size()) {
      return std::make_error_code(std::errc::value_too_large);
    }
    output = Mt7921CaptureControlWire::encodeScanSnapshot(
        std::span<const PassiveScanRecord>(records.data(), count));
    return {};
  }
  case kCaptureStatisticsSelector: {
    const auto encoded =
        Mt7921CaptureControlWire::encodeStatistics(source_.captureStatistics());
    output.assign(encoded.begin(), encoded.end());
    return {};
  }
  case kRxPhyDiagnosticsSelector: {
    const auto encoded = Mt7921CaptureControlWire::encodeRxPhyDiagnostics(
        source_.rxPhyDiagnostics());
    output.assign(encoded.begin(), encoded.end());
    return {};
  }
  case kStationBssRlmDiagnosticsSelector: {
    const auto encoded =
        Mt7921CaptureControlWire::encodeStationBssRlmDiagnostics(
            source_.stationBssRlmDiagnostics());
    output.assign(encoded.begin(), encoded.end());
    return {};
  }
  case kRadioChannelCommandDiagnosticsSelector: {
    const auto encoded =
        Mt7921CaptureControlWire::encodeRadioChannelCommandDiagnostics(
            source_.radioChannelCommandDiagnostics());
    output.assign(encoded.begin(), encoded.end());
    return {};
  }
  case kBlockAckDiagnosticsSelector: {
    const auto encoded = Mt7921CaptureControlWire::encodeBlockAckDiagnostics(
        source_.blockAckDiagnostics());
    output.assign(encoded.begin(), encoded.end());
    return {};
  }
  default:
    return std::make_error_code(std::errc::function_not_supported);
  }
}

} // namespace alfa
