#pragma once

#include "Mt7921CaptureControl.hpp"
#include "Mt7921RadioController.hpp"
#include "Mt7921StationControl.hpp"
#include "Mt7921StationDataPath.hpp"
#include "StationConnectionOrchestrator.hpp"
#include "StationOperationWire.hpp"
#include "StationSecurityCoordinator.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>
#include <vector>

namespace alfa {

inline constexpr std::uint64_t kStationConnectSelector = 29;
inline constexpr std::uint64_t kStationStatusSelector = 30;
inline constexpr std::uint64_t kStationDisconnectSelector = 31;
inline constexpr std::uint64_t kStationNextEapolSelector = 32;
inline constexpr std::uint64_t kStationTransmitEapolSelector = 33;
inline constexpr std::uint64_t kStationInstallKeysSelector = 34;
inline constexpr std::uint64_t kStationSecurePortSelector = 35;
inline constexpr std::uint64_t kStationSecurityProfileSelector = 36;
inline constexpr std::uint64_t kStationReplaceGroupKeySelector = 37;

inline constexpr std::uint32_t kStationConnectionControlVersion = 1;
inline constexpr std::size_t kStationConnectRequestHeaderWireSize = 24;
inline constexpr std::size_t kMaximumStationConnectRequestWireSize =
    kStationConnectRequestHeaderWireSize + 32;
inline constexpr std::size_t kStationEapolHeaderWireSize = 16;
inline constexpr std::size_t kMaximumStationEapolFrameSize = 1518;
inline constexpr std::size_t kMaximumStationEapolWireSize =
    kStationEapolHeaderWireSize + kMaximumStationEapolFrameSize;
inline constexpr std::size_t kLegacyStationKeyRequestWireSize = 48;
inline constexpr std::size_t kStationKeyRequestWireSize = 56;
inline constexpr std::size_t kLegacyStationGroupKeyRequestWireSize = 32;
inline constexpr std::size_t kStationGroupKeyRequestWireSize = 40;
inline constexpr std::uint32_t kStationSecurityProfileWireVersion = 2;
inline constexpr std::size_t kStationSecurityProfileHeaderWireSize = 16;
inline constexpr std::size_t kStationSecurityProfileRsnSlotWireSize =
    PassiveScanNetwork::kMaximumRsnInformationSize;
inline constexpr std::size_t kStationSecurityProfileWireSize =
    kStationSecurityProfileHeaderWireSize +
    (2 * kStationSecurityProfileRsnSlotWireSize);

struct StationNetworkSelection {
  Channel channel;
  MacAddress bssid;
  std::array<std::byte, 32> ssid{};
  std::uint8_t ssidLength{};
  bool activeProbeRequired{};

  std::span<const std::byte> ssidBytes() const noexcept {
    return std::span<const std::byte>(ssid.data(), ssidLength);
  }
};

struct StationKeyMaterial {
  std::array<std::byte, 16> pairwiseTemporalKey{};
  std::array<std::byte, 16> groupTemporalKey{};
  std::array<std::byte, 8> groupReceiveSequenceCounter{};
  std::uint8_t groupKeyIndex{};

  void clear() noexcept;
};

struct StationGroupKeyMaterial {
  std::array<std::byte, 16> temporalKey{};
  std::array<std::byte, 8> receiveSequenceCounter{};
  std::uint8_t keyIndex{};

  void clear() noexcept;
};

class StationConnectionControlWire {
public:
  static bool decodeConnectRequest(std::span<const std::byte> input,
                                   StationNetworkSelection &output) noexcept;
  static bool decodeEapolTransmitRequest(
      std::span<const std::byte> input,
      std::span<const std::byte> &ethernetFrame) noexcept;
  static bool decodeKeyRequest(std::span<const std::byte> input,
                               StationKeyMaterial &output) noexcept;
  static bool decodeGroupKeyRequest(std::span<const std::byte> input,
                                    StationGroupKeyMaterial &output) noexcept;
  static std::vector<std::byte>
  encodeEapolFrame(std::span<const std::byte> ethernetFrame,
                   std::uint64_t sequence);
  static bool
  encodeSecurityProfile(std::span<const std::byte> supplicantRsnInformation,
                        std::span<const std::byte> authenticatorRsnInformation,
                        std::vector<std::byte> &output);
};

class StationLinkController {
public:
  virtual ~StationLinkController() = default;
  virtual std::error_code setStationLinkSecured(bool secured) noexcept = 0;
};

class StationConnectionControl final : public StationEthernetFrameSink,
                                       public StationManagementFrameReceiver {
public:
  static constexpr std::size_t kEapolQueueCapacity = 8;

  StationConnectionControl(Mt7921StationControl &capabilityControl,
                           Mt7921RadioController &radio,
                           Mt7921CaptureSource &scanSource,
                           StationConnectionOrchestrator &orchestrator,
                           StationSecurityCoordinator &security,
                           Mt7921StationDataPath &dataPath,
                           StationLinkController &link,
                           MacAddress stationAddress,
                           std::uint16_t peerWcid) noexcept;

  std::error_code handle(std::uint64_t selector,
                         std::span<const std::byte> input,
                         std::vector<std::byte> &output);
  std::error_code
  receiveStationEthernetFrame(std::span<const std::byte> frame) override;
  void
  receivedStationManagementFrame(Channel channel,
                                 std::span<const std::byte> frame) override;
  void receivedStationTransmitStatus() override;
  void receivedStationTimer(std::uint64_t generation,
                            std::uint64_t nowMilliseconds) override;
  void receivedStationTransportFailure() noexcept;
  void beginShutdown() noexcept;

private:
  struct EapolQueueEntry {
    std::array<std::byte, kMaximumStationEapolFrameSize> frame{};
    std::size_t length{};
    std::uint64_t sequence{};
  };

  std::error_code connect(std::span<const std::byte> input);
  std::error_code status(std::vector<std::byte> &output);
  std::error_code disconnect();
  std::error_code nextEapol(std::vector<std::byte> &output);
  std::error_code transmitEapol(std::span<const std::byte> input);
  std::error_code installKeys(std::span<const std::byte> input);
  std::error_code replaceGroupKey(std::span<const std::byte> input);
  std::error_code securePort();
  std::error_code securityProfile(std::vector<std::byte> &output);
  std::error_code beginTransmitBlockAck();
  bool handleBlockAckAction(std::span<const std::byte> frame);
  std::uint16_t nextBlockAckSequenceNumber() noexcept;
  std::error_code reconcile();
  std::error_code cleanupConnection(bool sendDisconnect) noexcept;
  std::error_code prepareRadio(StationChannelDefinition channel);
  std::error_code restoreRadio() noexcept;
  bool resolveTarget(const StationNetworkSelection &selection,
                     StationConnectionTarget &target) noexcept;
  void refreshVisibleState(
      const StationManagementSessionStatus &management) noexcept;
  void clearEapolQueue() noexcept;
  bool popEapol(EapolQueueEntry &entry) noexcept;
  static bool isEapol(std::span<const std::byte> frame) noexcept;
  static bool sameAddress(std::span<const std::byte> bytes,
                          const MacAddress &address) noexcept;
  static bool sameChannel(Channel left, Channel right) noexcept;
  void lock() const noexcept;
  void unlock() const noexcept;
  void lockQueue() const noexcept;
  void unlockQueue() const noexcept;

  Mt7921StationControl &capabilityControl_;
  Mt7921RadioController &radio_;
  Mt7921CaptureSource &scanSource_;
  StationConnectionOrchestrator &orchestrator_;
  StationSecurityCoordinator &security_;
  Mt7921StationDataPath &dataPath_;
  StationLinkController &link_;
  MacAddress stationAddress_;
  std::uint16_t peerWcid_;
  std::array<PassiveScanRecord, PassiveScanDatabase::kCapacity> scanRecords_{};
  StationConnectionTarget target_{};
  StationManagementSessionStatus lastManagementStatus_{};
  Channel originalChannel_{1, RadioBand::band2GHz};
  StationChannelDefinition originalChannelDefinition_{
      stationChannelDefinition(originalChannel_)};
  Mt7921RadioState originalRadioState_{Mt7921RadioState::idle};
  mutable std::atomic_flag operationInProgress_ = ATOMIC_FLAG_INIT;
  mutable std::atomic_flag queueInProgress_ = ATOMIC_FLAG_INIT;
  std::atomic<bool> acceptingEapol_{false};
  std::array<EapolQueueEntry, kEapolQueueCapacity> eapolQueue_{};
  std::size_t eapolQueueHead_{};
  std::size_t eapolQueueCount_{};
  std::uint64_t eapolSequence_{};
  std::uint16_t blockAckSequenceNumber_{};
  std::uint8_t pendingBlockAckDialogToken_{};
  bool transmitBlockAckPending_{};
  bool transmitBlockAckEnabled_{};
  std::array<bool, 8> receiveBlockAckEnabled_{};
  bool hasTarget_{};
  bool radioPrepared_{};
  bool ownsMonitorMode_{};
  bool securityStarted_{};
  bool keysInstalled_{};
  bool shuttingDown_{};
};

} // namespace alfa
