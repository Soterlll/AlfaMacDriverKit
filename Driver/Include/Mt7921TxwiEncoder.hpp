#pragma once

#include "RadioTypes.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace alfa {

enum class Mt7921TxPhyMode : std::uint8_t {
  cck,
  ofdm,
  ht,
  vht,
  heSu,
  heExtendedSu,
  heTriggerBased,
  heMu,
};

enum class Mt7921TxBandwidth : std::uint8_t {
  mhz20,
  mhz40,
  mhz80,
};

enum class Mt7921TxGuardInterval : std::uint8_t {
  ns400,
  ns800,
  ns1600,
  ns3200,
};

enum class Mt7921TxQueue : std::uint8_t {
  background,
  bestEffort,
  video,
  voice,
};

struct Mt7921TxRate {
  Mt7921TxPhyMode mode{Mt7921TxPhyMode::ofdm};
  std::uint8_t index{11};
  std::uint8_t spatialStreams{1};
};

struct Mt7921InjectionOptions {
  Channel channel{1, RadioBand::band2GHz};
  Mt7921TxRate rate;
  Mt7921TxBandwidth bandwidth{Mt7921TxBandwidth::mhz20};
  Mt7921TxGuardInterval guardInterval{Mt7921TxGuardInterval::ns800};
  std::uint8_t retryLimit{0};
  std::uint8_t packetIdentifier{3};
  std::uint8_t heLtf{0};
  std::uint16_t wirelessClientIndex{};
  bool requestAcknowledgement{false};
  bool requestTxStatus{true};
  bool preserveSequenceNumber{true};
  bool ldpc{false};
  bool stbc{false};
  bool protectExchange{false};
  bool dynamicBandwidth{false};
  bool hardwareEncryption{false};
  bool hardwareAmsdu{false};
  bool fixedRate{true};
  bool disableBlockAcknowledgement{false};
};

enum class Mt7921TxEncodeError : std::uint8_t {
  none,
  frameTooShort,
  frameTooLarge,
  unsupportedFrame,
  invalidHeaderLength,
  invalidRate,
  invalidChannelForRate,
  invalidGuardInterval,
  invalidRetryLimit,
  invalidPacketIdentifier,
  invalidWirelessClientIndex,
  invalidHeLtf,
  acknowledgementForMulticast,
};

struct Mt7921TxEncodeResult {
  Mt7921TxEncodeError error{Mt7921TxEncodeError::none};
  Mt7921TxQueue queue{Mt7921TxQueue::bestEffort};
  std::vector<std::byte> usbPacket;

  explicit operator bool() const noexcept {
    return error == Mt7921TxEncodeError::none;
  }
};

class Mt7921TxwiEncoder {
public:
  static constexpr std::size_t kSdioHeaderSize = 4;
  static constexpr std::size_t kTxwiSize = 64;
  static constexpr std::size_t kUsbTailSize = 4;
  static constexpr std::size_t kMaximumFrameSize = 11'454;

  static Mt7921TxEncodeResult encode(std::span<const std::byte> ieee80211Frame,
                                     const Mt7921InjectionOptions &options);
};

} // namespace alfa
