#pragma once

#include "Mt7921UsbRxParser.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace alfa {

enum class PassiveScanParseDisposition : std::uint8_t {
  complete,
  ignored,
  malformed,
};

enum class WifiSecurity : std::uint8_t {
  open,
  wep,
  wpaPersonal,
  wpaEnterprise,
  wpa2Personal,
  wpa2Enterprise,
  wpa3Personal,
  wpa3Enterprise,
  owe,
  mixed,
  unknown,
};

enum class WifiSecurityCapability : std::uint16_t {
  privacy = 1U << 0U,
  wpaPersonal = 1U << 1U,
  wpaEnterprise = 1U << 2U,
  rsnPersonal = 1U << 3U,
  rsnEnterprise = 1U << 4U,
  sae = 1U << 5U,
  suiteB = 1U << 6U,
  owe = 1U << 7U,
};

inline constexpr bool
supportsWpa2Personal(WifiSecurity security,
                     std::uint16_t securityCapabilities) noexcept {
  const auto rsnPersonal =
      static_cast<std::uint16_t>(WifiSecurityCapability::rsnPersonal);
  return security == WifiSecurity::wpa2Personal ||
         (security == WifiSecurity::mixed &&
          (securityCapabilities & rsnPersonal) != 0);
}

struct PassiveScanNetwork {
  static constexpr std::size_t kMaximumSupportedRates = 8;
  static constexpr std::size_t kMaximumExtendedSupportedRates = 16;
  static constexpr std::size_t kMaximumRsnInformationSize = 64;

  std::array<std::byte, 32> ssid{};
  std::uint8_t ssidLength{0};
  std::array<std::uint8_t, kMaximumSupportedRates> supportedRates{};
  std::uint8_t supportedRateCount{};
  std::array<std::uint8_t, kMaximumExtendedSupportedRates>
      extendedSupportedRates{};
  std::uint8_t extendedSupportedRateCount{};
  std::array<std::byte, kMaximumRsnInformationSize> rsnInformation{};
  std::uint8_t rsnInformationLength{};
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
  MacAddress bssid;
  Channel channel{0, RadioBand::band2GHz};
  StationChannelDefinition channelDefinition{
      {0, RadioBand::band2GHz}, 0, ChannelWidth::mhz20};
  std::int8_t signalDbm{std::numeric_limits<std::int8_t>::min()};
  std::uint16_t beaconIntervalTimeUnits{0};
  std::uint16_t capabilityInformation{0};
  std::uint16_t securityCapabilities{0};
  WifiSecurity security{WifiSecurity::unknown};
  std::uint8_t dtimPeriod{};
  bool qosEnabled{};
  bool htSupported{};
  bool vhtSupported{};
  bool heCapabilitiesPresent{};
  bool heOperationPresent{};
  bool heBssColorEnabled{};
  bool heSupported{};
  bool associationMetadataComplete{};
  bool probeResponse{false};

  std::span<const std::byte> ssidBytes() const noexcept {
    return std::span<const std::byte>(ssid.data(), ssidLength);
  }

  std::span<const std::uint8_t> supportedRateBytes() const noexcept {
    return std::span<const std::uint8_t>(supportedRates.data(),
                                         supportedRateCount);
  }

  std::span<const std::uint8_t> extendedSupportedRateBytes() const noexcept {
    return std::span<const std::uint8_t>(extendedSupportedRates.data(),
                                         extendedSupportedRateCount);
  }

  std::span<const std::byte> rsnInformationBytes() const noexcept {
    return std::span<const std::byte>(rsnInformation.data(),
                                      rsnInformationLength);
  }
};

struct PassiveScanParseResult {
  PassiveScanParseDisposition disposition{PassiveScanParseDisposition::ignored};
  PassiveScanNetwork network;
};

class PassiveScanParser {
public:
  static PassiveScanParseResult parse(const Mt7921RxFrameView &frame) noexcept;
};

struct PassiveScanRecord {
  static constexpr std::size_t kSignalSampleWindowSize = 8;

  PassiveScanNetwork network;
  std::uint64_t lastSeenSequence{0};
  std::uint64_t observationCount{0};
  std::int64_t cumulativeSignalSum{0};
  std::uint64_t validSignalSampleCount{0};
  std::array<std::int8_t, kSignalSampleWindowSize> signalSamples{};
  std::uint8_t signalSampleCount{0};
  std::uint8_t nextSignalSample{0};
};

class PassiveScanDatabase {
public:
  static constexpr std::size_t kCapacity = 256;

  void clear() noexcept;
  void observe(const PassiveScanNetwork &network,
               std::uint64_t observationSequence) noexcept;

  std::span<const PassiveScanRecord> records() const noexcept;
  std::size_t size() const noexcept;

private:
  std::array<PassiveScanRecord, kCapacity> records_{};
  std::size_t size_{0};
};

} // namespace alfa
