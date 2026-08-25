#pragma once

#include "Mt7921DataPacketSink.hpp"
#include "Mt7921TxwiEncoder.hpp"
#include "Mt7921UsbRxParser.hpp"
#include "StationDataPlane.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <span>
#include <system_error>
#include <vector>

namespace alfa {

class StationEthernetFrameSink {
public:
  virtual ~StationEthernetFrameSink() = default;
  virtual std::error_code
  receiveStationEthernetFrame(std::span<const std::byte> frame) = 0;
};

struct Mt7921StationDataPathConfiguration {
  StationDataPlaneTarget target;
  Channel channel;
  std::uint16_t peerWcid{};
  bool qosEnabled{};
};

enum class Mt7921StationReceiveFailure : std::uint8_t {
  none,
  shuttingDown,
  notConfigured,
  fcsError,
  integrityError,
  frameTooShort,
  frameTooLarge,
  invalidEtherType,
  invalidSource,
  invalidDestination,
  unsupportedFrame,
  wrongDistributionDirection,
  wrongBssid,
  protectedFrameNotDecrypted,
  fragmentedFrame,
  aggregatedFrame,
  invalidLlcSnap,
  portNotSecured,
  unexpectedCipher,
  missingPacketNumber,
  wrongKeyIndex,
  replayedFrame,
  sinkRejected,
};

struct Mt7921StationDataPathStatistics {
  std::uint64_t transmittedEthernetFrames{};
  std::uint64_t receivedWirelessFrames{};
  std::uint64_t deliveredEthernetFrames{};
  std::uint64_t rejectedTransmitFrames{};
  std::uint64_t rejectedReceiveFrames{};
  Mt7921StationReceiveFailure lastReceiveFailure{};
  bool lastReceiveWasCandidate{};
};

class Mt7921StationDataPath final {
public:
  Mt7921StationDataPath(Mt7921DataPacketSink &wirelessSink,
                        StationEthernetFrameSink &ethernetSink) noexcept;

  std::error_code configure(Mt7921StationDataPathConfiguration configuration);
  void attachEapolSink(StationEthernetFrameSink *sink) noexcept;
  std::error_code configureReplayProtection(
      std::uint8_t groupKeyIndex,
      std::span<const std::byte> groupReceiveSequenceCounter);
  std::error_code replaceGroupReplayCounter(
      std::uint8_t groupKeyIndex,
      std::span<const std::byte> groupReceiveSequenceCounter);
  std::error_code setEncryptionEnabled(bool enabled);
  std::error_code setPortSecured(bool secured);
  std::error_code setTransmitBlockAckEnabled(bool enabled, bool amsdu);
  std::error_code configureReceiveBlockAck(std::uint8_t trafficIdentifier,
                                           std::uint16_t startingSequenceNumber,
                                           std::uint16_t windowSize,
                                           bool enabled);
  std::error_code
  transmitEthernetFrame(std::span<const std::byte> ethernetFrame);
  std::error_code receiveWirelessFrame(const Mt7921RxFrameView &frame);
  std::error_code receiveReorderTimeout(std::uint64_t nowMicroseconds);
  std::optional<std::uint64_t>
  nextReceiveReorderDeadlineMicroseconds() const noexcept;
  void cancel() noexcept;
  void beginShutdown() noexcept;

  Mt7921StationDataPathStatistics statistics() const noexcept;

private:
  static constexpr std::uint16_t kTxStatusRequestIntervalFrames = 64;
  static constexpr std::size_t kReceiveQueueCount = 16;
  static constexpr std::size_t kReceiveBlockAckQueueCount = 8;
  static constexpr std::size_t kMaximumReceiveBlockAckWindowSize = 256;
  static constexpr std::size_t kMaximumAmsduSubframeCount = 64;
  static constexpr std::uint16_t kSequenceNumberMask = 0x0fff;
  static constexpr std::uint32_t kReceiveReorderTimeoutMicroseconds = 100'000;

  struct OwnedReceiveFrame {
    std::vector<std::byte> bytes;
    Mt7921RxFrameView metadata;

    explicit OwnedReceiveFrame(const Mt7921RxFrameView &frame);
    OwnedReceiveFrame(OwnedReceiveFrame &&) noexcept = default;
    OwnedReceiveFrame &operator=(OwnedReceiveFrame &&) noexcept = default;
    OwnedReceiveFrame(const OwnedReceiveFrame &) = delete;
    OwnedReceiveFrame &operator=(const OwnedReceiveFrame &) = delete;

    Mt7921RxFrameView view() const noexcept;
  };

  struct ReceiveReorderEntry {
    std::vector<OwnedReceiveFrame> frames;
    std::uint64_t firstTimestampMicroseconds{};
    std::uint16_t sequenceNumber{};
    bool occupied{};
    bool complete{};
  };

  struct ReceiveReorderSession {
    std::array<ReceiveReorderEntry, kMaximumReceiveBlockAckWindowSize> entries;
    std::uint16_t headSequenceNumber{};
    std::uint16_t windowSize{};
    bool enabled{};
  };

  static bool isEapol(std::span<const std::byte> ethernetFrame) noexcept;
  static void increment(std::atomic<std::uint64_t> &value) noexcept;
  static std::uint16_t sequenceDistance(std::uint16_t from,
                                        std::uint16_t to) noexcept;
  static bool reorderTimedOut(std::uint64_t now, std::uint64_t then) noexcept;
  std::error_code
  receiveWirelessFrameSerialized(const Mt7921RxFrameView &frame);
  std::error_code processOrderedWirelessFrame(const Mt7921RxFrameView &frame);
  std::error_code
  reorderWirelessFrame(const Mt7921RxFrameView &frame,
                       std::vector<OwnedReceiveFrame> &readyFrames,
                       bool &handled);
  std::error_code
  handleReceiveBlockAckRequest(const Mt7921RxFrameView &frame,
                               std::vector<OwnedReceiveFrame> &readyFrames,
                               bool &handled);
  static void clearReorderEntry(ReceiveReorderEntry &entry) noexcept;
  static void clearReorderSession(ReceiveReorderSession &session) noexcept;
  static void appendReadyEntry(ReceiveReorderEntry &entry,
                               std::vector<OwnedReceiveFrame> &readyFrames);
  static void advanceReorderHead(ReceiveReorderSession &session,
                                 std::uint16_t newHead,
                                 std::vector<OwnedReceiveFrame> &readyFrames);
  static void drainReorderHead(ReceiveReorderSession &session,
                               std::vector<OwnedReceiveFrame> &readyFrames);
  static void
  releaseTimedOutReorderFrames(ReceiveReorderSession &session,
                               std::uint64_t now,
                               std::vector<OwnedReceiveFrame> &readyFrames);
  void clearReceiveReorder() noexcept;
  void resetReceiveAmsdu() noexcept;
  void lockReceive() const noexcept;
  void unlockReceive() const noexcept;
  void lock() const noexcept;
  void unlock() const noexcept;

  Mt7921DataPacketSink &wirelessSink_;
  StationEthernetFrameSink &ethernetSink_;
  StationEthernetFrameSink *eapolSink_{nullptr};
  Mt7921StationDataPathConfiguration configuration_{};
  StationSequenceCounter sequenceCounter_;
  mutable std::atomic_flag operationInProgress_ = ATOMIC_FLAG_INIT;
  mutable std::atomic_flag receiveInProgress_ = ATOMIC_FLAG_INIT;
  std::atomic<std::uint64_t> transmittedEthernetFrames_{0};
  std::atomic<std::uint64_t> receivedWirelessFrames_{0};
  std::atomic<std::uint64_t> deliveredEthernetFrames_{0};
  std::atomic<std::uint64_t> rejectedTransmitFrames_{0};
  std::atomic<std::uint64_t> rejectedReceiveFrames_{0};
  std::atomic<Mt7921StationReceiveFailure> lastReceiveFailure_{
      Mt7921StationReceiveFailure::none};
  std::atomic<bool> lastReceiveWasCandidate_{false};
  std::uint8_t packetIdentifier_{3};
  std::uint16_t dataFramesSinceTxStatus_{};
  std::array<std::uint64_t, kReceiveQueueCount> pairwisePacketNumbers_{};
  std::array<std::array<std::uint64_t, kReceiveQueueCount>, 4>
      groupPacketNumbers_{};
  std::array<ReceiveReorderSession, kReceiveBlockAckQueueCount>
      receiveReorderSessions_{};
  std::uint64_t receiveAmsduPacketNumber_{};
  std::uint16_t receiveAmsduSequenceNumber_{};
  std::uint8_t receiveAmsduKeyIndex_{};
  std::uint8_t receiveAmsduQueue_{};
  std::uint8_t groupKeyIndex_{};
  bool receiveAmsduActive_{};
  bool receiveAmsduGroup_{};
  bool configured_{};
  bool replayProtectionConfigured_{};
  bool encryptionEnabled_{};
  bool portSecured_{};
  bool transmitBlockAckEnabled_{};
  bool transmitAmsduEnabled_{};
  bool shuttingDown_{};
};

} // namespace alfa
