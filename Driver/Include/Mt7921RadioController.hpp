#pragma once

#include "Mt7921DataPacketSink.hpp"
#include "Mt7921McuCommandClient.hpp"
#include "Mt7921RadioProtocol.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <system_error>
#include <vector>

namespace alfa {

enum class Mt7921RadioState : std::uint8_t {
  idle,
  firmwareReady,
  radioInitializing,
  radioReady,
  monitorEnabling,
  monitorReady,
  recoveryRequired,
  stationReady,
};

struct RadioChannelPermission {
  Channel channel;
  bool injectionAllowed;
};

struct RadioChannelCommandDiagnosticsSnapshot {
  std::uint64_t sequence{0};
  StationChannelDefinition channelDefinition{};
  std::int32_t commandError{0};
  std::uint16_t commandIdentifier{0};
  std::uint8_t encodedControlChannel{0};
  std::uint8_t encodedCenterChannel{0};
  std::uint8_t encodedBandwidth{0};
  std::uint8_t encodedTxStreams{0};
  std::uint8_t encodedRxStreams{0};
  std::uint8_t encodedSwitchReason{0};
  std::uint8_t encodedBandIndex{0};
  std::uint8_t encodedCenterChannel2{0};
  std::uint8_t encodedChannelBand{0};
  bool valid{false};
  bool responseCompleted{false};
};

class Mt7921RadioHardwareConfiguration {
public:
  virtual ~Mt7921RadioHardwareConfiguration() = default;

  virtual std::error_code initializeMac() = 0;
  virtual std::error_code clearWirelessTable() = 0;
  virtual std::error_code configureTiming(Channel channel) = 0;
  virtual std::error_code resetCounters() = 0;
  virtual std::error_code reenableReceiveDma() = 0;
};

class RadioModeObserver {
public:
  virtual ~RadioModeObserver() = default;
  virtual void radioStationModeChanged(bool enabled) noexcept = 0;
  virtual void radioChannelCommandObserved(
      const RadioChannelCommandDiagnosticsSnapshot &) noexcept {}
};

class Mt7921RadioController final {
public:
  Mt7921RadioController(RuntimeMcuCommandTransport &mcu,
                        Mt7921RadioHardwareConfiguration &hardware,
                        RadioModeObserver *modeObserver = nullptr) noexcept;

  std::error_code markFirmwareReady();
  std::error_code initialize(MacAddress address,
                             Mt7921AntennaConfiguration antennas,
                             std::array<char, 2> countryCode,
                             std::span<const Channel> allowedChannels,
                             Channel initialChannel,
                             std::span<const Channel> injectionChannels = {});
  std::error_code enableMonitor();
  std::error_code disableMonitor();
  std::error_code enterStationMode();
  std::error_code leaveStationMode();
  std::error_code setChannel(Channel channel);
  std::error_code setStationChannel(StationChannelDefinition channel);
  std::error_code transmitAuthorizedPacket(Channel channel, Mt7921TxQueue queue,
                                           std::span<const std::byte> packet,
                                           Mt7921DataPacketSink &sink);
  std::error_code
  transmitStationManagementPacket(Channel channel, Mt7921TxQueue queue,
                                  std::span<const std::byte> packet,
                                  Mt7921DataPacketSink &sink);
  std::error_code
  channelPermissions(std::vector<RadioChannelPermission> &output);

  Mt7921RadioState state() const noexcept;
  Channel currentChannel() const noexcept;
  StationChannelDefinition currentChannelDefinition() const noexcept;
  bool isInjectionAuthorized(Channel channel) const noexcept;

private:
  std::error_code execute(const Mt7921RadioCommand &request);
  std::error_code fail(std::error_code error) noexcept;
  bool isAuthorized(Channel channel) const noexcept;

  RuntimeMcuCommandTransport &mcu_;
  Mt7921RadioHardwareConfiguration &hardware_;
  RadioModeObserver *modeObserver_;
  std::atomic<Mt7921RadioState> state_{Mt7921RadioState::idle};
  std::atomic<bool> monitorBssOwned_{false};
  std::atomic_flag operationInProgress_ = ATOMIC_FLAG_INIT;
  MacAddress address_{};
  Mt7921AntennaConfiguration antennas_{};
  std::vector<Channel> allowedChannels_;
  std::vector<Channel> injectionChannels_;
  Channel currentChannel_{1, RadioBand::band2GHz};
  StationChannelDefinition currentChannelDefinition_{
      stationChannelDefinition(currentChannel_)};
  std::atomic<std::uint32_t> encodedCurrentChannel_{1};
  std::uint64_t channelCommandDiagnosticsSequence_{0};
};

} // namespace alfa
