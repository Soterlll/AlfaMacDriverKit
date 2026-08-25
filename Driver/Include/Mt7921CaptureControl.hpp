#pragma once

#include "Mt7921MonitorPipeline.hpp"
#include "Mt7921RadioController.hpp"
#include "Mt7921TxStatusSource.hpp"
#include "StationFirmwareCoordinator.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>
#include <vector>

namespace alfa {

inline constexpr std::uint64_t kCaptureNextSelector = 21;
inline constexpr std::uint64_t kScanSnapshotSelector = 22;
inline constexpr std::uint64_t kCaptureStatisticsSelector = 23;
inline constexpr std::uint64_t kRxPhyDiagnosticsSelector = 39;
inline constexpr std::uint64_t kStationBssRlmDiagnosticsSelector = 40;
inline constexpr std::uint64_t kRadioChannelCommandDiagnosticsSelector = 41;
inline constexpr std::uint64_t kBlockAckDiagnosticsSelector = 42;
inline constexpr std::uint32_t kCaptureControlVersion = 1;
inline constexpr std::uint32_t kRxPhyDiagnosticsWireVersion = 4;
inline constexpr std::uint32_t kStationBssRlmDiagnosticsWireVersion = 1;
inline constexpr std::uint32_t kRadioChannelCommandDiagnosticsWireVersion = 1;
inline constexpr std::uint32_t kBlockAckDiagnosticsWireVersion = 1;
inline constexpr std::uint32_t kCapturePacketWireVersion = 2;
inline constexpr std::uint32_t kScanSnapshotWireVersion = 2;
inline constexpr std::size_t kMaximumRadiotapPacketSize = 64 * 1024;
inline constexpr std::size_t kCapturePacketHeaderWireSize = 16;
inline constexpr std::size_t kMaximumCapturePacketWireSize =
    kCapturePacketHeaderWireSize + kMaximumRadiotapPacketSize;
inline constexpr std::size_t kScanSnapshotHeaderWireSize = 16;
inline constexpr std::size_t kScanRecordWireSize = 96;
inline constexpr std::size_t kMaximumScanSnapshotWireSize =
    kScanSnapshotHeaderWireSize +
    PassiveScanDatabase::kCapacity * kScanRecordWireSize;
inline constexpr std::size_t kCaptureStatisticsWireSize = 128;
inline constexpr std::size_t kRxPhyDiagnosticsWireSize = 1112;
inline constexpr std::size_t kStationBssRlmDiagnosticsWireSize = 48;
inline constexpr std::size_t kRadioChannelCommandDiagnosticsWireSize = 48;
inline constexpr std::size_t kBlockAckDiagnosticsWireSize = 112;

struct CapturedRadiotapPacket {
  std::vector<std::byte> bytes;
  std::uint64_t completionTimestamp{0};
};

struct Mt7921CaptureStatistics {
  Mt7921MonitorPipelineStatistics pipeline;
  std::uint64_t droppedMcuPackets{0};
  std::uint64_t droppedCapturePackets{0};
  std::uint64_t receivedTxStatuses{0};
  std::uint64_t auxiliaryPackets{0};
  std::uint64_t lastTxStatusWord{0};
  std::int32_t lastIoError{0};
};

class Mt7921CaptureSource {
public:
  virtual ~Mt7921CaptureSource() = default;

  virtual bool copyNextCapture(CapturedRadiotapPacket &packet) noexcept = 0;
  virtual void copyScanSnapshot(
      std::array<PassiveScanRecord, PassiveScanDatabase::kCapacity> &records,
      std::size_t &count) noexcept = 0;
  virtual Mt7921CaptureStatistics captureStatistics() noexcept = 0;
  virtual Mt7921RxPhyDiagnosticsSnapshot rxPhyDiagnostics() noexcept = 0;
  virtual StationBssRlmDiagnosticsSnapshot
  stationBssRlmDiagnostics() noexcept = 0;
  virtual RadioChannelCommandDiagnosticsSnapshot
  radioChannelCommandDiagnostics() noexcept = 0;
  virtual Mt7921BlockAckDiagnosticsSnapshot blockAckDiagnostics() noexcept {
    return {};
  }
};

class Mt7921CaptureControlWire {
public:
  static std::vector<std::byte> encodePacket(std::span<const std::byte> packet,
                                             std::uint64_t completionTimestamp);
  static std::vector<std::byte>
  encodeScanSnapshot(std::span<const PassiveScanRecord> records);
  static std::array<std::byte, kCaptureStatisticsWireSize>
  encodeStatistics(const Mt7921CaptureStatistics &statistics) noexcept;
  static std::array<std::byte, kRxPhyDiagnosticsWireSize>
  encodeRxPhyDiagnostics(
      const Mt7921RxPhyDiagnosticsSnapshot &diagnostics) noexcept;
  static std::array<std::byte, kStationBssRlmDiagnosticsWireSize>
  encodeStationBssRlmDiagnostics(
      const StationBssRlmDiagnosticsSnapshot &diagnostics) noexcept;
  static std::array<std::byte, kRadioChannelCommandDiagnosticsWireSize>
  encodeRadioChannelCommandDiagnostics(
      const RadioChannelCommandDiagnosticsSnapshot &diagnostics) noexcept;
  static std::array<std::byte, kBlockAckDiagnosticsWireSize>
  encodeBlockAckDiagnostics(
      const Mt7921BlockAckDiagnosticsSnapshot &diagnostics) noexcept;
};

class Mt7921CaptureControl final {
public:
  explicit Mt7921CaptureControl(Mt7921CaptureSource &source) noexcept;

  std::error_code handle(std::uint64_t selector,
                         std::span<const std::byte> input,
                         std::vector<std::byte> &output);

private:
  Mt7921CaptureSource &source_;
};

} // namespace alfa
