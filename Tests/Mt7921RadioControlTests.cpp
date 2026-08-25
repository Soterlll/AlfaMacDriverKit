#include "Mt7921RadioControl.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>
#include <vector>

namespace {

void write16(std::vector<std::byte> &bytes, std::size_t offset,
             std::uint16_t value) {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void write32(std::vector<std::byte> &bytes, std::size_t offset,
             std::uint32_t value) {
  for (std::size_t index = 0; index < 4; ++index) {
    bytes[offset + index] =
        static_cast<std::byte>(value >> (index * 8U));
  }
}

std::vector<std::byte> initializeRequest() {
  std::vector<std::byte> request(
      alfa::kRadioInitializeHeaderWireSize +
      3 * alfa::kRadioChannelWireSize);
  write32(request, 0, alfa::kRadioControlVersion);
  request[4] = std::byte{'D'};
  request[5] = std::byte{'E'};
  request[6] = std::byte{3};
  request[7] = std::byte{3};
  constexpr std::array<std::uint8_t, 6> mac{
      0x02, 0x11, 0x22, 0x33, 0x44, 0x55};
  for (std::size_t index = 0; index < mac.size(); ++index) {
    request[8 + index] = static_cast<std::byte>(mac[index]);
  }
  request[14] = std::byte{0};
  write16(request, 16, 6);
  write16(request, 18, 3);
  request[24] = std::byte{0};
  request[25] = std::byte{1};
  write16(request, 26, 1);
  request[28] = std::byte{0};
  write16(request, 30, 6);
  request[32] = std::byte{1};
  request[33] = std::byte{1};
  write16(request, 34, 36);
  return request;
}

class FakeFirmwareInitializer final
    : public alfa::DeviceFirmwareInitialization {
public:
  std::error_code initialize(std::span<const std::byte>,
                             std::span<const std::byte>) override {
    return {};
  }
};

class FakeMcu final : public alfa::RuntimeMcuCommandTransport {
public:
  std::size_t calls{0};

  std::error_code executeRuntime(
      alfa::Mt7921RuntimeCommand,
      std::span<const std::byte>,
      alfa::OwnedMcuResponse *) override {
    ++calls;
    return {};
  }
};

class FakeHardware final : public alfa::Mt7921RadioHardwareConfiguration {
public:
  std::error_code initializeMac() override { return {}; }
  std::error_code clearWirelessTable() override { return {}; }
  std::error_code configureTiming(alfa::Channel) override { return {}; }
  std::error_code resetCounters() override { return {}; }
  std::error_code reenableReceiveDma() override { return {}; }
};

class FakeObserver final : public alfa::RadioChannelObserver {
public:
  std::vector<alfa::Channel> channels;

  void radioChannelChanged(alfa::Channel channel) noexcept override {
    channels.push_back(channel);
  }
};

void stageInitializedFirmware(
    alfa::Mt7921FirmwareStagingService &firmware) {
  const std::array patch{std::byte{1}};
  const std::array ram{std::byte{2}};
  assert(!firmware.begin(alfa::FirmwareKind::romPatch, patch.size()));
  assert(!firmware.append(alfa::FirmwareKind::romPatch, 0, patch));
  assert(!firmware.begin(alfa::FirmwareKind::wmRam, ram.size()));
  assert(!firmware.append(alfa::FirmwareKind::wmRam, 0, ram));
  assert(!firmware.commit());
}

} // namespace

int main() {
  const auto request = initializeRequest();
  const auto decoded =
      alfa::Mt7921RadioControlWire::decodeInitialize(request);
  assert(decoded);
  assert(decoded->countryCode[0] == 'D');
  assert(decoded->countryCode[1] == 'E');
  assert(decoded->address.bytes[0] == 0x02);
  assert(decoded->address.bytes[5] == 0x55);
  assert(decoded->initialChannel.number == 6);
  assert(decoded->initialChannel.band == alfa::RadioBand::band2GHz);
  assert(decoded->allowedChannels.size() == 3);
  assert(decoded->allowedChannels[2].number == 36);
  assert(decoded->allowedChannels[2].band == alfa::RadioBand::band5GHz);
  assert(decoded->injectionChannels.size() == 2);
  assert(decoded->injectionChannels[0].number == 1);
  assert(decoded->injectionChannels[1].number == 36);

  auto badReserved = request;
  badReserved[20] = std::byte{1};
  assert(!alfa::Mt7921RadioControlWire::decodeInitialize(badReserved));
  auto badSize = request;
  badSize.pop_back();
  assert(!alfa::Mt7921RadioControlWire::decodeInitialize(badSize));
  auto badBand = request;
  badBand[32] = std::byte{3};
  assert(!alfa::Mt7921RadioControlWire::decodeInitialize(badBand));

  std::array<std::byte, alfa::kRadioSetChannelWireSize> channelBytes{};
  channelBytes[0] = std::byte{1};
  channelBytes[4] = std::byte{1};
  channelBytes[6] = std::byte{36};
  const auto channel =
      alfa::Mt7921RadioControlWire::decodeChannel(channelBytes);
  assert(channel);
  assert(channel->number == 36);
  assert(channel->band == alfa::RadioBand::band5GHz);

  const auto encodedStatus = alfa::Mt7921RadioControlWire::encodeStatus(
      alfa::Mt7921RadioState::monitorReady,
      {36, alfa::RadioBand::band5GHz});
  assert(encodedStatus[0] == std::byte{1});
  assert(encodedStatus[4] ==
         static_cast<std::byte>(alfa::Mt7921RadioState::monitorReady));
  assert(encodedStatus[8] == std::byte{36});
  assert(encodedStatus[10] == std::byte{1});

  std::array<std::byte, alfa::kRadioChannelsWireSize> encodedChannels{};
  const std::array channelPermissions{
      alfa::RadioChannelPermission{
          {1, alfa::RadioBand::band2GHz}, true},
      alfa::RadioChannelPermission{
          {36, alfa::RadioBand::band5GHz}, false},
  };
  assert(alfa::Mt7921RadioControlWire::encodeChannelPermissions(
      channelPermissions, encodedChannels));
  assert(encodedChannels[0] == std::byte{1});
  assert(encodedChannels[4] == std::byte{2});
  assert(encodedChannels[8] == std::byte{0});
  assert(encodedChannels[9] == std::byte{1});
  assert(encodedChannels[10] == std::byte{1});
  assert(encodedChannels[12] == std::byte{1});
  assert(encodedChannels[13] == std::byte{0});
  assert(encodedChannels[14] == std::byte{36});

  FakeFirmwareInitializer firmwareInitializer;
  alfa::Mt7921FirmwareStagingService firmware{firmwareInitializer};
  FakeMcu mcu;
  FakeHardware hardware;
  alfa::Mt7921RadioController controller{mcu, hardware};
  FakeObserver observer;
  alfa::Mt7921RadioControl control{controller, firmware, observer};

  assert(control.handle(alfa::kRadioInitializeSelector, request, {}) ==
         std::make_error_code(std::errc::operation_not_permitted));
  stageInitializedFirmware(firmware);
  assert(!control.handle(alfa::kRadioInitializeSelector, request, {}));
  assert(controller.state() == alfa::Mt7921RadioState::radioReady);
  assert(controller.isInjectionAuthorized(
      {36, alfa::RadioBand::band5GHz}));
  assert(observer.channels.size() == 1);
  assert(observer.channels[0].number == 6);

  assert(!control.handle(alfa::kRadioEnableMonitorSelector, {}, {}));
  assert(controller.state() == alfa::Mt7921RadioState::monitorReady);

  assert(!control.handle(alfa::kRadioSetChannelSelector, channelBytes, {}));
  assert(observer.channels.size() == 2);
  assert(observer.channels[1].number == 36);

  std::array<std::byte, alfa::kRadioStatusWireSize> status{};
  assert(!control.handle(alfa::kRadioStatusSelector, {}, status));
  assert(status[4] ==
         static_cast<std::byte>(alfa::Mt7921RadioState::monitorReady));
  assert(status[8] == std::byte{36});

  std::array<std::byte, alfa::kRadioChannelsWireSize> permissions{};
  assert(!control.handle(alfa::kRadioChannelsSelector, {}, permissions));
  assert(permissions[0] == std::byte{1});
  assert(permissions[4] == std::byte{3});
  assert(permissions[8] == std::byte{0});
  assert(permissions[9] == std::byte{1});
  assert(permissions[10] == std::byte{1});
  assert(permissions[16] == std::byte{1});
  assert(permissions[17] == std::byte{1});
  assert(permissions[18] == std::byte{36});

  assert(!control.handle(alfa::kRadioDisableMonitorSelector, {}, {}));
  assert(controller.state() == alfa::Mt7921RadioState::radioReady);
  assert(control.handle(99, {}, {}) ==
         std::make_error_code(std::errc::function_not_supported));
  return 0;
}
