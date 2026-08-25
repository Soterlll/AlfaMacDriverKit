#include "Mt7921TxwiEncoder.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

std::uint32_t read32(const std::vector<std::byte> &bytes, std::size_t offset) {
  return std::to_integer<std::uint32_t>(bytes[offset]) |
         (std::to_integer<std::uint32_t>(bytes[offset + 1]) << 8U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 16U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 3]) << 24U);
}

std::vector<std::byte> managementFrame(bool multicast = false) {
  std::vector<std::byte> frame(24);
  frame[0] = std::byte{0x40};
  frame[4] = multicast ? std::byte{0xff} : std::byte{0x02};
  frame[22] = std::byte{0x30};
  frame[23] = std::byte{0x12};
  return frame;
}

std::vector<std::byte> blockAckAction(std::uint8_t action) {
  auto frame = managementFrame();
  frame.resize(29);
  frame[0] = std::byte{0xd0};
  frame[24] = std::byte{3};
  frame[25] = static_cast<std::byte>(action);
  return frame;
}

} // namespace

int main() {
  alfa::Mt7921InjectionOptions options;
  options.channel = {1, alfa::RadioBand::band2GHz};
  options.rate = {alfa::Mt7921TxPhyMode::cck, 0, 1};
  options.packetIdentifier = 7;

  const auto frame = managementFrame();
  const auto encoded = alfa::Mt7921TxwiEncoder::encode(frame, options);
  assert(encoded);
  assert(encoded.queue == alfa::Mt7921TxQueue::bestEffort);
  assert(encoded.usbPacket.size() == 96);
  assert(read32(encoded.usbPacket, 0) == 88);

  const std::size_t txwi = 4;
  assert(read32(encoded.usbPacket, txwi) ==
         (88U | (1U << 23U) | (0x10U << 25U)));
  assert(read32(encoded.usbPacket, txwi + 4) ==
         ((1U << 31U) | (2U << 16U) | (12U << 11U) | 0U));
  assert((read32(encoded.usbPacket, txwi + 8) & 0x0fU) == 4);
  assert((read32(encoded.usbPacket, txwi + 8) & (1U << 31U)) != 0);
  assert((read32(encoded.usbPacket, txwi + 12) & 1U) != 0);
  assert((read32(encoded.usbPacket, txwi + 12) & (1U << 28U)) != 0);
  assert((read32(encoded.usbPacket, txwi + 12) & (1U << 31U)) != 0);
  assert(((read32(encoded.usbPacket, txwi + 12) >> 16U) & 0x0fffU) == 0x123U);
  assert(read32(encoded.usbPacket, txwi + 20) == (7U | (1U << 10U)));
  assert(read32(encoded.usbPacket, txwi + 24) == (1U << 2U));
  assert(encoded.usbPacket[68] == frame[0]);

  const auto addBlockAckRequest =
      alfa::Mt7921TxwiEncoder::encode(blockAckAction(0), options);
  assert(addBlockAckRequest);
  assert((read32(addBlockAckRequest.usbPacket, txwi + 20) & (1U << 14U)) != 0);
  const auto addBlockAckResponse =
      alfa::Mt7921TxwiEncoder::encode(blockAckAction(1), options);
  assert(addBlockAckResponse);
  assert((read32(addBlockAckResponse.usbPacket, txwi + 20) & (1U << 14U)) == 0);
  auto truncatedAddBlockAckRequest = blockAckAction(0);
  truncatedAddBlockAckRequest.resize(28);
  const auto truncatedAddBlockAck =
      alfa::Mt7921TxwiEncoder::encode(truncatedAddBlockAckRequest, options);
  assert(truncatedAddBlockAck);
  assert((read32(truncatedAddBlockAck.usbPacket, txwi + 20) & (1U << 14U)) ==
         0);

  options.requestAcknowledgement = true;
  options.retryLimit = 15;
  const auto acknowledged = alfa::Mt7921TxwiEncoder::encode(frame, options);
  assert(acknowledged);
  assert((read32(acknowledged.usbPacket, txwi + 12) & 1U) == 0);
  assert((read32(acknowledged.usbPacket, txwi + 12) & (1U << 28U)) != 0);
  assert(((read32(acknowledged.usbPacket, txwi + 12) >> 11U) & 0x1fU) == 15);

  options.fixedRate = false;
  options.requestTxStatus = false;
  const auto rateControlled = alfa::Mt7921TxwiEncoder::encode(frame, options);
  assert(rateControlled);
  assert((read32(rateControlled.usbPacket, txwi + 8) & (1U << 13U)) == 0);
  assert((read32(rateControlled.usbPacket, txwi + 8) & (1U << 31U)) == 0);
  assert((read32(rateControlled.usbPacket, txwi + 12) & (1U << 28U)) == 0);
  assert((read32(rateControlled.usbPacket, txwi + 20) & 0x7fU) == 7);
  assert((read32(rateControlled.usbPacket, txwi + 20) & (1U << 10U)) == 0);
  assert(read32(rateControlled.usbPacket, txwi + 24) == 0);
  options.disableBlockAcknowledgement = true;
  const auto unaggregated = alfa::Mt7921TxwiEncoder::encode(frame, options);
  assert(unaggregated);
  assert((read32(unaggregated.usbPacket, txwi + 12) & (1U << 28U)) != 0);
  options.disableBlockAcknowledgement = false;
  options.fixedRate = true;
  options.requestTxStatus = true;

  assert(
      alfa::Mt7921TxwiEncoder::encode(managementFrame(true), options).error ==
      alfa::Mt7921TxEncodeError::acknowledgementForMulticast);

  options.requestAcknowledgement = false;
  options.channel = {36, alfa::RadioBand::band5GHz};
  assert(alfa::Mt7921TxwiEncoder::encode(frame, options).error ==
         alfa::Mt7921TxEncodeError::invalidChannelForRate);

  options.rate = {alfa::Mt7921TxPhyMode::ofdm, 11, 1};
  const auto ofdm = alfa::Mt7921TxwiEncoder::encode(frame, options);
  assert(ofdm);
  assert(((read32(ofdm.usbPacket, txwi + 24) >> 16U) & 0x3fffU) ==
         ((1U << 6U) | 11U));

  options.rate = {alfa::Mt7921TxPhyMode::heSu, 3, 2};
  options.bandwidth = alfa::Mt7921TxBandwidth::mhz80;
  options.guardInterval = alfa::Mt7921TxGuardInterval::ns1600;
  options.heLtf = 2;
  options.ldpc = true;
  options.stbc = true;
  const auto he = alfa::Mt7921TxwiEncoder::encode(frame, options);
  assert(he);
  assert((read32(he.usbPacket, txwi + 24) & (1U << 11U)) != 0);
  assert((read32(he.usbPacket, txwi + 24) & (1U << 29U)) != 0);
  assert((read32(he.usbPacket, txwi + 24) & 0x03U) == 2U);
  assert(((read32(he.usbPacket, txwi + 24) >> 12U) & 0x03U) == 2U);
  assert(read32(he.usbPacket, txwi + 28) == 0);

  auto qos = std::vector<std::byte>(26);
  qos[0] = std::byte{0x88};
  qos[4] = std::byte{0x02};
  qos[24] = std::byte{6};
  const auto voice = alfa::Mt7921TxwiEncoder::encode(qos, options);
  assert(voice);
  assert(voice.queue == alfa::Mt7921TxQueue::voice);
  assert(((read32(voice.usbPacket, txwi) >> 25U) & 0x7fU) == 3);
  assert(((read32(voice.usbPacket, txwi + 4) >> 20U) & 0x07U) == 6);

  qos[24] = std::byte{1};
  const auto background = alfa::Mt7921TxwiEncoder::encode(qos, options);
  assert(background);
  assert(background.queue == alfa::Mt7921TxQueue::background);
  assert(((read32(background.usbPacket, txwi) >> 25U) & 0x7fU) == 0);

  qos[24] = std::byte{0};
  const auto bestEffort = alfa::Mt7921TxwiEncoder::encode(qos, options);
  assert(bestEffort);
  assert(bestEffort.queue == alfa::Mt7921TxQueue::bestEffort);
  assert(((read32(bestEffort.usbPacket, txwi) >> 25U) & 0x7fU) == 1);

  auto amsduOptions = options;
  amsduOptions.fixedRate = false;
  amsduOptions.requestTxStatus = false;
  amsduOptions.hardwareAmsdu = true;
  const auto hardwareAmsdu = alfa::Mt7921TxwiEncoder::encode(qos, amsduOptions);
  assert(hardwareAmsdu);
  assert((read32(hardwareAmsdu.usbPacket, txwi + 28) & (1U << 10U)) != 0);
  amsduOptions.requestTxStatus = true;
  amsduOptions.packetIdentifier = 3;
  const auto statusWithoutAmsdu =
      alfa::Mt7921TxwiEncoder::encode(qos, amsduOptions);
  assert(statusWithoutAmsdu);
  assert((read32(statusWithoutAmsdu.usbPacket, txwi + 28) & (1U << 10U)) == 0);
  amsduOptions.requestTxStatus = false;
  amsduOptions.fixedRate = true;
  const auto fixedRateWithoutAmsdu =
      alfa::Mt7921TxwiEncoder::encode(qos, amsduOptions);
  assert(fixedRateWithoutAmsdu);
  assert((read32(fixedRateWithoutAmsdu.usbPacket, txwi + 28) & (1U << 10U)) ==
         0);

  options.protectExchange = true;
  options.dynamicBandwidth = true;
  const auto protectedFrame = alfa::Mt7921TxwiEncoder::encode(frame, options);
  assert(protectedFrame);
  assert((read32(protectedFrame.usbPacket, txwi + 8) & (1U << 9U)) != 0);
  assert((read32(protectedFrame.usbPacket, txwi + 24) & (1U << 3U)) != 0);

  options.wirelessClientIndex = 543;
  options.hardwareEncryption = true;
  const auto encrypted = alfa::Mt7921TxwiEncoder::encode(frame, options);
  assert(encrypted);
  assert((read32(encrypted.usbPacket, txwi + 4) & 0x03ffU) == 543);
  assert((read32(encrypted.usbPacket, txwi + 12) & (1U << 1U)) != 0);
  options.wirelessClientIndex = 1024;
  assert(alfa::Mt7921TxwiEncoder::encode(frame, options).error ==
         alfa::Mt7921TxEncodeError::invalidWirelessClientIndex);
  options.wirelessClientIndex = 543;

  options.guardInterval = alfa::Mt7921TxGuardInterval::ns400;
  assert(alfa::Mt7921TxwiEncoder::encode(frame, options).error ==
         alfa::Mt7921TxEncodeError::invalidGuardInterval);
  options.guardInterval = alfa::Mt7921TxGuardInterval::ns800;
  options.packetIdentifier = 1;
  assert(alfa::Mt7921TxwiEncoder::encode(frame, options).error ==
         alfa::Mt7921TxEncodeError::invalidPacketIdentifier);
  options.packetIdentifier = 0;
  assert(alfa::Mt7921TxwiEncoder::encode(frame, options).error ==
         alfa::Mt7921TxEncodeError::invalidPacketIdentifier);

  const std::vector<std::byte> shortFrame(1);
  assert(alfa::Mt7921TxwiEncoder::encode(shortFrame, options).error ==
         alfa::Mt7921TxEncodeError::frameTooShort);
  return 0;
}
