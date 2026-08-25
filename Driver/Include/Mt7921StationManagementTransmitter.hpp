#pragma once

#include "Mt7921RadioController.hpp"
#include "Mt7921TxStatusSource.hpp"
#include "StationManagementSession.hpp"
#include "StationManagementTransmission.hpp"

#include <atomic>
#include <cstdint>
#include <optional>

namespace alfa {

class StationManagementChannelAccess {
public:
  virtual ~StationManagementChannelAccess() = default;

  virtual std::error_code acquireJoin(Channel channel) = 0;
  virtual std::error_code releaseJoin() = 0;
};

class Mt7921StationJoinController final
    : public StationManagementChannelAccess {
public:
  static constexpr std::uint16_t kJoinDurationMilliseconds = 1000;

  Mt7921StationJoinController(RuntimeMcuCommandTransport &commandTransport,
                              RuntimeMcuEventTransport &eventTransport,
                              std::uint8_t bssIndex) noexcept;

  std::error_code acquireJoin(Channel channel) override;
  std::error_code releaseJoin() override;

private:
  std::uint8_t nextToken() noexcept;
  std::error_code abortToken(std::uint8_t token);

  RuntimeMcuCommandTransport &commandTransport_;
  RuntimeMcuEventTransport &eventTransport_;
  std::uint8_t bssIndex_{};
  std::uint8_t token_{};
  bool active_{};
};

class Mt7921StationManagementTransmitter final
    : public StationManagementFrameTransmitter {
public:
  Mt7921StationManagementTransmitter(
      Mt7921RadioController &radio, Mt7921DataPacketSink &sink,
      std::uint16_t peerWcid, StationManagementChannelAccess &channelAccess,
      Mt7921TxStatusSource *statusSource = nullptr) noexcept;

  std::error_code
  transmitManagementFrame(Channel channel, StationManagementFrameKind kind,
                          std::span<const std::byte> frame) override;
  std::optional<StationManagementTransmitReceipt>
  latestTransmitReceipt() const noexcept override;
  std::error_code completeManagementExchange() override;

private:
  static bool frameMatchesKind(std::span<const std::byte> frame,
                               StationManagementFrameKind kind) noexcept;
  std::uint8_t nextPacketIdentifier() noexcept;

  Mt7921RadioController &radio_;
  Mt7921DataPacketSink &sink_;
  std::uint16_t peerWcid_;
  StationManagementChannelAccess &channelAccess_;
  Mt7921TxStatusSource *statusSource_{nullptr};
  std::atomic<std::uint16_t> packetIdentifierSequence_{0};
  mutable std::atomic_flag receiptLock_ = ATOMIC_FLAG_INIT;
  std::optional<StationManagementTransmitReceipt> latestReceipt_;
};

} // namespace alfa
