#include "Mt7921RadioController.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <system_error>
#include <vector>

namespace {

struct RecordedCommand {
  alfa::Mt7921RuntimeCommand command;
  std::vector<std::byte> payload;
  bool expectsResponse{false};
};

class FakeMcu final : public alfa::RuntimeMcuCommandTransport {
public:
  std::vector<RecordedCommand> commands;
  std::error_code error{};
  std::size_t failAt{static_cast<std::size_t>(-1)};

  std::error_code executeRuntime(alfa::Mt7921RuntimeCommand command,
                                 std::span<const std::byte> payload,
                                 alfa::OwnedMcuResponse *response) override {
    commands.push_back(
        {command, {payload.begin(), payload.end()}, response != nullptr});
    if (commands.size() - 1 == failAt) {
      return error;
    }
    return {};
  }
};

class FakeHardware final : public alfa::Mt7921RadioHardwareConfiguration {
public:
  std::size_t initializeCalls{0};
  std::size_t clearCalls{0};
  std::vector<alfa::Channel> timingChannels;
  std::size_t resetCalls{0};
  std::size_t reenableCalls{0};
  std::error_code error{};

  std::error_code initializeMac() override {
    ++initializeCalls;
    return error;
  }

  std::error_code clearWirelessTable() override {
    ++clearCalls;
    return error;
  }

  std::error_code configureTiming(alfa::Channel channel) override {
    timingChannels.push_back(channel);
    return error;
  }

  std::error_code resetCounters() override {
    ++resetCalls;
    return error;
  }

  std::error_code reenableReceiveDma() override {
    ++reenableCalls;
    return error;
  }
};

class FakeModeObserver final : public alfa::RadioModeObserver {
public:
  std::vector<bool> stationStates;
  std::vector<alfa::RadioChannelCommandDiagnosticsSnapshot>
      channelCommandSnapshots;

  void radioStationModeChanged(bool enabled) noexcept override {
    stationStates.push_back(enabled);
  }

  void
  radioChannelCommandObserved(const alfa::RadioChannelCommandDiagnosticsSnapshot
                                  &snapshot) noexcept override {
    channelCommandSnapshots.push_back(snapshot);
  }
};

constexpr std::array kAllowedChannels{
    alfa::Channel{1, alfa::RadioBand::band2GHz},
    alfa::Channel{6, alfa::RadioBand::band2GHz},
    alfa::Channel{36, alfa::RadioBand::band5GHz},
    alfa::Channel{5, alfa::RadioBand::band6GHz},
};
constexpr alfa::MacAddress kAddress{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};

void initializeRadio(alfa::Mt7921RadioController &controller) {
  assert(!controller.markFirmwareReady());
  assert(!controller.initialize(kAddress, {0x03, 0x03}, {'D', 'E'},
                                kAllowedChannels,
                                {6, alfa::RadioBand::band2GHz}));
}

} // namespace

int main() {
  FakeMcu mcu;
  FakeHardware hardware;
  FakeModeObserver modeObserver;
  alfa::Mt7921RadioController controller{mcu, hardware, &modeObserver};
  assert(controller.state() == alfa::Mt7921RadioState::idle);
  assert(controller.enableMonitor() ==
         std::make_error_code(std::errc::operation_not_permitted));
  initializeRadio(controller);

  assert(controller.state() == alfa::Mt7921RadioState::radioReady);
  assert(controller.currentChannel().number == 6);
  assert(controller.currentChannel().band == alfa::RadioBand::band2GHz);
  assert(mcu.commands.size() == 5);
  assert(mcu.commands[0].command.identifier == 0x21);
  assert(mcu.commands[1].command.identifier == 0x46);
  assert(mcu.commands[2].command.identifier == 0x3e);
  assert(mcu.commands[3].command.identifier == 0x0f);
  assert(mcu.commands[4].command.identifier == 0x4e);
  assert(mcu.commands[0].expectsResponse);
  assert(!mcu.commands[3].expectsResponse);
  assert(hardware.initializeCalls == 1);
  assert(hardware.clearCalls == 1);
  assert(hardware.timingChannels.size() == 1);
  assert(hardware.resetCalls == 1);

  assert(!controller.enableMonitor());
  assert(controller.state() == alfa::Mt7921RadioState::monitorReady);
  assert(mcu.commands.size() == 19);
  constexpr std::array<std::uint16_t, 14> monitorIdentifiers{
      0x07, 0x05, 0x01, 0x02, 0x02, 0x02, 0x02,
      0x1d, 0xca, 0x24, 0x24, 0x0a, 0x02, 0x17};
  for (std::size_t index = 0; index < monitorIdentifiers.size(); ++index) {
    assert(mcu.commands[5 + index].command.identifier ==
           monitorIdentifiers[index]);
  }
  assert(hardware.reenableCalls == 1);

  const std::size_t stationStart = mcu.commands.size();
  assert(!controller.enterStationMode());
  assert(modeObserver.stationStates == std::vector<bool>{true});
  assert(controller.state() == alfa::Mt7921RadioState::stationReady);
  assert(mcu.commands.size() == stationStart + 4);
  assert(mcu.commands[stationStart].command.identifier == 0x24);
  assert(mcu.commands[stationStart].payload[8] == std::byte{0});
  assert(mcu.commands[stationStart + 1].command.identifier == 0x02);
  assert(mcu.commands[stationStart + 1].payload[8] == std::byte{0});
  assert(mcu.commands[stationStart + 2].command.identifier == 0x0a);
  assert(mcu.commands[stationStart + 2].payload[4] == std::byte{1});
  assert(mcu.commands[stationStart + 2].payload[11] == std::byte{0x80});
  assert(mcu.commands[stationStart + 3].command.identifier == 0x08);
  assert(mcu.commands[stationStart + 3].payload[0] == std::byte{6});
  assert(mcu.commands[stationStart + 3].payload[1] == std::byte{6});
  assert(mcu.commands[stationStart + 3].payload[2] == std::byte{0});
  assert(mcu.commands[stationStart + 3].payload[3] == std::byte{2});
  assert(mcu.commands[stationStart + 3].payload[4] == std::byte{2});
  assert(mcu.commands[stationStart + 3].payload[5] == std::byte{0});
  assert(controller.setChannel({36, alfa::RadioBand::band5GHz}) ==
         std::make_error_code(std::errc::operation_not_permitted));

  const std::size_t monitorRestoreStart = mcu.commands.size();
  assert(!controller.leaveStationMode());
  assert(modeObserver.stationStates == (std::vector<bool>{true, false}));
  assert(controller.state() == alfa::Mt7921RadioState::monitorReady);
  assert(mcu.commands.size() == monitorRestoreStart + 10);
  constexpr std::array<std::uint16_t, 10> monitorRestoreIdentifiers{
      0x02, 0x02, 0x02, 0x02, 0x1d, 0x24, 0x24, 0x0a, 0x02, 0x17};
  for (std::size_t index = 0; index < monitorRestoreIdentifiers.size();
       ++index) {
    assert(mcu.commands[monitorRestoreStart + index].command.identifier ==
           monitorRestoreIdentifiers[index]);
  }
  assert(mcu.commands[monitorRestoreStart].payload[8] == std::byte{1});
  assert(hardware.reenableCalls == 2);

  const std::size_t channelSwitchStart = mcu.commands.size();
  assert(!controller.setChannel({36, alfa::RadioBand::band5GHz}));
  assert(controller.currentChannel().number == 36);
  assert(controller.currentChannel().band == alfa::RadioBand::band5GHz);
  assert(mcu.commands.size() == channelSwitchStart + 4);
  assert(mcu.commands[channelSwitchStart].command.identifier == 0x08);
  assert(modeObserver.channelCommandSnapshots.size() == 1);
  const auto &channelSnapshot = modeObserver.channelCommandSnapshots.back();
  assert(channelSnapshot.valid);
  assert(channelSnapshot.responseCompleted);
  assert(channelSnapshot.sequence == 1);
  assert(channelSnapshot.commandError == 0);
  assert(channelSnapshot.commandIdentifier == 0x08);
  assert(channelSnapshot.channelDefinition.primary.number == 36);
  assert(channelSnapshot.channelDefinition.centerChannel == 36);
  assert(channelSnapshot.channelDefinition.width == alfa::ChannelWidth::mhz20);
  assert(channelSnapshot.encodedControlChannel ==
         std::to_integer<std::uint8_t>(
             mcu.commands[channelSwitchStart].payload[0]));
  assert(channelSnapshot.encodedCenterChannel ==
         std::to_integer<std::uint8_t>(
             mcu.commands[channelSwitchStart].payload[1]));
  assert(channelSnapshot.encodedBandwidth ==
         std::to_integer<std::uint8_t>(
             mcu.commands[channelSwitchStart].payload[2]));
  assert(channelSnapshot.encodedTxStreams ==
         std::to_integer<std::uint8_t>(
             mcu.commands[channelSwitchStart].payload[3]));
  assert(channelSnapshot.encodedRxStreams ==
         std::to_integer<std::uint8_t>(
             mcu.commands[channelSwitchStart].payload[4]));
  assert(channelSnapshot.encodedSwitchReason ==
         std::to_integer<std::uint8_t>(
             mcu.commands[channelSwitchStart].payload[5]));
  assert(channelSnapshot.encodedBandIndex ==
         std::to_integer<std::uint8_t>(
             mcu.commands[channelSwitchStart].payload[6]));
  assert(channelSnapshot.encodedCenterChannel2 ==
         std::to_integer<std::uint8_t>(
             mcu.commands[channelSwitchStart].payload[7]));
  assert(channelSnapshot.encodedChannelBand ==
         std::to_integer<std::uint8_t>(
             mcu.commands[channelSwitchStart].payload[10]));
  assert(mcu.commands[channelSwitchStart + 1].command.identifier == 0x02);
  assert(mcu.commands[channelSwitchStart + 2].command.identifier == 0x24);
  assert(mcu.commands[channelSwitchStart + 3].command.identifier == 0x0a);
  assert(hardware.timingChannels.size() == 2);
  assert(hardware.resetCalls == 2);

  const std::size_t commandCount = mcu.commands.size();
  assert(!controller.setChannel({36, alfa::RadioBand::band5GHz}));
  assert(mcu.commands.size() == commandCount);
  assert(controller.setChannel({40, alfa::RadioBand::band5GHz}) ==
         std::make_error_code(std::errc::permission_denied));

  assert(!controller.setChannel({5, alfa::RadioBand::band6GHz}));
  assert(mcu.commands[commandCount].command.identifier == 0x08);

  assert(!controller.disableMonitor());
  assert(controller.state() == alfa::Mt7921RadioState::radioReady);
  const std::size_t teardownStart = mcu.commands.size() - 3;
  assert(mcu.commands[teardownStart].command.identifier == 0x24);
  assert(mcu.commands[teardownStart].payload[8] == std::byte{0});
  assert(mcu.commands[teardownStart + 1].command.identifier == 0x02);
  assert(mcu.commands[teardownStart + 1].payload[8] == std::byte{0});
  assert(mcu.commands[teardownStart + 2].command.identifier == 0x01);
  assert(std::ranges::none_of(
      mcu.commands.begin() + static_cast<std::ptrdiff_t>(teardownStart),
      mcu.commands.end(), [](const RecordedCommand &command) {
        return command.command.identifier == 0xca;
      }));

  FakeMcu wideMcu;
  FakeHardware wideHardware;
  alfa::Mt7921RadioController wideController{wideMcu, wideHardware};
  initializeRadio(wideController);
  assert(!wideController.enableMonitor());
  const std::size_t wideChannelStart = wideMcu.commands.size();
  assert(!wideController.setStationChannel(
      {{36, alfa::RadioBand::band5GHz}, 42, alfa::ChannelWidth::mhz80}));
  assert(wideMcu.commands[wideChannelStart].command.identifier == 0x08);
  assert(wideMcu.commands[wideChannelStart].payload[0] == std::byte{36});
  assert(wideMcu.commands[wideChannelStart].payload[1] == std::byte{42});
  assert(wideMcu.commands[wideChannelStart].payload[2] == std::byte{2});
  assert(wideMcu.commands[wideChannelStart].payload[3] == std::byte{2});
  assert(wideMcu.commands[wideChannelStart].payload[4] == std::byte{2});

  constexpr std::array dfsChannels{
      alfa::Channel{100, alfa::RadioBand::band5GHz}};
  FakeMcu dfsMcu;
  FakeHardware dfsHardware;
  alfa::Mt7921RadioController dfsController{dfsMcu, dfsHardware};
  assert(!dfsController.markFirmwareReady());
  assert(!dfsController.initialize(kAddress, {0x03, 0x03}, {'D', 'E'},
                                   dfsChannels, dfsChannels.front()));
  assert(!dfsController.enableMonitor());
  const std::size_t dfsStationStart = dfsMcu.commands.size();
  assert(!dfsController.enterStationMode());
  assert(dfsMcu.commands.size() == dfsStationStart + 4);
  assert(dfsMcu.commands[dfsStationStart + 3].command.identifier == 0x08);
  assert(dfsMcu.commands[dfsStationStart + 3].payload[0] == std::byte{100});
  assert(dfsMcu.commands[dfsStationStart + 3].payload[5] == std::byte{5});

  FakeMcu monitorOnlyMcu;
  FakeHardware monitorOnlyHardware;
  alfa::Mt7921RadioController monitorOnlyController{monitorOnlyMcu,
                                                    monitorOnlyHardware};
  initializeRadio(monitorOnlyController);
  assert(!monitorOnlyController.enableMonitor());
  const std::size_t monitorOnlyTeardown = monitorOnlyMcu.commands.size();
  assert(!monitorOnlyController.disableMonitor());
  assert(monitorOnlyMcu.commands.size() == monitorOnlyTeardown + 3);
  assert(monitorOnlyMcu.commands[monitorOnlyTeardown + 1].command.identifier ==
         0x02);

  FakeMcu badMacMcu;
  FakeHardware badMacHardware;
  alfa::Mt7921RadioController badMacController{badMacMcu, badMacHardware};
  assert(!badMacController.markFirmwareReady());
  assert(badMacController.initialize({}, {0x03, 0x03}, {'D', 'E'},
                                     kAllowedChannels,
                                     {6, alfa::RadioBand::band2GHz}) ==
         std::make_error_code(std::errc::invalid_argument));
  assert(badMacController.state() == alfa::Mt7921RadioState::firmwareReady);

  FakeMcu failedChannelMcu;
  FakeHardware failedChannelHardware;
  FakeModeObserver failedChannelObserver;
  alfa::Mt7921RadioController failedChannelController{
      failedChannelMcu, failedChannelHardware, &failedChannelObserver};
  initializeRadio(failedChannelController);
  failedChannelMcu.error = std::make_error_code(std::errc::timed_out);
  failedChannelMcu.failAt = failedChannelMcu.commands.size();
  assert(failedChannelController.setChannel({36, alfa::RadioBand::band5GHz}) ==
         failedChannelMcu.error);
  assert(failedChannelObserver.channelCommandSnapshots.size() == 1);
  const auto &failedChannelSnapshot =
      failedChannelObserver.channelCommandSnapshots.back();
  assert(failedChannelSnapshot.valid);
  assert(!failedChannelSnapshot.responseCompleted);
  assert(failedChannelSnapshot.commandError == failedChannelMcu.error.value());
  assert(failedChannelSnapshot.commandIdentifier == 0x08);
  assert(failedChannelController.state() ==
         alfa::Mt7921RadioState::recoveryRequired);

  FakeMcu unauthorizedMcu;
  FakeHardware unauthorizedHardware;
  alfa::Mt7921RadioController unauthorizedController{unauthorizedMcu,
                                                     unauthorizedHardware};
  assert(!unauthorizedController.markFirmwareReady());
  assert(unauthorizedController.initialize(kAddress, {0x03, 0x03}, {'D', 'E'},
                                           kAllowedChannels,
                                           {40, alfa::RadioBand::band5GHz}) ==
         std::make_error_code(std::errc::permission_denied));

  FakeMcu failedMcu;
  FakeHardware failedHardware;
  failedMcu.error = std::make_error_code(std::errc::timed_out);
  failedMcu.failAt = 1;
  alfa::Mt7921RadioController failedController{failedMcu, failedHardware};
  assert(!failedController.markFirmwareReady());
  assert(failedController.initialize(kAddress, {0x03, 0x03}, {'D', 'E'},
                                     kAllowedChannels,
                                     {6, alfa::RadioBand::band2GHz}) ==
         std::make_error_code(std::errc::timed_out));
  assert(failedController.state() == alfa::Mt7921RadioState::recoveryRequired);
  assert(failedController.enableMonitor() ==
         std::make_error_code(std::errc::state_not_recoverable));
  return 0;
}
