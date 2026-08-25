#include "Mt7921RadioController.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace alfa {
namespace {

class OperationGuard {
public:
  explicit OperationGuard(std::atomic_flag &flag) noexcept : flag_(flag) {}
  ~OperationGuard() { flag_.clear(std::memory_order_release); }

  OperationGuard(const OperationGuard &) = delete;
  OperationGuard &operator=(const OperationGuard &) = delete;

private:
  std::atomic_flag &flag_;
};

bool sameChannel(Channel left, Channel right) noexcept {
  return left.number == right.number && left.band == right.band;
}

bool sameChannelDefinition(StationChannelDefinition left,
                           StationChannelDefinition right) noexcept {
  return sameChannel(left.primary, right.primary) &&
         left.centerChannel == right.centerChannel && left.width == right.width;
}

bool isDfsChannel(Channel channel) noexcept {
  return channel.band == RadioBand::band5GHz && channel.number >= 52 &&
         channel.number <= 144;
}

std::uint32_t encodeChannel(Channel channel) noexcept {
  return channel.number | (static_cast<std::uint32_t>(channel.band) << 16U);
}

} // namespace

Mt7921RadioController::Mt7921RadioController(
    RuntimeMcuCommandTransport &mcu, Mt7921RadioHardwareConfiguration &hardware,
    RadioModeObserver *modeObserver) noexcept
    : mcu_(mcu), hardware_(hardware), modeObserver_(modeObserver) {}

std::error_code Mt7921RadioController::markFirmwareReady() {
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  const auto current = state_.load(std::memory_order_acquire);
  if (current != Mt7921RadioState::idle) {
    return current == Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_in_progress);
  }
  state_.store(Mt7921RadioState::firmwareReady, std::memory_order_release);
  return {};
}

std::error_code Mt7921RadioController::initialize(
    MacAddress address, Mt7921AntennaConfiguration antennas,
    std::array<char, 2> countryCode, std::span<const Channel> allowedChannels,
    Channel initialChannel, std::span<const Channel> injectionChannels) {
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (state_.load(std::memory_order_acquire) !=
      Mt7921RadioState::firmwareReady) {
    return state_.load(std::memory_order_acquire) ==
                   Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_not_permitted);
  }
  if (!Mt7921RadioProtocol::isValidUnicastMacAddress(address) ||
      allowedChannels.empty()) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  Mt7921RadioCommand domain;
  if (const auto error = Mt7921RadioProtocol::channelDomain(
          countryCode, allowedChannels, domain)) {
    return error;
  }
  if (std::ranges::none_of(allowedChannels, [initialChannel](Channel value) {
        return sameChannel(value, initialChannel);
      })) {
    return std::make_error_code(std::errc::permission_denied);
  }
  for (std::size_t index = 0; index < injectionChannels.size(); ++index) {
    const Channel channel = injectionChannels[index];
    const bool duplicate = std::ranges::any_of(
        injectionChannels.first(index),
        [channel](Channel value) { return sameChannel(value, channel); });
    const bool allowed =
        std::ranges::any_of(allowedChannels, [channel](Channel value) {
          return sameChannel(value, channel);
        });
    const bool unsupportedChannel14 =
        channel.band == RadioBand::band2GHz && channel.number == 14 &&
        countryCode != std::array<char, 2>{'J', 'P'};
    if (duplicate || !allowed || isDfsChannel(channel) ||
        channel.band == RadioBand::band6GHz || unsupportedChannel14) {
      return std::make_error_code(std::errc::permission_denied);
    }
  }

  Mt7921RadioCommand channel;
  if (const auto error = Mt7921RadioProtocol::channelInfo(
          initialChannel, antennas, Mt7921ChannelOperation::initializeRxPath,
          channel)) {
    return error;
  }

  state_.store(Mt7921RadioState::radioInitializing, std::memory_order_release);
  if (const auto error = execute(Mt7921RadioProtocol::eepromCalibration())) {
    return fail(error);
  }
  if (const auto error = execute(Mt7921RadioProtocol::macEnable(true))) {
    return fail(error);
  }
  if (const auto error = hardware_.initializeMac()) {
    return fail(error);
  }
  if (const auto error = hardware_.clearWirelessTable()) {
    return fail(error);
  }
  if (const auto error = execute(Mt7921RadioProtocol::rtsThreshold())) {
    return fail(error);
  }
  if (const auto error = execute(domain)) {
    return fail(error);
  }
  if (const auto error = execute(channel)) {
    return fail(error);
  }
  if (const auto error = hardware_.configureTiming(initialChannel)) {
    return fail(error);
  }
  if (const auto error = hardware_.resetCounters()) {
    return fail(error);
  }

  address_ = address;
  antennas_ = antennas;
  allowedChannels_.assign(allowedChannels.begin(), allowedChannels.end());
  injectionChannels_.assign(injectionChannels.begin(), injectionChannels.end());
  currentChannel_ = initialChannel;
  currentChannelDefinition_ = stationChannelDefinition(initialChannel);
  encodedCurrentChannel_.store(encodeChannel(initialChannel),
                               std::memory_order_release);
  state_.store(Mt7921RadioState::radioReady, std::memory_order_release);
  return {};
}

std::error_code Mt7921RadioController::enableMonitor() {
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (state_.load(std::memory_order_acquire) != Mt7921RadioState::radioReady) {
    return state_.load(std::memory_order_acquire) ==
                   Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_not_permitted);
  }

  Mt7921RadioCommand radioLink;
  if (const auto error = Mt7921RadioProtocol::bssRadioLinkDefinition(
          currentChannelDefinition_, antennas_, radioLink)) {
    return error;
  }
  Mt7921RadioCommand snifferChannel;
  if (const auto error = Mt7921RadioProtocol::snifferChannelDefinition(
          currentChannelDefinition_, snifferChannel)) {
    return error;
  }

  state_.store(Mt7921RadioState::monitorEnabling, std::memory_order_release);
  const std::array setupCommands{
      Mt7921RadioProtocol::exitPowerManagement(),
      Mt7921RadioProtocol::setPowerSaveAwake(),
      Mt7921RadioProtocol::deviceInfo(address_, true),
      Mt7921RadioProtocol::bssBasicAndQos(currentChannel_.band, true),
      radioLink,
      Mt7921RadioProtocol::bssHeCapabilities(),
      Mt7921RadioProtocol::bssBasicRates(),
      Mt7921RadioProtocol::edca(),
      Mt7921RadioProtocol::setDeepSleep(false),
      Mt7921RadioProtocol::snifferEnable(true),
      snifferChannel,
      Mt7921RadioProtocol::openReceiveFilter(),
      Mt7921RadioProtocol::disableBeaconFilter(),
      Mt7921RadioProtocol::abortBssFiltering(),
  };
  for (const auto &request : setupCommands) {
    if (const auto error = execute(request)) {
      return fail(error);
    }
  }
  if (const auto error = hardware_.reenableReceiveDma()) {
    return fail(error);
  }

  monitorBssOwned_.store(true, std::memory_order_release);
  state_.store(Mt7921RadioState::monitorReady, std::memory_order_release);
  return {};
}

std::error_code Mt7921RadioController::disableMonitor() {
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  if (state_.load(std::memory_order_acquire) !=
      Mt7921RadioState::monitorReady) {
    return state_.load(std::memory_order_acquire) ==
                   Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_not_permitted);
  }

  if (const auto error = execute(Mt7921RadioProtocol::snifferEnable(false))) {
    return fail(error);
  }
  if (monitorBssOwned_.exchange(false, std::memory_order_acq_rel)) {
    if (const auto error = execute(
            Mt7921RadioProtocol::bssBasicAndQos(currentChannel_.band, false))) {
      return fail(error);
    }
  }
  if (const auto error =
          execute(Mt7921RadioProtocol::deviceInfo(address_, false))) {
    return fail(error);
  }

  state_.store(Mt7921RadioState::radioReady, std::memory_order_release);
  return {};
}

std::error_code Mt7921RadioController::enterStationMode() {
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  const auto currentState = state_.load(std::memory_order_acquire);
  if (currentState != Mt7921RadioState::monitorReady) {
    return currentState == Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_not_permitted);
  }

  Mt7921RadioCommand stationChannel;
  if (const auto error = Mt7921RadioProtocol::channelDefinitionInfo(
          currentChannelDefinition_, antennas_,
          Mt7921ChannelOperation::switchChannel, stationChannel)) {
    return error;
  }
  if (isDfsChannel(currentChannel_)) {
    stationChannel.payload[5] = std::byte{5};
  }

  if (const auto error = execute(Mt7921RadioProtocol::snifferEnable(false))) {
    return fail(error);
  }
  if (monitorBssOwned_.exchange(false, std::memory_order_acq_rel)) {
    if (const auto error = execute(
            Mt7921RadioProtocol::bssBasicAndQos(currentChannel_.band, false))) {
      return fail(error);
    }
  }
  if (const auto error = execute(Mt7921RadioProtocol::stationReceiveFilter())) {
    return fail(error);
  }
  if (const auto error = execute(stationChannel)) {
    return fail(error);
  }
  state_.store(Mt7921RadioState::stationReady, std::memory_order_release);
  if (modeObserver_ != nullptr) {
    modeObserver_->radioStationModeChanged(true);
  }
  return {};
}

std::error_code Mt7921RadioController::leaveStationMode() {
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  const auto currentState = state_.load(std::memory_order_acquire);
  if (currentState != Mt7921RadioState::stationReady) {
    return currentState == Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_not_permitted);
  }

  Mt7921RadioCommand snifferChannel;
  if (const auto error = Mt7921RadioProtocol::snifferChannelDefinition(
          currentChannelDefinition_, snifferChannel)) {
    return error;
  }
  Mt7921RadioCommand radioLink;
  if (const auto error = Mt7921RadioProtocol::bssRadioLinkDefinition(
          currentChannelDefinition_, antennas_, radioLink)) {
    return error;
  }
  const std::array setupCommands{
      Mt7921RadioProtocol::bssBasicAndQos(currentChannel_.band, true),
      radioLink,
      Mt7921RadioProtocol::bssHeCapabilities(),
      Mt7921RadioProtocol::bssBasicRates(),
      Mt7921RadioProtocol::edca(),
      Mt7921RadioProtocol::snifferEnable(true),
      snifferChannel,
      Mt7921RadioProtocol::openReceiveFilter(),
      Mt7921RadioProtocol::disableBeaconFilter(),
      Mt7921RadioProtocol::abortBssFiltering(),
  };
  for (const auto &request : setupCommands) {
    if (const auto error = execute(request)) {
      return fail(error);
    }
  }
  if (const auto error = hardware_.reenableReceiveDma()) {
    return fail(error);
  }

  monitorBssOwned_.store(true, std::memory_order_release);
  state_.store(Mt7921RadioState::monitorReady, std::memory_order_release);
  if (modeObserver_ != nullptr) {
    modeObserver_->radioStationModeChanged(false);
  }
  return {};
}

std::error_code Mt7921RadioController::setChannel(Channel channel) {
  return setStationChannel(stationChannelDefinition(channel));
}

std::error_code
Mt7921RadioController::setStationChannel(StationChannelDefinition channel) {
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  const auto priorState = state_.load(std::memory_order_acquire);
  if (priorState != Mt7921RadioState::radioReady &&
      priorState != Mt7921RadioState::monitorReady) {
    return priorState == Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_not_permitted);
  }
  const bool validDefinition =
      channel.width == ChannelWidth::mhz20
          ? channel.centerChannel == channel.primary.number
          : isManagedStationChannelDefinition(channel);
  if (!validDefinition || !isAuthorized(channel.primary)) {
    return std::make_error_code(std::errc::permission_denied);
  }
  if (sameChannelDefinition(channel, currentChannelDefinition_)) {
    return {};
  }

  Mt7921RadioCommand channelCommand;
  if (const auto error = Mt7921RadioProtocol::channelDefinitionInfo(
          channel, antennas_, Mt7921ChannelOperation::switchChannel,
          channelCommand)) {
    return error;
  }
  const auto channelError = execute(channelCommand);
  if (modeObserver_ != nullptr && channelCommand.payload.size() >= 11) {
    if (channelCommandDiagnosticsSequence_ !=
        std::numeric_limits<std::uint64_t>::max()) {
      ++channelCommandDiagnosticsSequence_;
    }
    modeObserver_->radioChannelCommandObserved({
        .sequence = channelCommandDiagnosticsSequence_,
        .channelDefinition = channel,
        .commandError = channelError.value(),
        .commandIdentifier = channelCommand.command.identifier,
        .encodedControlChannel =
            static_cast<std::uint8_t>(channelCommand.payload[0]),
        .encodedCenterChannel =
            static_cast<std::uint8_t>(channelCommand.payload[1]),
        .encodedBandwidth =
            static_cast<std::uint8_t>(channelCommand.payload[2]),
        .encodedTxStreams =
            static_cast<std::uint8_t>(channelCommand.payload[3]),
        .encodedRxStreams =
            static_cast<std::uint8_t>(channelCommand.payload[4]),
        .encodedSwitchReason =
            static_cast<std::uint8_t>(channelCommand.payload[5]),
        .encodedBandIndex =
            static_cast<std::uint8_t>(channelCommand.payload[6]),
        .encodedCenterChannel2 =
            static_cast<std::uint8_t>(channelCommand.payload[7]),
        .encodedChannelBand =
            static_cast<std::uint8_t>(channelCommand.payload[10]),
        .valid = true,
        .responseCompleted = !channelError,
    });
  }
  if (channelError) {
    return fail(channelError);
  }
  if (const auto error = hardware_.configureTiming(channel.primary)) {
    return fail(error);
  }
  if (const auto error = hardware_.resetCounters()) {
    return fail(error);
  }

  if (priorState == Mt7921RadioState::monitorReady) {
    Mt7921RadioCommand radioLink;
    if (const auto error = Mt7921RadioProtocol::bssRadioLinkDefinition(
            channel, antennas_, radioLink)) {
      return fail(error);
    }
    if (const auto error = execute(radioLink)) {
      return fail(error);
    }
    Mt7921RadioCommand sniffer;
    if (const auto error =
            Mt7921RadioProtocol::snifferChannelDefinition(channel, sniffer)) {
      return fail(error);
    }
    if (const auto error = execute(sniffer)) {
      return fail(error);
    }
    if (const auto error = execute(Mt7921RadioProtocol::openReceiveFilter())) {
      return fail(error);
    }
  }

  currentChannel_ = channel.primary;
  currentChannelDefinition_ = channel;
  encodedCurrentChannel_.store(encodeChannel(channel.primary),
                               std::memory_order_release);
  return {};
}

std::error_code Mt7921RadioController::transmitAuthorizedPacket(
    Channel channel, Mt7921TxQueue queue, std::span<const std::byte> packet,
    Mt7921DataPacketSink &sink) {
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  const auto currentState = state_.load(std::memory_order_acquire);
  if (currentState != Mt7921RadioState::monitorReady) {
    return currentState == Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_not_permitted);
  }
  if (packet.empty()) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (!sameChannel(channel, currentChannel_) ||
      !isInjectionAuthorized(channel)) {
    return std::make_error_code(std::errc::permission_denied);
  }
  return sink.send(queue, packet);
}

std::error_code Mt7921RadioController::transmitStationManagementPacket(
    Channel channel, Mt7921TxQueue queue, std::span<const std::byte> packet,
    Mt7921DataPacketSink &sink) {
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  const auto currentState = state_.load(std::memory_order_acquire);
  if (currentState != Mt7921RadioState::monitorReady &&
      currentState != Mt7921RadioState::stationReady) {
    return currentState == Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_not_permitted);
  }
  if (packet.empty()) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  if (!sameChannel(channel, currentChannel_) || !isAuthorized(channel)) {
    return std::make_error_code(std::errc::permission_denied);
  }
  return sink.sendControl(queue, packet);
}

std::error_code Mt7921RadioController::channelPermissions(
    std::vector<RadioChannelPermission> &output) {
  if (operationInProgress_.test_and_set(std::memory_order_acquire)) {
    return std::make_error_code(std::errc::operation_in_progress);
  }
  OperationGuard guard{operationInProgress_};
  const auto currentState = state_.load(std::memory_order_acquire);
  if (currentState != Mt7921RadioState::radioReady &&
      currentState != Mt7921RadioState::monitorReady &&
      currentState != Mt7921RadioState::stationReady) {
    return currentState == Mt7921RadioState::recoveryRequired
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_not_permitted);
  }

  std::vector<RadioChannelPermission> snapshot;
  snapshot.reserve(allowedChannels_.size());
  for (const Channel channel : allowedChannels_) {
    const bool injectionAllowed =
        std::ranges::any_of(injectionChannels_, [channel](Channel value) {
          return sameChannel(value, channel);
        });
    snapshot.push_back({channel, injectionAllowed});
  }
  output = std::move(snapshot);
  return {};
}

Mt7921RadioState Mt7921RadioController::state() const noexcept {
  return state_.load(std::memory_order_acquire);
}

Channel Mt7921RadioController::currentChannel() const noexcept {
  const std::uint32_t encoded =
      encodedCurrentChannel_.load(std::memory_order_acquire);
  return {static_cast<std::uint16_t>(encoded & 0xffffU),
          static_cast<RadioBand>((encoded >> 16U) & 0xffU)};
}

StationChannelDefinition
Mt7921RadioController::currentChannelDefinition() const noexcept {
  while (operationInProgress_.test(std::memory_order_acquire)) {
    operationInProgress_.wait(true, std::memory_order_acquire);
  }
  return currentChannelDefinition_;
}

bool Mt7921RadioController::isInjectionAuthorized(
    Channel channel) const noexcept {
  return std::ranges::any_of(injectionChannels_, [channel](Channel value) {
    return sameChannel(value, channel);
  });
}

std::error_code
Mt7921RadioController::execute(const Mt7921RadioCommand &request) {
  OwnedMcuResponse response;
  return mcu_.executeRuntime(request.command, request.payload,
                             request.expectsResponse ? &response : nullptr);
}

std::error_code Mt7921RadioController::fail(std::error_code error) noexcept {
  const auto previous = state_.exchange(Mt7921RadioState::recoveryRequired,
                                        std::memory_order_acq_rel);
  if (previous == Mt7921RadioState::stationReady && modeObserver_ != nullptr) {
    modeObserver_->radioStationModeChanged(false);
  }
  return error ? error : std::make_error_code(std::errc::io_error);
}

bool Mt7921RadioController::isAuthorized(Channel channel) const noexcept {
  return std::ranges::any_of(allowedChannels_, [channel](Channel value) {
    return sameChannel(value, channel);
  });
}

} // namespace alfa
