#include "Mt7921UsbRxParser.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

void write32(std::vector<std::byte> &bytes, std::size_t offset,
             std::uint32_t value) {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8U);
  bytes[offset + 2] = static_cast<std::byte>(value >> 16U);
  bytes[offset + 3] = static_cast<std::byte>(value >> 24U);
}

std::vector<std::byte> packet(std::size_t length, std::uint8_t type,
                              std::uint8_t flag = 0) {
  std::vector<std::byte> bytes((length + 3U) & ~std::size_t{3U});
  write32(bytes, 0,
          static_cast<std::uint32_t>(length) |
              (static_cast<std::uint32_t>(flag) << 16U) |
              (static_cast<std::uint32_t>(type) << 27U));
  return bytes;
}

} // namespace

int main() {
  const alfa::Channel fallback{6, alfa::RadioBand::band2GHz};

  const std::vector<std::byte> shortPacket(23);
  assert(alfa::Mt7921UsbRxParser::parseOne(shortPacket, fallback).disposition ==
         alfa::Mt7921RxParseDisposition::needMoreData);

  auto invalidLength = packet(24, 2);
  write32(invalidLength, 0, 20U | (2U << 27U));
  assert(
      alfa::Mt7921UsbRxParser::parseOne(invalidLength, fallback).disposition ==
      alfa::Mt7921RxParseDisposition::malformed);

  auto incomplete = packet(40, 7);
  incomplete.resize(32);
  assert(alfa::Mt7921UsbRxParser::parseOne(incomplete, fallback).disposition ==
         alfa::Mt7921RxParseDisposition::needMoreData);

  auto mcu = packet(40, 7);
  auto mcuResult = alfa::Mt7921UsbRxParser::parseOne(mcu, fallback);
  assert(mcuResult.disposition == alfa::Mt7921RxParseDisposition::complete);
  assert(mcuResult.packet.kind == alfa::Mt7921RxPacketKind::mcuEvent);
  assert(mcuResult.packet.hardwarePacketType == 7);
  assert(mcuResult.packet.rawPacket.size() == 40);
  assert(mcuResult.packet.payload.size() == 16);

  auto normalMcu = packet(40, 7, 1);
  write32(normalMcu, 12, 6U << 8U);
  auto normalMcuResult = alfa::Mt7921UsbRxParser::parseOne(normalMcu, fallback);
  assert(normalMcuResult.disposition ==
         alfa::Mt7921RxParseDisposition::complete);
  assert(normalMcuResult.packet.kind == alfa::Mt7921RxPacketKind::frame);
  assert(normalMcuResult.packet.hardwarePacketType == 8);
  assert(normalMcuResult.packet.frame.has_value());
  assert(normalMcuResult.packet.frame->bytes.size() == 16);

  auto frame = packet(34, 2);
  write32(frame, 12, 6U << 8U);
  for (std::size_t index = 24; index < 34; ++index) {
    frame[index] = static_cast<std::byte>(index);
  }
  const auto frameResult = alfa::Mt7921UsbRxParser::parseOne(frame, fallback);
  assert(frameResult.disposition == alfa::Mt7921RxParseDisposition::complete);
  assert(frameResult.packet.kind == alfa::Mt7921RxPacketKind::frame);
  assert(frameResult.packet.consumedBytes == 36);
  assert(frameResult.packet.frame.has_value());
  assert(frameResult.packet.frame->bytes.size() == 10);
  assert(frameResult.packet.frame->channel.number == 6);
  assert(frameResult.packet.frame->channel.band == alfa::RadioBand::band2GHz);
  assert(frameResult.packet.frame->signalDbm == -128);
  assert(frameResult.packet.frame->ampdu);
  assert(frameResult.packet.frame->ampduStatusPresent);

  auto nonAmpduFrame = packet(42, 2);
  write32(nonAmpduFrame, 4, 1U << 12U);
  write32(nonAmpduFrame, 8, 1U << 30U);
  const auto nonAmpduResult =
      alfa::Mt7921UsbRxParser::parseOne(nonAmpduFrame, fallback);
  assert(nonAmpduResult.packet.frame.has_value());
  assert(!nonAmpduResult.packet.frame->ampdu);
  assert(nonAmpduResult.packet.frame->ampduStatusPresent);

  write32(nonAmpduFrame, 8, 0);
  const auto ampduResult =
      alfa::Mt7921UsbRxParser::parseOne(nonAmpduFrame, fallback);
  assert(ampduResult.packet.frame.has_value());
  assert(ampduResult.packet.frame->ampdu);
  assert(ampduResult.packet.frame->ampduStatusPresent);

  auto richFrame = packet(42, 3);
  write32(richFrame, 4, (1U << 13U) | (1U << 27U));
  write32(richFrame, 8, 1U << 30U);
  write32(richFrame, 12, 36U << 8U);
  write32(richFrame, 16, 3U);
  const std::uint32_t vector0 = 12U | (1U << 10U) | (1U << 11U) | (1U << 12U) |
                                (1U << 15U) | (1U << 22U) | (1U << 24U);
  write32(richFrame, 24, vector0);
  write32(richFrame, 28, 160U | (140U << 8U));
  for (std::size_t index = 32; index < 42; ++index) {
    richFrame[index] = static_cast<std::byte>(index);
  }
  const auto richResult =
      alfa::Mt7921UsbRxParser::parseOne(richFrame, fallback);
  assert(richResult.disposition == alfa::Mt7921RxParseDisposition::complete);
  assert(richResult.packet.frame.has_value());
  assert(richResult.packet.frame->channel.number == 36);
  assert(richResult.packet.frame->channel.band == alfa::RadioBand::band5GHz);
  assert(richResult.packet.frame->signalDbm == -30);
  assert(richResult.packet.frame->signalPathDbm[1] == -40);
  assert(richResult.packet.frame->enabledSignalPaths == 0x03);
  assert(richResult.packet.frame->bandwidth == alfa::RxBandwidth::mhz40);
  assert(richResult.packet.frame->guardInterval ==
         alfa::RxGuardInterval::ns400);
  assert(richResult.packet.frame->phyMode == alfa::RxPhyMode::ofdm);
  assert(richResult.packet.frame->encodedRate == 12);
  assert(richResult.packet.frame->rateVectorPresent);
  assert(!richResult.packet.frame->modulationCodingSchemePresent);
  assert(richResult.packet.frame->fcsError);
  assert(richResult.packet.frame->amsdu);
  assert(richResult.packet.frame->amsduPosition ==
         alfa::Mt7921RxAmsduPosition::first);
  assert(!richResult.packet.frame->ampdu);
  assert(richResult.packet.frame->ldpc);
  assert(richResult.packet.frame->stbc);
  assert(richResult.packet.frame->beamformed);

  std::array<std::byte, 26> diagnosticBytes{};
  diagnosticBytes[0] = std::byte{0x08};
  diagnosticBytes[1] = std::byte{0x02};
  alfa::Mt7921RxFrameView diagnosticFrame{
      .bytes = diagnosticBytes,
      .signalPathDbm = {-60, -64, 0, 0},
      .timestampMicroseconds = 100,
      .sequenceNumber = 10,
      .bandwidth = alfa::RxBandwidth::mhz80,
      .phyMode = alfa::RxPhyMode::heSu,
      .spatialStreams = 2,
      .modulationCodingScheme = 7,
      .enabledSignalPaths = 0x03,
      .wirelessClientIndex = 1,
      .ampdu = true,
      .ampduStatusPresent = true,
      .rateVectorPresent = true,
      .modulationCodingSchemePresent = true,
  };
  alfa::Mt7921RxPhyDiagnosticsAccumulator diagnostics{1};
  diagnostics.observe(diagnosticFrame);
  diagnostics.observe(diagnosticFrame);
  diagnosticFrame.sequenceNumber = 11;
  diagnostics.observe(diagnosticFrame);
  diagnosticFrame.timestampMicroseconds = 200;
  diagnosticFrame.sequenceNumber = 12;
  diagnostics.observe(diagnosticFrame);
  auto diagnosticSnapshot = diagnostics.snapshot();
  assert(diagnosticSnapshot.targetDataFrames == 4);
  assert(diagnosticSnapshot.ampduFrames == 4);
  assert(diagnosticSnapshot.nonAmpduFrames == 0);
  assert(diagnosticSnapshot.ampduGroups == 1);
  assert(diagnosticSnapshot.ampduMpdus == 2);
  assert(diagnosticSnapshot.ampduDescriptorFrames == 3);
  assert(diagnosticSnapshot.maximumMpdusPerAmpdu == 2);
  assert(diagnosticSnapshot.ampduGroupCounts[1] == 1);
  assert(diagnosticSnapshot.currentAmpduDescriptorFrames == 1);
  assert(diagnosticSnapshot.currentAmpduMpdus == 1);
  assert(diagnosticSnapshot.phyModeCounts[4] == 4);
  assert(diagnosticSnapshot.bandwidthCounts[2] == 4);
  assert(diagnosticSnapshot.spatialStreamCounts[1] == 4);
  assert(diagnosticSnapshot.mcsCounts[7] == 4);
  assert(diagnosticSnapshot.signalPathSampleCounts[0] == 4);
  assert(diagnosticSnapshot.signalPathSampleCounts[1] == 4);
  assert(diagnosticSnapshot.signalPathDbmSums[0] == -240);
  assert(diagnosticSnapshot.signalPathDbmSums[1] == -256);
  assert(diagnosticSnapshot.signalPathMinimumDbm[0] == -60);
  assert(diagnosticSnapshot.signalPathMaximumDbm[1] == -64);
  assert(diagnosticSnapshot.lastSignalPathDbm[0] == -60);
  assert(diagnosticSnapshot.lastEnabledSignalPaths == 0x03);

  diagnosticFrame.ampdu = false;
  diagnosticFrame.sequenceNumber = 13;
  diagnostics.observe(diagnosticFrame);
  diagnosticSnapshot = diagnostics.snapshot();
  assert(diagnosticSnapshot.targetDataFrames == 5);
  assert(diagnosticSnapshot.nonAmpduFrames == 1);

  diagnosticBytes[0] = std::byte{0x88};
  diagnosticBytes[1] = std::byte{0x0a};
  diagnosticBytes[24] = std::byte{0x60};
  diagnosticFrame.ampdu = true;
  diagnosticFrame.timestampMicroseconds = 300;
  diagnosticFrame.sequenceNumber = 14;
  diagnostics.observe(diagnosticFrame);
  diagnosticSnapshot = diagnostics.snapshot();
  assert(diagnosticSnapshot.targetDataFrames == 6);
  assert(diagnosticSnapshot.targetDataRetryFrames == 1);
  assert(diagnosticSnapshot.targetAmpduRetryFrames == 1);
  assert(diagnosticSnapshot.qosAckPolicyCounts[3] == 1);

  diagnosticBytes[0] = std::byte{0x84};
  diagnosticBytes[1] = std::byte{0x08};
  diagnostics.observe(diagnosticFrame);
  diagnosticSnapshot = diagnostics.snapshot();
  assert(diagnosticSnapshot.targetDataFrames == 6);
  assert(diagnosticSnapshot.blockAckRequestFrames == 1);
  assert(diagnosticSnapshot.blockAckRequestRetryFrames == 1);

  diagnosticBytes[0] = std::byte{0x94};
  diagnosticBytes[1] = std::byte{0x00};
  diagnostics.observe(diagnosticFrame);
  diagnosticSnapshot = diagnostics.snapshot();
  assert(diagnosticSnapshot.blockAckFrames == 1);

  diagnosticFrame.fcsError = true;
  diagnosticFrame.bandwidth = alfa::RxBandwidth::mhz80;
  diagnosticFrame.modulationCodingScheme = 7;
  diagnostics.observe(diagnosticFrame);
  diagnosticSnapshot = diagnostics.snapshot();
  assert(diagnosticSnapshot.observedFrameDescriptors == 9);
  assert(diagnosticSnapshot.fcsErrorFrames == 1);
  assert(diagnosticSnapshot.fcsErrorRateVectorFrames == 1);
  assert(diagnosticSnapshot.peerFcsErrorFrames == 1);
  assert(diagnosticSnapshot.fcsErrorBandwidthCounts[2] == 1);
  assert(diagnosticSnapshot.fcsErrorMcsCounts[7] == 1);

  diagnostics.reset();
  diagnosticSnapshot = diagnostics.snapshot();
  assert(diagnosticSnapshot.targetDataFrames == 0);
  assert(diagnosticSnapshot.targetDataRetryFrames == 0);
  assert(diagnosticSnapshot.blockAckRequestFrames == 0);
  assert(diagnosticSnapshot.blockAckFrames == 0);
  assert(diagnosticSnapshot.observedFrameDescriptors == 0);
  assert(diagnosticSnapshot.fcsErrorFrames == 0);

  auto weakSignalFrame = richFrame;
  write32(weakSignalFrame, 28, 40U | (20U << 8U) | (218U << 16U));
  const auto weakSignalResult =
      alfa::Mt7921UsbRxParser::parseOne(weakSignalFrame, fallback);
  assert(weakSignalResult.packet.frame.has_value());
  assert(weakSignalResult.packet.frame->signalDbm == -90);
  assert(weakSignalResult.packet.frame->signalPathDbm[0] == -90);
  assert(weakSignalResult.packet.frame->signalPathDbm[1] == -100);
  assert(weakSignalResult.packet.frame->signalPathDbm[2] == 0);
  assert(weakSignalResult.packet.frame->enabledSignalPaths == 0x03);

  auto oddRcpiFrame = richFrame;
  write32(oddRcpiFrame, 28, 41U | (21U << 8U));
  const auto oddRcpiResult =
      alfa::Mt7921UsbRxParser::parseOne(oddRcpiFrame, fallback);
  assert(oddRcpiResult.packet.frame.has_value());
  assert(oddRcpiResult.packet.frame->signalPathDbm[0] == -90);
  assert(oddRcpiResult.packet.frame->signalPathDbm[1] == -100);

  const auto singlePathResult =
      alfa::Mt7921UsbRxParser::parseOne(weakSignalFrame, fallback, 0x01);
  assert(singlePathResult.packet.frame.has_value());
  assert(singlePathResult.packet.frame->signalDbm == -90);
  assert(singlePathResult.packet.frame->enabledSignalPaths == 0x01);

  auto decryptedFrame = packet(34, 2);
  write32(decryptedFrame, 4, 37U | (4U << 16U) | (2U << 21U));
  const auto decryptedResult =
      alfa::Mt7921UsbRxParser::parseOne(decryptedFrame, fallback);
  assert(decryptedResult.packet.frame.has_value());
  assert(decryptedResult.packet.frame->wirelessClientIndex == 37);
  assert(decryptedResult.packet.frame->cipherMode ==
         alfa::Mt7921UsbRxParser::kAesCcmpCipherMode);
  assert(decryptedResult.packet.frame->keyIndex == 2);
  assert(decryptedResult.packet.frame->hardwareDecrypted);
  assert(!decryptedResult.packet.frame->securityProcessed);

  write32(decryptedFrame, 4,
          37U | (4U << 16U) | (2U << 21U) | (1U << 23U) | (1U << 31U));
  const auto cipherMismatchResult =
      alfa::Mt7921UsbRxParser::parseOne(decryptedFrame, fallback);
  assert(cipherMismatchResult.packet.frame.has_value());
  assert(cipherMismatchResult.packet.frame->cipherError);
  assert(!cipherMismatchResult.packet.frame->hardwareDecrypted);

  auto packetNumberFrame = packet(50, 2);
  write32(packetNumberFrame, 4, (1U << 11U) | (4U << 16U));
  for (std::size_t index = 0; index < 6; ++index) {
    packetNumberFrame[24 + index] = static_cast<std::byte>(index + 1U);
  }
  const auto packetNumberResult =
      alfa::Mt7921UsbRxParser::parseOne(packetNumberFrame, fallback);
  assert(packetNumberResult.packet.frame.has_value());
  assert(packetNumberResult.packet.frame->packetNumber == 0x060504030201ULL);

  auto amsduErrorFrame = richFrame;
  write32(amsduErrorFrame, 8, (1U << 23U));
  assert(alfa::Mt7921UsbRxParser::parseOne(amsduErrorFrame, fallback)
             .disposition == alfa::Mt7921RxParseDisposition::malformed);

  auto maximumLengthErrorFrame = richFrame;
  write32(maximumLengthErrorFrame, 8, (1U << 24U));
  assert(alfa::Mt7921UsbRxParser::parseOne(maximumLengthErrorFrame, fallback)
             .disposition == alfa::Mt7921RxParseDisposition::malformed);

  auto invalidTranslatedFrame = richFrame;
  write32(invalidTranslatedFrame, 4, (1U << 23U) | (1U << 13U));
  write32(invalidTranslatedFrame, 8, (1U << 13U));
  assert(alfa::Mt7921UsbRxParser::parseOne(invalidTranslatedFrame, fallback)
             .disposition == alfa::Mt7921RxParseDisposition::malformed);

  auto sixGhz = packet(34, 2);
  write32(sixGhz, 12, 182U << 8U);
  const auto sixGhzResult = alfa::Mt7921UsbRxParser::parseOne(sixGhz, fallback);
  assert(sixGhzResult.packet.frame->channel.number == 5);
  assert(sixGhzResult.packet.frame->channel.band == alfa::RadioBand::band6GHz);

  auto translated = packet(34, 2);
  write32(translated, 8, 1U << 13U);
  const auto translatedResult =
      alfa::Mt7921UsbRxParser::parseOne(translated, fallback);
  assert(translatedResult.disposition ==
         alfa::Mt7921RxParseDisposition::complete);
  assert(translatedResult.packet.kind ==
         alfa::Mt7921RxPacketKind::translatedFrame);
  assert(!translatedResult.packet.frame.has_value());

  auto invalidGroups = packet(106, 2);
  write32(invalidGroups, 4, 1U << 15U);
  assert(
      alfa::Mt7921UsbRxParser::parseOne(invalidGroups, fallback).disposition ==
      alfa::Mt7921RxParseDisposition::malformed);

  auto txStatus = packet(40, 0);
  write32(txStatus, 8,
          (2U << 29U) | (4U << 26U) | (1U << 25U) | (2U << 23U) | (1U << 22U) |
              (2U << 16U) | 0x12U);
  write32(txStatus, 16, (513U << 16U) | 321U);
  write32(txStatus, 20, 9U << 24U);
  write32(txStatus, 24, 0x12345678U);
  write32(txStatus, 28, 3U << 23U);
  const auto txStatusResult =
      alfa::Mt7921UsbRxParser::parseOne(txStatus, fallback);
  assert(txStatusResult.disposition ==
         alfa::Mt7921RxParseDisposition::complete);
  assert(txStatusResult.packet.kind == alfa::Mt7921RxPacketKind::txStatus);
  assert(txStatusResult.packet.txStatus.has_value());
  assert(txStatusResult.packet.txStatus->packetIdentifier == 9);
  assert(txStatusResult.packet.txStatus->transmissionCount == 3);
  assert(txStatusResult.packet.txStatus->state == 2);
  assert(txStatusResult.packet.txStatus->queue == 4);
  assert(txStatusResult.packet.txStatus->wirelessClientIndex == 513);
  assert(txStatusResult.packet.txStatus->finalRate == 0x12);
  assert(txStatusResult.packet.txStatus->timestampMicroseconds == 0x12345678U);
  assert(txStatusResult.packet.txStatus->airtimeMicroseconds == 321);
  assert(txStatusResult.packet.txStatus->finalBandwidth == 2);
  assert(txStatusResult.packet.txStatus->finalGuardInterval == 0);
  assert(!txStatusResult.packet.txStatus->acknowledged);
  assert(txStatusResult.packet.txStatus->ampdu);
  assert(txStatusResult.packet.txStatus->blockAckError);

  auto acknowledged = packet(40, 0);
  const auto acknowledgedResult =
      alfa::Mt7921UsbRxParser::parseOne(acknowledged, fallback);
  assert(acknowledgedResult.packet.txStatus->acknowledged);
  assert(!acknowledgedResult.packet.txStatus->ampdu);
  assert(!acknowledgedResult.packet.txStatus->blockAckError);

  auto txDone = packet(124, 7);
  txDone[28] = std::byte{0x0f};
  write32(txDone, 64, (1U << 29U) | (3U << 26U) | 0x4bU);
  write32(txDone, 72, (31U << 16U) | 99U);
  write32(txDone, 76, 7U << 24U);
  write32(txDone, 80, 0x87654321U);
  write32(txDone, 84, 2U << 23U);
  txDone[41] = std::byte{2};
  const auto txDoneResult = alfa::Mt7921UsbRxParser::parseOne(txDone, fallback);
  assert(txDoneResult.disposition == alfa::Mt7921RxParseDisposition::complete);
  assert(txDoneResult.packet.kind == alfa::Mt7921RxPacketKind::txStatus);
  assert(txDoneResult.packet.hardwarePacketType == 7);
  assert(txDoneResult.packet.txStatus.has_value());
  assert(txDoneResult.packet.txStatus->packetIdentifier == 7);
  assert(txDoneResult.packet.txStatus->transmissionCount == 2);
  assert(txDoneResult.packet.txStatus->queue == 3);
  assert(txDoneResult.packet.txStatus->wirelessClientIndex == 31);
  assert(txDoneResult.packet.txStatus->finalRate == 0x4b);
  assert(txDoneResult.packet.txStatus->timestampMicroseconds == 0x87654321U);
  assert(txDoneResult.packet.txStatus->airtimeMicroseconds == 99);
  assert(txDoneResult.packet.txStatus->finalBandwidth == 1);
  assert(txDoneResult.packet.txStatus->acknowledged);

  return 0;
}
