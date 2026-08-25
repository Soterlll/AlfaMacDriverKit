#pragma once

#include "RadioTypes.hpp"

#include <array>
#include <cstdint>
#include <system_error>

namespace alfa {

struct StationFirmwareTarget {
  Channel channel;
  StationChannelDefinition channelDefinition{
      {0, RadioBand::band2GHz}, 0, ChannelWidth::mhz20};
  MacAddress stationAddress;
  MacAddress bssid;
  std::uint16_t beaconInterval{};
  std::uint8_t dtimPeriod{};
  bool qosEnabled{};
  std::uint16_t basicRateMask{0x015f};
  std::uint16_t supportedRateMask{0x0fff};
  std::uint8_t rcpi{};
  std::array<std::uint8_t, 10> htMcsReceiveMask{};
  std::uint16_t htCapabilities{};
  std::uint8_t htAmpduParameters{};
  std::uint32_t vhtCapabilities{};
  std::uint16_t vhtReceiveMcsMap{0xffff};
  std::uint16_t vhtTransmitMcsMap{0xffff};
  std::array<std::uint8_t, 6> heMacCapabilities{};
  std::array<std::uint8_t, 11> hePhyCapabilities{};
  std::uint16_t heReceiveMcsMap80{0xffff};
  std::uint16_t heTransmitMcsMap80{0xffff};
  std::uint16_t heRtsThreshold{1023};
  std::uint8_t heDefaultPeDuration{4};
  std::uint8_t heBssColor{};
  bool heBssColorEnabled{};
  bool htSupported{};
  bool vhtSupported{};
  bool heSupported{};
};

struct StationBssRlmDiagnosticsSnapshot {
  std::uint64_t sequence{};
  StationChannelDefinition channelDefinition{};
  std::int32_t firmwareError{};
  std::uint8_t encodedPrimaryChannel{};
  std::uint8_t encodedCenterChannel{};
  std::uint8_t encodedBandwidth{};
  std::uint8_t encodedHtOperation{};
  std::uint8_t encodedSecondaryOffset{};
  std::uint8_t encodedBand{};
  bool valid{};
  bool firmwareAccepted{};
};

class StationBssRlmDiagnosticsObserver {
public:
  virtual ~StationBssRlmDiagnosticsObserver() = default;

  virtual void observedStationBssRlm(
      const StationBssRlmDiagnosticsSnapshot &snapshot) noexcept = 0;
};

enum class StationFirmwareState : std::uint8_t {
  idle,
  bssPrepared,
  peersPrepared,
  active,
  recoveryRequired,
};

enum class StationBlockAckDirection : std::uint8_t {
  transmit,
  receive,
};

struct StationBlockAckConfiguration {
  StationBlockAckDirection direction{StationBlockAckDirection::receive};
  std::uint8_t trafficIdentifier{};
  std::uint16_t startingSequenceNumber{};
  std::uint16_t windowSize{};
  bool amsdu{};
  bool enabled{};
};

struct StationFirmwareStatus {
  StationFirmwareState state{StationFirmwareState::idle};
  bool bssPrepared{};
  bool peersPrepared{};
  bool associationActive{};
  bool shuttingDown{};
  std::uint16_t associationIdentifier{};
  std::uint64_t transactionSequence{};
};

class StationFirmwareBackend {
public:
  virtual ~StationFirmwareBackend() = default;

  virtual std::error_code prepareBss(const StationFirmwareTarget &target) = 0;
  virtual std::error_code preparePeers(const StationFirmwareTarget &target) = 0;
  virtual std::error_code
  activateAssociation(const StationFirmwareTarget &target,
                      std::uint16_t associationIdentifier) = 0;
  virtual std::error_code
  deactivateAssociation(const StationFirmwareTarget &target) = 0;
  virtual std::error_code removePeers(const StationFirmwareTarget &target) = 0;
  virtual std::error_code removeBss(const StationFirmwareTarget &target) = 0;
  virtual std::error_code configureBlockAck(const StationFirmwareTarget &,
                                            std::uint16_t,
                                            StationBlockAckConfiguration) {
    return std::make_error_code(std::errc::not_supported);
  }
};

class StationFirmwareCoordinator final {
public:
  explicit StationFirmwareCoordinator(StationFirmwareBackend &backend) noexcept;

  std::error_code prepare(StationFirmwareTarget target);
  std::error_code activate(std::uint16_t associationIdentifier);
  std::error_code configureBlockAck(StationBlockAckConfiguration configuration);
  std::error_code cleanup() noexcept;
  std::error_code beginShutdown() noexcept;

  StationFirmwareStatus status() const noexcept;

private:
  static bool validTarget(const StationFirmwareTarget &target) noexcept;
  void refreshState() noexcept;

  StationFirmwareBackend &backend_;
  StationFirmwareTarget target_{};
  StationFirmwareState state_{StationFirmwareState::idle};
  bool hasTarget_{false};
  bool bssPrepared_{false};
  bool peersPrepared_{false};
  bool associationActive_{false};
  bool cleanupFailed_{false};
  bool shuttingDown_{false};
  std::uint16_t associationIdentifier_{};
  std::uint64_t transactionSequence_{};
};

} // namespace alfa
