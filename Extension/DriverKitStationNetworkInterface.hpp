#pragma once

#include "../Driver/Include/Mt7921StationDataPath.hpp"
#include "../Driver/Include/StationConnectionControl.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>

class AlfaUsbDriver;
class IODispatchQueue;
class IOUserNetworkPacket;
class IOUserNetworkPacketBufferPool;
class IOUserNetworkPacketQueue;
class IOUserNetworkRxCompletionQueue;
class IOUserNetworkRxSubmissionQueue;
class IOUserNetworkTxCompletionQueue;
class IOUserNetworkTxSubmissionQueue;
class OSAction;

class DriverKitStationNetworkInterface final
    : public alfa::StationEthernetFrameSink,
      public alfa::StationLinkController {
public:
  explicit DriverKitStationNetworkInterface(AlfaUsbDriver &owner) noexcept;
  ~DriverKitStationNetworkInterface() override;

  std::error_code initialize() noexcept;
  void attachDataPath(alfa::Mt7921StationDataPath *dataPath) noexcept;
  std::error_code setInterfaceEnabled(bool enabled) noexcept;
  std::error_code setLinkSecured(bool secured) noexcept;
  std::error_code setStationLinkSecured(bool secured) noexcept override {
    return setLinkSecured(secured);
  }
  void txPacketsAvailable() noexcept;
  void beginShutdown() noexcept;

  std::error_code
  receiveStationEthernetFrame(std::span<const std::byte> frame) override;

  bool initialized() const noexcept;
  bool interfaceEnabled() const noexcept;
  bool linkSecured() const noexcept;

private:
  static constexpr std::uint32_t kPacketCount = 256;
  static constexpr std::uint32_t kBufferSize = 2048;
  static constexpr std::uint32_t kQueueCapacity = 128;
  static constexpr std::uint32_t kPacketBatchSize = kQueueCapacity;
  static constexpr std::uint8_t kEthernetHeaderLength = 14;

  std::error_code createResources() noexcept;
  std::error_code installTxHandler() noexcept;
  std::error_code setQueuesEnabled(bool enabled) noexcept;
  void completeTxPacket(IOUserNetworkPacket *packet,
                        std::int32_t status) noexcept;
  void releaseResources() noexcept;
  void lock() const noexcept;
  void unlock() const noexcept;

  AlfaUsbDriver &owner_;
  alfa::Mt7921StationDataPath *dataPath_{nullptr};
  IOUserNetworkPacketBufferPool *packetPool_{nullptr};
  IOUserNetworkTxSubmissionQueue *txSubmissionQueue_{nullptr};
  IOUserNetworkTxCompletionQueue *txCompletionQueue_{nullptr};
  IOUserNetworkRxSubmissionQueue *rxSubmissionQueue_{nullptr};
  IOUserNetworkRxCompletionQueue *rxCompletionQueue_{nullptr};
  IODispatchQueue *dispatchQueue_{nullptr};
  OSAction *txPacketAction_{nullptr};
  mutable std::atomic_flag operationInProgress_ = ATOMIC_FLAG_INIT;
  bool initialized_{};
  bool interfaceEnabled_{};
  bool linkSecured_{};
  bool shuttingDown_{};
};
