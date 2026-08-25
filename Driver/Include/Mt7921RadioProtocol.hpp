#pragma once

#include "Mt7921FirmwareProtocol.hpp"
#include "RadioTypes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>
#include <vector>

namespace alfa {

struct Mt7921RadioCommand {
  Mt7921RuntimeCommand command;
  std::vector<std::byte> payload;
  bool expectsResponse{false};
};

struct Mt7921AntennaConfiguration {
  std::uint8_t txMask{0x03};
  std::uint8_t rxMask{0x03};
};

enum class Mt7921ChannelOperation : std::uint8_t {
  initializeRxPath,
  switchChannel,
};

class Mt7921RadioProtocol {
public:
  static constexpr std::uint16_t kWtblSize = 20;
  static constexpr std::uint16_t kBroadcastWcid = kWtblSize - 1;

  static bool isValid20MHzChannel(Channel channel) noexcept;
  static bool isValidUnicastMacAddress(MacAddress address) noexcept;

  static Mt7921RadioCommand eepromCalibration();
  static Mt7921RadioCommand macEnable(bool enable);
  static Mt7921RadioCommand rtsThreshold();

  static std::error_code channelDomain(std::array<char, 2> countryCode,
                                       std::span<const Channel> allowedChannels,
                                       Mt7921RadioCommand &output);
  static std::error_code channelInfo(Channel channel,
                                     Mt7921AntennaConfiguration antennas,
                                     Mt7921ChannelOperation operation,
                                     Mt7921RadioCommand &output);
  static std::error_code channelDefinitionInfo(
      StationChannelDefinition channel, Mt7921AntennaConfiguration antennas,
      Mt7921ChannelOperation operation, Mt7921RadioCommand &output);

  static Mt7921RadioCommand exitPowerManagement();
  static Mt7921RadioCommand setPowerSaveAwake();
  static Mt7921RadioCommand setDeepSleep(bool enable);

  static Mt7921RadioCommand deviceInfo(MacAddress address, bool active);
  static Mt7921RadioCommand bssBasicAndQos(RadioBand band, bool active);
  static std::error_code bssRadioLink(Channel channel,
                                      Mt7921AntennaConfiguration antennas,
                                      Mt7921RadioCommand &output);
  static std::error_code
  bssRadioLinkDefinition(StationChannelDefinition channel,
                         Mt7921AntennaConfiguration antennas,
                         Mt7921RadioCommand &output);
  static Mt7921RadioCommand bssHeCapabilities();
  static Mt7921RadioCommand bssBasicRates();
  static Mt7921RadioCommand edca();

  static Mt7921RadioCommand snifferEnable(bool enable);
  static std::error_code snifferChannel(Channel channel,
                                        Mt7921RadioCommand &output);
  static std::error_code
  snifferChannelDefinition(StationChannelDefinition channel,
                           Mt7921RadioCommand &output);
  static Mt7921RadioCommand openReceiveFilter();
  static Mt7921RadioCommand stationReceiveFilter();
  static Mt7921RadioCommand disableBeaconFilter();
  static Mt7921RadioCommand abortBssFiltering();

private:
  static std::uint8_t bandIndex(RadioBand band) noexcept;
  static std::uint8_t streamCount(std::uint8_t antennaMask) noexcept;
};

} // namespace alfa
