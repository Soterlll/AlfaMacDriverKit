#pragma once

#include "../Driver/Include/Mt7921CaptureControl.hpp"
#include "../Driver/Include/Mt7921McuResponseWaiter.hpp"
#include "../Driver/Include/Mt7921MonitorPipeline.hpp"
#include "../Driver/Include/Mt7921RadioControl.hpp"
#include "../Driver/Include/Mt7921StationDataPath.hpp"
#include "../Driver/Include/Mt7921TxStatusSource.hpp"
#include "../Driver/Include/StationConnectionOrchestrator.hpp"
#include "../Driver/Include/StationManagementRuntime.hpp"
#include "DriverKitIoBuffer.hpp"

#include <DriverKit/IOService.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>
#include <vector>

class AlfaUsbDriver;
class IODispatchQueue;
class IOTimerDispatchSource;
class IOUSBHostInterface;
class IOUSBHostPipe;
class OSAction;

class DriverKitRxEngine final : public alfa::McuResponseSource,
                                public alfa::Mt7921MonitorSink,
                                public alfa::RadioChannelObserver,
                                public alfa::RadioModeObserver,
                                public alfa::Mt7921CaptureSource,
                                public alfa::Mt7921TxStatusSource,
                                public alfa::StationDeadlineScheduler,
                                public alfa::StationBssRlmDiagnosticsObserver {
public:
  static constexpr std::size_t kCommandResponseTransferSlotCount = 128;
  static constexpr std::size_t kPacketDataTransferSlotCount = 128;
  static constexpr std::size_t kTransferSlotCount =
      kCommandResponseTransferSlotCount + kPacketDataTransferSlotCount;
  static constexpr std::size_t kTransferSize = 64 * 1024;
  static constexpr std::size_t kMcuQueueCapacity = 32;
  static constexpr std::size_t kCaptureQueueCapacity = 128;
  static constexpr std::size_t kStationFrameQueueCapacity = 32;

  DriverKitRxEngine(AlfaUsbDriver &owner,
                    IOUSBHostInterface &usbInterface) noexcept;
  ~DriverKitRxEngine() override;

  std::error_code initialize();
  std::error_code start();
  void complete(OSAction *action, IOReturn status,
                std::uint32_t actualByteCount,
                std::uint64_t completionTimestamp) noexcept;

  std::error_code read(std::span<std::byte> destination,
                       std::size_t &transferred,
                       std::uint32_t timeoutMilliseconds) override;
  void cancel() noexcept override;

  bool copyNextCapture(alfa::CapturedRadiotapPacket &packet) noexcept override;
  void copyScanSnapshot(
      std::array<alfa::PassiveScanRecord, alfa::PassiveScanDatabase::kCapacity>
          &records,
      std::size_t &count) noexcept override;
  alfa::Mt7921CaptureStatistics captureStatistics() noexcept override;
  alfa::Mt7921RxPhyDiagnosticsSnapshot rxPhyDiagnostics() noexcept override;
  alfa::StationBssRlmDiagnosticsSnapshot
  stationBssRlmDiagnostics() noexcept override;
  void observedStationBssRlm(
      const alfa::StationBssRlmDiagnosticsSnapshot &snapshot) noexcept override;
  alfa::RadioChannelCommandDiagnosticsSnapshot
  radioChannelCommandDiagnostics() noexcept override;
  alfa::Mt7921BlockAckDiagnosticsSnapshot
  blockAckDiagnostics() noexcept override;
  bool copyTxStatus(std::uint8_t packetIdentifier,
                    alfa::Mt7921TxStatusSnapshot &snapshot) noexcept override;
  void observedBlockAckActionTransmission(
      const alfa::Mt7921BlockAckActionTransmission &transmission) noexcept
      override;
  void setChannel(alfa::Channel channel) noexcept;
  void radioChannelChanged(alfa::Channel channel) noexcept override;
  void radioStationModeChanged(bool enabled) noexcept override;
  void
  radioChannelCommandObserved(const alfa::RadioChannelCommandDiagnosticsSnapshot
                                  &snapshot) noexcept override;
  bool setStationManagementReceiver(
      alfa::StationManagementFrameReceiver *receiver) noexcept;
  std::uint64_t nowMilliseconds() const noexcept override;
  std::error_code schedule(std::uint64_t deadlineMilliseconds,
                           std::uint64_t generation) override;
  void cancelScheduledDeadline() noexcept override;
  void stationTimerOccurred(std::uint64_t time) noexcept;
  void stationReorderTimerOccurred(std::uint64_t time) noexcept;
  void detachStationManagementReceiver(
      alfa::StationManagementFrameReceiver *receiver) noexcept;
  bool setStationDataPath(alfa::Mt7921StationDataPath *dataPath) noexcept;
  void detachStationDataPath(alfa::Mt7921StationDataPath *dataPath) noexcept;

private:
  struct TransferSlot {
    IOUSBHostPipe *pipe{nullptr};
    DriverKitIoBuffer buffer;
    OSAction *action{nullptr};
    std::atomic<bool> pending{false};
  };

  struct ActionReference {
    std::uint32_t slot{0};
  };

  struct CapturedPacket {
    std::vector<std::byte> bytes;
    std::uint64_t completionTimestamp{0};
  };

  struct TxStatusRecord {
    alfa::Mt7921TxStatusSnapshot snapshot;
    bool valid{false};
  };

  struct StationFrame {
    std::vector<std::byte> bytes;
    alfa::Channel channel{1, alfa::RadioBand::band2GHz};
  };

  std::error_code submit(std::size_t slot) noexcept;
  void recoverSlot(std::size_t slot) noexcept;
  void enqueueStationFrame(const alfa::Mt7921RxFrameView &frame) noexcept;
  void scheduleStationDrainLocked() noexcept;
  void drainStationFrames() noexcept;
  std::error_code initializeStationTimer() noexcept;
  std::error_code initializeStationReorderTimer() noexcept;
  void cancelStationTimer() noexcept;
  void cancelStationReorderTimer() noexcept;
  void cancelStationReorderDeadline() noexcept;
  void
  refreshStationReorderTimer(alfa::Mt7921StationDataPath *dataPath) noexcept;
  std::uint64_t nowMicroseconds() const noexcept;
  void cancelStationQueue() noexcept;
  void releaseResources() noexcept;
  bool popMcuPacket(std::vector<std::byte> &packet) noexcept;
  void refreshPipelineSnapshot(bool refreshScanRecords) noexcept;

  void receivedFrame(const alfa::Mt7921RxFrameView &metadata) override;
  bool wantsRadiotapPacket() const noexcept override;
  void receivedRadiotapPacket(std::span<const std::byte> packet,
                              const alfa::Mt7921RxFrameView &metadata) override;
  void receivedTxStatus(const alfa::Mt7921TxStatus &status) override;
  void receivedMcuEvent(std::span<const std::byte> packet) override;
  void receivedAuxiliaryPacket(alfa::Mt7921RxPacketKind kind,
                               std::span<const std::byte> packet) override;

  static std::error_code translateError(kern_return_t result) noexcept;

  AlfaUsbDriver &owner_;
  IOUSBHostInterface &usbInterface_;
  IOUSBHostPipe *commandResponseInPipe_{nullptr};
  IOUSBHostPipe *packetDataInPipe_{nullptr};
  IODispatchQueue *stationQueue_{nullptr};
  IOTimerDispatchSource *stationTimer_{nullptr};
  OSAction *stationTimerAction_{nullptr};
  IOTimerDispatchSource *stationReorderTimer_{nullptr};
  OSAction *stationReorderTimerAction_{nullptr};
  std::array<TransferSlot, kTransferSlotCount> slots_{};
  alfa::Mt7921MonitorPipeline pipeline_;
  std::atomic<bool> running_{false};
  std::atomic<bool> canceled_{false};
  std::atomic<std::uint32_t> encodedChannel_{1};
  std::atomic<std::uint64_t> activeCompletionTimestamp_{0};
  std::atomic<bool> stationModeActive_{false};
  std::atomic<std::uint64_t> stationPacketCompletions_{0};
  std::atomic<std::uint64_t> stationPacketBytes_{0};
  std::atomic<std::uint64_t> stationPacketFailures_{0};
  std::atomic<std::uint64_t> stationParsedFrames_{0};
  std::atomic<std::uint64_t> stationParseErrors_{0};
  std::atomic_flag mcuQueueLock_ = ATOMIC_FLAG_INIT;
  std::array<std::vector<std::byte>, kMcuQueueCapacity> mcuQueue_{};
  std::size_t mcuQueueHead_{0};
  std::size_t mcuQueueSize_{0};

  std::atomic_flag captureQueueLock_ = ATOMIC_FLAG_INIT;
  std::array<CapturedPacket, kCaptureQueueCapacity> captureQueue_{};
  std::size_t captureQueueHead_{0};
  std::size_t captureQueueSize_{0};
  std::atomic<bool> captureRequested_{false};

  std::atomic_flag stationFrameQueueLock_ = ATOMIC_FLAG_INIT;
  std::array<StationFrame, kStationFrameQueueCapacity> stationFrameQueue_{};
  std::size_t stationFrameQueueHead_{0};
  std::size_t stationFrameQueueSize_{0};
  std::atomic<bool> stationDrainScheduled_{false};
  std::atomic<bool> stationTxStatusPending_{false};
  std::atomic<std::uint64_t> stationTimerGeneration_{0};
  std::atomic<std::uint64_t> stationTimerDeadlineMilliseconds_{0};
  std::atomic<std::uint64_t> stationReorderTimerSequence_{0};
  std::atomic<std::uint64_t> stationReorderTimerGeneration_{0};
  std::atomic<std::uint64_t> stationReorderDeadlineMicroseconds_{0};
  std::atomic<alfa::StationManagementFrameReceiver *> stationReceiver_{nullptr};
  std::atomic<alfa::Mt7921StationDataPath *> stationDataPath_{nullptr};
  std::atomic<std::uint32_t> stationDataPathCalls_{0};
  std::atomic<std::uint32_t> stationDataPathLoggedFailures_{0};

  std::atomic_flag pipelineLock_ = ATOMIC_FLAG_INIT;
  std::atomic_flag rxPhyDiagnosticsLock_ = ATOMIC_FLAG_INIT;
  std::atomic_flag stationBssRlmDiagnosticsLock_ = ATOMIC_FLAG_INIT;
  std::atomic_flag radioChannelCommandDiagnosticsLock_ = ATOMIC_FLAG_INIT;
  std::atomic_flag blockAckDiagnosticsLock_ = ATOMIC_FLAG_INIT;
  std::atomic_flag snapshotLock_ = ATOMIC_FLAG_INIT;
  std::atomic_flag txStatusLock_ = ATOMIC_FLAG_INIT;
  std::array<TxStatusRecord, 128> txStatusRecords_{};
  std::array<alfa::PassiveScanRecord, alfa::PassiveScanDatabase::kCapacity>
      scanSnapshot_{};
  std::size_t scanSnapshotSize_{0};
  alfa::Mt7921MonitorPipelineStatistics statisticsSnapshot_{};
  alfa::Mt7921RxPhyDiagnosticsAccumulator rxPhyDiagnostics_{1};
  alfa::StationBssRlmDiagnosticsSnapshot stationBssRlmDiagnostics_{};
  alfa::RadioChannelCommandDiagnosticsSnapshot
      radioChannelCommandDiagnostics_{};
  alfa::Mt7921BlockAckDiagnosticsSnapshot blockAckDiagnostics_{};

  std::atomic<std::uint64_t> droppedMcuPackets_{0};
  std::atomic<std::uint64_t> droppedCapturePackets_{0};
  std::atomic<std::uint64_t> droppedStationFrames_{0};
  std::atomic<std::uint64_t> receivedTxStatuses_{0};
  std::atomic<std::uint64_t> lastTxStatusWord_{0};
  std::atomic<std::uint64_t> auxiliaryPackets_{0};
  std::atomic<kern_return_t> lastIoError_{kIOReturnSuccess};
};
