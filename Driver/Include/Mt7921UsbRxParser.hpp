#pragma once

#include "RadioTypes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace alfa {

enum class Mt7921RxParseDisposition : std::uint8_t {
  complete,
  needMoreData,
  malformed,
};

enum class Mt7921RxPacketKind : std::uint8_t {
  txStatus,
  txRxVector,
  frame,
  translatedFrame,
  timingMeasurement,
  bufferRelease,
  txFree,
  mcuEvent,
  firmwareMonitor,
  unknown,
};

enum class RxBandwidth : std::uint8_t {
  mhz20,
  mhz40,
  mhz80,
  mhz160,
};

enum class RxGuardInterval : std::uint8_t {
  ns400,
  ns800,
  ns1600,
  ns3200,
};

enum class RxPhyMode : std::uint8_t {
  cck,
  ofdm,
  ht,
  vht,
  heSu,
  heMu,
  heTriggerBased,
  unknown,
};

enum class Mt7921RxAmsduPosition : std::uint8_t {
  none = 0,
  last = 1,
  middle = 2,
  first = 3,
};

struct Mt7921RxFrameView {
  std::span<const std::byte> bytes;
  Channel channel;
  std::array<std::int8_t, 4> signalPathDbm{};
  std::int8_t signalDbm{std::numeric_limits<std::int8_t>::min()};
  std::uint16_t encodedRate{0};
  std::uint32_t timestampMicroseconds{0};
  std::uint64_t arrivalTimestampMicroseconds{0};
  std::optional<std::uint16_t> sequenceNumber;
  RxBandwidth bandwidth{RxBandwidth::mhz20};
  RxGuardInterval guardInterval{RxGuardInterval::ns800};
  RxPhyMode phyMode{RxPhyMode::unknown};
  std::uint8_t spatialStreams{1};
  std::uint8_t modulationCodingScheme{0};
  std::uint8_t enabledSignalPaths{0};
  std::uint16_t wirelessClientIndex{0};
  std::uint8_t cipherMode{0};
  std::uint8_t keyIndex{0};
  std::optional<std::uint64_t> packetNumber;
  Mt7921RxAmsduPosition amsduPosition{Mt7921RxAmsduPosition::none};
  bool fcsError{false};
  bool ampdu{false};
  bool ampduStatusPresent{false};
  bool amsdu{false};
  bool rateVectorPresent{false};
  bool modulationCodingSchemePresent{false};
  bool ldpc{false};
  bool stbc{false};
  bool beamformed{false};
  bool dcm{false};
  bool securityProcessed{false};
  bool hardwareDecrypted{false};
  bool cipherError{false};
  bool integrityError{false};
};

enum class Mt7921RxAmpduStatus : std::uint8_t {
  unavailable,
  nonAmpdu,
  ampdu,
};

struct Mt7921RxPhyDiagnosticsSnapshot {
  static constexpr std::size_t kPhyModeCount = 8;
  static constexpr std::size_t kBandwidthCount = 4;
  static constexpr std::size_t kSpatialStreamCount = 8;
  static constexpr std::size_t kMcsCount = 32;
  static constexpr std::size_t kAmpduGroupBucketCount = 8;
  static constexpr std::size_t kSignalPathCount = 4;

  std::uint64_t snapshotSequence{0};
  std::uint64_t targetDataFrames{0};
  std::uint64_t ampduFrames{0};
  std::uint64_t nonAmpduFrames{0};
  std::uint64_t missingAmpduStatusFrames{0};
  std::uint64_t rateVectorFrames{0};
  std::uint64_t missingRateVectorFrames{0};
  std::uint64_t missingSequenceFrames{0};
  std::uint64_t ampduGroups{0};
  std::uint64_t ampduMpdus{0};
  std::uint64_t ampduDescriptorFrames{0};
  std::uint64_t maximumMpdusPerAmpdu{0};
  std::uint64_t ampduFramesMissingTimestamp{0};
  std::uint64_t uncountedMcsFrames{0};
  std::uint64_t targetDataRetryFrames{0};
  std::uint64_t targetAmpduRetryFrames{0};
  std::uint64_t blockAckRequestFrames{0};
  std::uint64_t blockAckRequestRetryFrames{0};
  std::uint64_t blockAckFrames{0};
  std::uint64_t observedFrameDescriptors{0};
  std::uint64_t fcsErrorFrames{0};
  std::uint64_t fcsErrorRateVectorFrames{0};
  std::uint64_t peerFcsErrorFrames{0};
  std::array<std::uint64_t, 4> qosAckPolicyCounts{};
  std::array<std::uint64_t, kBandwidthCount> fcsErrorBandwidthCounts{};
  std::array<std::uint64_t, kMcsCount> fcsErrorMcsCounts{};
  std::array<std::uint64_t, kAmpduGroupBucketCount> ampduGroupCounts{};
  std::array<std::uint64_t, kPhyModeCount> phyModeCounts{};
  std::array<std::uint64_t, kBandwidthCount> bandwidthCounts{};
  std::array<std::uint64_t, kSpatialStreamCount> spatialStreamCounts{};
  std::array<std::uint64_t, kMcsCount> mcsCounts{};
  std::array<std::uint64_t, kSignalPathCount> signalPathSampleCounts{};
  std::array<std::int64_t, kSignalPathCount> signalPathDbmSums{};
  std::array<std::int8_t, kSignalPathCount> signalPathMinimumDbm{};
  std::array<std::int8_t, kSignalPathCount> signalPathMaximumDbm{};
  std::array<std::int8_t, kSignalPathCount> lastSignalPathDbm{};
  std::uint32_t lastHardwareTimestamp{0};
  std::uint16_t lastSequenceNumber{0};
  Mt7921RxAmpduStatus lastAmpduStatus{Mt7921RxAmpduStatus::unavailable};
  std::uint8_t lastSpatialStreams{0};
  std::uint8_t lastMcs{0};
  RxBandwidth lastBandwidth{RxBandwidth::mhz20};
  RxPhyMode lastPhyMode{RxPhyMode::unknown};
  std::uint8_t lastEnabledSignalPaths{0};
  bool lastSequenceNumberPresent{false};
  bool lastRateVectorPresent{false};
  std::uint32_t currentAmpduTimestamp{0};
  std::uint64_t currentAmpduDescriptorFrames{0};
  std::uint64_t currentAmpduMpdus{0};
};

class Mt7921RxPhyDiagnosticsAccumulator {
public:
  explicit Mt7921RxPhyDiagnosticsAccumulator(std::uint16_t peerWcid) noexcept;

  void reset() noexcept;
  void observe(const Mt7921RxFrameView &frame) noexcept;
  Mt7921RxPhyDiagnosticsSnapshot snapshot() const noexcept;

private:
  void beginAmpdu(std::uint32_t timestamp) noexcept;
  void finalizeAmpdu() noexcept;
  void observeAmpduSequence(std::uint16_t sequenceNumber) noexcept;

  std::uint16_t peerWcid_{0};
  Mt7921RxPhyDiagnosticsSnapshot statistics_;
  std::array<std::uint64_t, 64> currentAmpduSequences_{};
  bool currentAmpduActive_{false};
};

struct Mt7921TxStatus {
  std::uint16_t packetIdentifier{0};
  std::uint16_t finalRate{0};
  std::uint32_t timestampMicroseconds{0};
  std::uint16_t airtimeMicroseconds{0};
  std::uint8_t queue{0};
  std::uint8_t state{0};
  std::uint8_t transmissionCount{0};
  std::uint8_t finalBandwidth{0};
  std::uint8_t finalGuardInterval{0};
  std::uint16_t wirelessClientIndex{0};
  bool acknowledged{false};
  bool ampdu{false};
  bool blockAckError{false};
};

struct Mt7921RxPacketView {
  Mt7921RxPacketKind kind{Mt7921RxPacketKind::unknown};
  std::uint8_t hardwarePacketType{0};
  std::size_t consumedBytes{0};
  std::span<const std::byte> rawPacket;
  std::span<const std::byte> payload;
  std::optional<Mt7921RxFrameView> frame;
  std::optional<Mt7921TxStatus> txStatus;
};

struct Mt7921RxParseResult {
  Mt7921RxParseDisposition disposition{Mt7921RxParseDisposition::needMoreData};
  Mt7921RxPacketView packet;
};

class Mt7921UsbRxParser {
public:
  static constexpr std::size_t kBaseDescriptorSize = 24;
  static constexpr std::size_t kMaximumTransferSize = 64 * 1024;
  static constexpr std::uint8_t kDefaultSignalPathMask = 0x03;
  static constexpr std::uint8_t kAesCcmpCipherMode = 4;

  static Mt7921RxParseResult
  parseOne(std::span<const std::byte> transfer, Channel fallbackChannel,
           std::uint8_t activeSignalPathMask = kDefaultSignalPathMask) noexcept;
};

} // namespace alfa
