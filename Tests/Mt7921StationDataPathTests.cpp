#include "Mt7921StationDataPath.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <span>
#include <system_error>
#include <thread>
#include <vector>

namespace {

constexpr alfa::MacAddress kStation{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};
constexpr alfa::MacAddress kBssid{{0x10, 0x20, 0x30, 0x40, 0x50, 0x60}};
constexpr alfa::MacAddress kPeer{{0x20, 0x30, 0x40, 0x50, 0x60, 0x70}};
constexpr std::array<std::byte, 8> kZeroReceiveSequenceCounter{};

class WirelessSink final : public alfa::Mt7921DataPacketSink {
public:
  std::error_code send(alfa::Mt7921TxQueue queue,
                       std::span<const std::byte> packet) override {
    queues.push_back(queue);
    packets.emplace_back(packet.begin(), packet.end());
    return error;
  }

  std::error_code sendControl(alfa::Mt7921TxQueue queue,
                              std::span<const std::byte> packet) override {
    ++controlSends;
    return send(queue, packet);
  }

  void resetConnection() noexcept override { ++connectionResets; }

  std::vector<alfa::Mt7921TxQueue> queues;
  std::vector<std::vector<std::byte>> packets;
  std::size_t controlSends{};
  std::size_t connectionResets{};
  std::error_code error;
};

class EthernetSink final : public alfa::StationEthernetFrameSink {
public:
  std::error_code
  receiveStationEthernetFrame(std::span<const std::byte> frame) override {
    frames.emplace_back(frame.begin(), frame.end());
    return error;
  }

  std::vector<std::vector<std::byte>> frames;
  std::error_code error;
};

class BlockingWirelessSink final : public alfa::Mt7921DataPacketSink {
public:
  std::error_code send(alfa::Mt7921TxQueue,
                       std::span<const std::byte>) override {
    entered.store(true, std::memory_order_release);
    while (!released.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
    return {};
  }

  std::atomic<bool> entered{false};
  std::atomic<bool> released{false};
};

std::vector<std::byte> ethernet(std::uint16_t etherType) {
  std::vector<std::byte> frame(42);
  std::transform(
      kPeer.bytes.begin(), kPeer.bytes.end(), frame.begin(),
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  std::transform(
      kStation.bytes.begin(), kStation.bytes.end(), frame.begin() + 6,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  frame[12] = static_cast<std::byte>(etherType >> 8U);
  frame[13] = static_cast<std::byte>(etherType);
  for (std::size_t index = 14; index < frame.size(); ++index) {
    frame[index] = static_cast<std::byte>(index);
  }
  return frame;
}

std::vector<std::byte> downlinkEapol(bool protectedFrame = false) {
  constexpr std::size_t qosHeaderSize = 26;
  constexpr std::array<std::byte, 8> llcSnap{
      std::byte{0xaa}, std::byte{0xaa}, std::byte{0x03}, std::byte{0x00},
      std::byte{0x00}, std::byte{0x00}, std::byte{0x88}, std::byte{0x8e},
  };
  std::vector<std::byte> frame(qosHeaderSize + llcSnap.size() + 8);
  frame[0] = std::byte{0x88};
  frame[1] = protectedFrame ? std::byte{0x42} : std::byte{0x02};
  std::transform(
      kStation.bytes.begin(), kStation.bytes.end(), frame.begin() + 4,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  std::transform(
      kBssid.bytes.begin(), kBssid.bytes.end(), frame.begin() + 10,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  std::transform(
      kBssid.bytes.begin(), kBssid.bytes.end(), frame.begin() + 16,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  std::copy(llcSnap.begin(), llcSnap.end(), frame.begin() + qosHeaderSize);
  return frame;
}

std::vector<std::byte> downlinkAmsduSegment(std::uint16_t sequenceNumber) {
  constexpr std::size_t qosHeaderSize = 26;
  constexpr std::array<std::byte, 6> llcSnap{
      std::byte{0xaa}, std::byte{0xaa}, std::byte{0x03},
      std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
  };
  auto ethernetFrame = ethernet(0x0800);
  std::transform(
      kStation.bytes.begin(), kStation.bytes.end(), ethernetFrame.begin(),
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  std::transform(
      kPeer.bytes.begin(), kPeer.bytes.end(), ethernetFrame.begin() + 6,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });

  std::vector<std::byte> frame(qosHeaderSize + 2, std::byte{0});
  frame[0] = std::byte{0x88};
  frame[1] = std::byte{0x42};
  std::transform(
      kStation.bytes.begin(), kStation.bytes.end(), frame.begin() + 4,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  std::transform(
      kBssid.bytes.begin(), kBssid.bytes.end(), frame.begin() + 10,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  std::transform(
      kBssid.bytes.begin(), kBssid.bytes.end(), frame.begin() + 16,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  const std::uint16_t sequenceControl = sequenceNumber << 4U;
  frame[22] = static_cast<std::byte>(sequenceControl);
  frame[23] = static_cast<std::byte>(sequenceControl >> 8U);
  frame[24] = std::byte{0x85};

  frame.insert(frame.end(), ethernetFrame.begin(), ethernetFrame.begin() + 12);
  const std::size_t msduLength = ethernetFrame.size() - 14 + 8;
  frame.push_back(static_cast<std::byte>(msduLength >> 8U));
  frame.push_back(static_cast<std::byte>(msduLength));
  frame.insert(frame.end(), llcSnap.begin(), llcSnap.end());
  frame.push_back(ethernetFrame[12]);
  frame.push_back(ethernetFrame[13]);
  frame.insert(frame.end(), ethernetFrame.begin() + 14, ethernetFrame.end());
  return frame;
}

void setSequenceAndTid(std::vector<std::byte> &frame,
                       std::uint16_t sequenceNumber,
                       std::uint8_t trafficIdentifier) {
  const std::uint16_t sequenceControl = sequenceNumber << 4U;
  frame[22] = static_cast<std::byte>(sequenceControl);
  frame[23] = static_cast<std::byte>(sequenceControl >> 8U);
  frame[24] = static_cast<std::byte>(
      (std::to_integer<std::uint8_t>(frame[24]) & 0xf0U) | trafficIdentifier);
}

alfa::Mt7921RxFrameView protectedView(std::vector<std::byte> &frame,
                                      std::uint64_t packetNumber,
                                      std::uint32_t timestampMicroseconds,
                                      std::uint16_t peerWcid) {
  return {
      .bytes = frame,
      .channel = {36, alfa::RadioBand::band5GHz},
      .timestampMicroseconds = timestampMicroseconds,
      .wirelessClientIndex = peerWcid,
      .cipherMode = alfa::Mt7921UsbRxParser::kAesCcmpCipherMode,
      .keyIndex = 0,
      .packetNumber = packetNumber,
      .ampdu = true,
      .securityProcessed = true,
      .hardwareDecrypted = true,
  };
}

std::vector<std::byte> receiveBlockAckRequest(std::uint8_t trafficIdentifier,
                                              std::uint16_t sequenceNumber) {
  std::vector<std::byte> frame(20, std::byte{0});
  frame[0] = std::byte{0x84};
  std::transform(
      kStation.bytes.begin(), kStation.bytes.end(), frame.begin() + 4,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  std::transform(
      kBssid.bytes.begin(), kBssid.bytes.end(), frame.begin() + 10,
      [](std::uint8_t byte) { return static_cast<std::byte>(byte); });
  const std::uint16_t control =
      static_cast<std::uint16_t>((trafficIdentifier << 12U) | (1U << 2U));
  frame[16] = static_cast<std::byte>(control);
  frame[17] = static_cast<std::byte>(control >> 8U);
  const std::uint16_t sequenceControl = sequenceNumber << 4U;
  frame[18] = static_cast<std::byte>(sequenceControl);
  frame[19] = static_cast<std::byte>(sequenceControl >> 8U);
  return frame;
}

void testReceiveBlockAckReordering(
    const alfa::Mt7921StationDataPathConfiguration &configuration) {
  WirelessSink wirelessSink;
  EthernetSink ethernetSink;
  alfa::Mt7921StationDataPath path{wirelessSink, ethernetSink};
  assert(!path.configure(configuration));
  assert(!path.configureReplayProtection(2, kZeroReceiveSequenceCounter));
  assert(!path.setEncryptionEnabled(true));
  assert(!path.setPortSecured(true));
  assert(path.configureReceiveBlockAck(8, 0, 64, true) ==
         std::errc::invalid_argument);
  assert(path.configureReceiveBlockAck(0, 0, 257, true) ==
         std::errc::invalid_argument);

  assert(!path.configureReceiveBlockAck(0, 10, 64, true));
  auto sequence11 = downlinkEapol(true);
  sequence11[32] = std::byte{0x08};
  sequence11[33] = std::byte{0x00};
  sequence11.back() = std::byte{11};
  setSequenceAndTid(sequence11, 11, 0);
  auto sequence11View =
      protectedView(sequence11, 11, 1'000, configuration.peerWcid);
  assert(!path.receiveWirelessFrame(sequence11View));
  assert(ethernetSink.frames.empty());

  auto sequence10 = sequence11;
  sequence10.back() = std::byte{10};
  setSequenceAndTid(sequence10, 10, 0);
  auto sequence10View =
      protectedView(sequence10, 10, 1'100, configuration.peerWcid);
  assert(!path.receiveWirelessFrame(sequence10View));
  assert(ethernetSink.frames.size() == 2);
  assert(ethernetSink.frames[0].back() == std::byte{10});
  assert(ethernetSink.frames[1].back() == std::byte{11});
  assert(path.receiveWirelessFrame(sequence10View) ==
         std::errc::permission_denied);
  assert(ethernetSink.frames.size() == 2);

  assert(!path.configureReceiveBlockAck(1, 0x0fff, 64, true));
  auto sequence0 = sequence11;
  sequence0.back() = std::byte{0};
  setSequenceAndTid(sequence0, 0, 1);
  auto sequence0View =
      protectedView(sequence0, 21, 2'000, configuration.peerWcid);
  assert(!path.receiveWirelessFrame(sequence0View));
  assert(ethernetSink.frames.size() == 2);

  auto sequence4095 = sequence11;
  sequence4095.back() = std::byte{0xff};
  setSequenceAndTid(sequence4095, 0x0fff, 1);
  auto sequence4095View =
      protectedView(sequence4095, 20, 2'100, configuration.peerWcid);
  assert(!path.receiveWirelessFrame(sequence4095View));
  assert(ethernetSink.frames.size() == 4);
  assert(ethernetSink.frames[2].back() == std::byte{0xff});
  assert(ethernetSink.frames[3].back() == std::byte{0});

  assert(!path.configureReceiveBlockAck(2, 100, 64, true));
  auto sequence101 = sequence11;
  sequence101.back() = std::byte{101};
  setSequenceAndTid(sequence101, 101, 2);
  auto sequence101View =
      protectedView(sequence101, 31, 10'000, configuration.peerWcid);
  assert(!path.receiveWirelessFrame(sequence101View));
  assert(ethernetSink.frames.size() == 4);
  assert(path.nextReceiveReorderDeadlineMicroseconds() == 110'000);
  assert(!path.receiveReorderTimeout(109'999));
  assert(ethernetSink.frames.size() == 4);
  assert(!path.receiveReorderTimeout(110'000));
  assert(ethernetSink.frames.size() == 5);
  assert(ethernetSink.frames[4].back() == std::byte{101});
  assert(!path.nextReceiveReorderDeadlineMicroseconds().has_value());

  auto sequence102 = sequence11;
  sequence102.back() = std::byte{102};
  setSequenceAndTid(sequence102, 102, 2);
  auto sequence102View =
      protectedView(sequence102, 32, 110'001, configuration.peerWcid);
  assert(!path.receiveWirelessFrame(sequence102View));
  assert(ethernetSink.frames.size() == 6);
  assert(ethernetSink.frames[5].back() == std::byte{102});

  assert(!path.configureReceiveBlockAck(3, 200, 64, true));
  auto sequence201 = sequence11;
  sequence201.back() = std::byte{201};
  setSequenceAndTid(sequence201, 201, 3);
  auto sequence201View =
      protectedView(sequence201, 35, 115'000, configuration.peerWcid);
  assert(!path.receiveWirelessFrame(sequence201View));
  assert(ethernetSink.frames.size() == 6);
  auto blockAckRequest = receiveBlockAckRequest(3, 201);
  const alfa::Mt7921RxFrameView blockAckRequestView{
      .bytes = blockAckRequest,
      .channel = configuration.channel,
      .wirelessClientIndex = configuration.peerWcid,
  };
  assert(!path.receiveWirelessFrame(blockAckRequestView));
  assert(ethernetSink.frames.size() == 7);
  assert(ethernetSink.frames[6].back() == std::byte{201});

  assert(!path.configureReceiveBlockAck(4, 50, 64, true));
  auto sequence50 = sequence11;
  sequence50.back() = std::byte{50};
  setSequenceAndTid(sequence50, 50, 4);
  auto sequence50View =
      protectedView(sequence50, 50, 120'000, configuration.peerWcid);
  sequence50View.hardwareDecrypted = false;
  assert(path.receiveWirelessFrame(sequence50View) ==
         std::errc::permission_denied);
  assert(path.statistics().lastReceiveFailure ==
         alfa::Mt7921StationReceiveFailure::protectedFrameNotDecrypted);
  assert(ethernetSink.frames.size() == 7);
  sequence50View.hardwareDecrypted = true;
  assert(!path.receiveWirelessFrame(sequence50View));
  assert(ethernetSink.frames.size() == 8);

  assert(!path.configureReceiveBlockAck(5, 7, 64, true));
  auto amsdu8 = downlinkAmsduSegment(8);
  auto amsdu8View = protectedView(amsdu8, 41, 200'000, configuration.peerWcid);
  amsdu8View.amsdu = true;
  amsdu8View.amsduPosition = alfa::Mt7921RxAmsduPosition::first;
  assert(!path.receiveWirelessFrame(amsdu8View));
  amsdu8View.amsduPosition = alfa::Mt7921RxAmsduPosition::middle;
  assert(!path.receiveWirelessFrame(amsdu8View));
  amsdu8View.amsduPosition = alfa::Mt7921RxAmsduPosition::last;
  assert(!path.receiveWirelessFrame(amsdu8View));
  assert(ethernetSink.frames.size() == 8);

  auto amsdu7 = downlinkAmsduSegment(7);
  auto amsdu7View = protectedView(amsdu7, 40, 201'000, configuration.peerWcid);
  amsdu7View.amsdu = true;
  amsdu7View.amsduPosition = alfa::Mt7921RxAmsduPosition::first;
  assert(!path.receiveWirelessFrame(amsdu7View));
  amsdu7View.amsduPosition = alfa::Mt7921RxAmsduPosition::middle;
  assert(!path.receiveWirelessFrame(amsdu7View));
  amsdu7View.amsduPosition = alfa::Mt7921RxAmsduPosition::last;
  assert(!path.receiveWirelessFrame(amsdu7View));
  assert(ethernetSink.frames.size() == 14);
}

std::uint32_t read32(const std::vector<std::byte> &bytes, std::size_t offset) {
  return std::to_integer<std::uint32_t>(bytes[offset]) |
         (std::to_integer<std::uint32_t>(bytes[offset + 1]) << 8U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 16U) |
         (std::to_integer<std::uint32_t>(bytes[offset + 3]) << 24U);
}

std::uint16_t read16(const std::vector<std::byte> &bytes, std::size_t offset) {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

void testBlockingUsbSendDoesNotHoldDataPathLock(
    const alfa::Mt7921StationDataPathConfiguration &configuration) {
  using namespace std::chrono_literals;

  BlockingWirelessSink wirelessSink;
  EthernetSink ethernetSink;
  alfa::Mt7921StationDataPath path{wirelessSink, ethernetSink};
  assert(!path.configure(configuration));

  auto transmit = std::async(std::launch::async, [&path] {
    return path.transmitEthernetFrame(ethernet(0x888e));
  });
  while (!wirelessSink.entered.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }

  auto cancel = std::async(std::launch::async, [&path] { path.cancel(); });
  assert(cancel.wait_for(250ms) == std::future_status::ready);
  cancel.get();
  wirelessSink.released.store(true, std::memory_order_release);
  assert(!transmit.get());
}

} // namespace

int main() {
  WirelessSink wirelessSink;
  EthernetSink ethernetSink;
  alfa::Mt7921StationDataPath path{wirelessSink, ethernetSink};
  const alfa::Mt7921StationDataPathConfiguration configuration{
      .target =
          {
              .stationAddress = kStation,
              .bssid = kBssid,
          },
      .channel = {6, alfa::RadioBand::band2GHz},
      .peerWcid = 13,
      .qosEnabled = true,
  };

  auto invalidConfiguration = configuration;
  invalidConfiguration.peerWcid = 0;
  assert(path.configure(invalidConfiguration) == std::errc::invalid_argument);
  assert(!path.configure(configuration));
  assert(path.transmitEthernetFrame(ethernet(0x0800)) ==
         std::errc::permission_denied);
  assert(!path.transmitEthernetFrame(ethernet(0x888e)));
  assert(wirelessSink.packets.size() == 1);
  assert(wirelessSink.controlSends == 1);
  constexpr std::size_t txwi = 4;
  assert((read32(wirelessSink.packets[0], txwi + 4) & 0x03ffU) == 13);
  assert((read32(wirelessSink.packets[0], txwi + 8) & (1U << 31U)) != 0);
  assert((read32(wirelessSink.packets[0], txwi + 12) & (1U << 28U)) != 0);
  assert((read32(wirelessSink.packets[0], txwi + 12) & (1U << 1U)) == 0);
  assert((read32(wirelessSink.packets[0], txwi + 12) & (1U << 31U)) == 0);
  assert((read32(wirelessSink.packets[0], txwi + 20) & 0x7fU) == 3);
  assert((read32(wirelessSink.packets[0], txwi + 20) & (1U << 10U)) != 0);

  assert(path.setPortSecured(true) == std::errc::operation_not_permitted);
  assert(!path.configureReplayProtection(2, kZeroReceiveSequenceCounter));
  assert(!path.setEncryptionEnabled(true));
  assert(!path.setPortSecured(true));
  assert(!path.transmitEthernetFrame(ethernet(0x0800)));
  assert(wirelessSink.packets.size() == 2);
  assert(wirelessSink.controlSends == 1);
  assert((read32(wirelessSink.packets[1], txwi + 8) & (1U << 31U)) == 0);
  assert((read32(wirelessSink.packets[1], txwi + 12) & (1U << 28U)) != 0);
  assert((read32(wirelessSink.packets[1], txwi + 12) & (1U << 1U)) != 0);
  assert((read32(wirelessSink.packets[1], txwi + 12) & (1U << 31U)) == 0);
  assert((read32(wirelessSink.packets[1], txwi + 20) & 0x7fU) == 1);
  assert((read32(wirelessSink.packets[1], txwi + 20) & (1U << 10U)) == 0);
  assert(((read32(wirelessSink.packets[1], txwi) >> 25U) & 0x7fU) == 1);
  assert(read32(wirelessSink.packets[1], txwi + 24) == 0);
  assert(((read32(wirelessSink.packets[1], txwi + 12) >> 11U) & 0x1fU) == 15);

  for (std::size_t index = 1; index < 64; ++index) {
    assert(!path.transmitEthernetFrame(ethernet(0x0800)));
  }
  assert(wirelessSink.packets.size() == 65);
  assert((read32(wirelessSink.packets.back(), txwi + 20) & 0x7fU) == 4);
  assert((read32(wirelessSink.packets.back(), txwi + 20) & (1U << 10U)) != 0);

  const auto statistics = path.statistics();
  assert(statistics.transmittedEthernetFrames == 65);
  assert(statistics.rejectedTransmitFrames == 1);

  while (wirelessSink.packets.size() < 4'097) {
    assert(!path.transmitEthernetFrame(ethernet(0x0800)));
  }
  for (std::size_t index = 1; index < wirelessSink.packets.size(); ++index) {
    assert((read32(wirelessSink.packets[index], txwi + 12) & (1U << 28U)) != 0);
    assert((read32(wirelessSink.packets[index], txwi + 12) & (1U << 31U)) == 0);
  }
  constexpr std::size_t wirelessHeader =
      alfa::Mt7921TxwiEncoder::kSdioHeaderSize +
      alfa::Mt7921TxwiEncoder::kTxwiSize;
  assert((read16(wirelessSink.packets.back(), wirelessHeader + 22) >> 4U) == 0);
  assert((read32(wirelessSink.packets.back(), txwi + 20) & 0x7fU) == 67);
  assert((read32(wirelessSink.packets.back(), txwi + 20) & (1U << 10U)) != 0);
  const auto wrappedStatistics = path.statistics();
  assert(wrappedStatistics.transmittedEthernetFrames == 4'097);
  assert(wrappedStatistics.rejectedTransmitFrames == 1);

  path.cancel();
  assert(wirelessSink.connectionResets == 1);
  assert(path.transmitEthernetFrame(ethernet(0x888e)) ==
         std::errc::not_connected);
  path.beginShutdown();
  assert(path.configure(configuration) == std::errc::operation_canceled);

  WirelessSink fiveGHzWirelessSink;
  EthernetSink fiveGHzEthernetSink;
  alfa::Mt7921StationDataPath fiveGHzPath{fiveGHzWirelessSink,
                                          fiveGHzEthernetSink};
  auto fiveGHzConfiguration = configuration;
  fiveGHzConfiguration.channel = {149, alfa::RadioBand::band5GHz};
  assert(!fiveGHzPath.configure(fiveGHzConfiguration));
  assert(!fiveGHzPath.transmitEthernetFrame(ethernet(0x888e)));
  assert(fiveGHzWirelessSink.packets.size() == 1);
  assert(((read32(fiveGHzWirelessSink.packets[0], txwi + 24) >> 16U) &
          0xffffU) == 0x004b);

  WirelessSink invalidWirelessSink;
  EthernetSink invalidEthernetSink;
  alfa::Mt7921StationDataPath invalidPath{invalidWirelessSink,
                                          invalidEthernetSink};
  fiveGHzConfiguration.channel = {35, alfa::RadioBand::band5GHz};
  assert(invalidPath.configure(fiveGHzConfiguration) ==
         std::errc::invalid_argument);

  WirelessSink blockAckWirelessSink;
  EthernetSink blockAckEthernetSink;
  alfa::Mt7921StationDataPath blockAckPath{blockAckWirelessSink,
                                           blockAckEthernetSink};
  assert(!blockAckPath.configure(configuration));
  assert(
      !blockAckPath.configureReplayProtection(2, kZeroReceiveSequenceCounter));
  assert(!blockAckPath.setEncryptionEnabled(true));
  assert(!blockAckPath.setPortSecured(true));
  assert(!blockAckPath.setTransmitBlockAckEnabled(true, true));
  assert(!blockAckPath.transmitEthernetFrame(ethernet(0x0800)));
  assert((read32(blockAckWirelessSink.packets[0], txwi + 12) & (1U << 28U)) ==
         0);
  assert((read32(blockAckWirelessSink.packets[0], txwi + 28) & (1U << 10U)) !=
         0);

  auto broadcast = ethernet(0x0800);
  std::fill_n(broadcast.begin(), 6, std::byte{0xff});
  assert(!blockAckPath.transmitEthernetFrame(broadcast));
  const auto &broadcastPacket = blockAckWirelessSink.packets[1];
  assert((read32(broadcastPacket, txwi + 8) & (1U << 10U)) == 0);
  assert((read32(broadcastPacket, txwi + 8) & (1U << 31U)) == 0);
  assert((read32(broadcastPacket, txwi + 12) & 1U) == 0);
  assert((read32(broadcastPacket, txwi + 12) & (1U << 28U)) == 0);

  assert(!blockAckPath.setTransmitBlockAckEnabled(false, false));
  assert(!blockAckPath.transmitEthernetFrame(ethernet(0x0800)));
  assert((read32(blockAckWirelessSink.packets[2], txwi + 12) & (1U << 28U)) !=
         0);

  WirelessSink receiveWirelessSink;
  EthernetSink receiveEthernetSink;
  EthernetSink eapolSink;
  alfa::Mt7921StationDataPath receivePath{receiveWirelessSink,
                                          receiveEthernetSink};
  receivePath.attachEapolSink(&eapolSink);
  assert(!receivePath.configure(configuration));
  auto eapol = downlinkEapol();
  alfa::Mt7921RxFrameView eapolView{
      .bytes = eapol,
      .channel = configuration.channel,
      .cipherError = true,
  };
  assert(!receivePath.receiveWirelessFrame(eapolView));
  assert(eapolSink.frames.size() == 1);
  assert(eapolSink.frames[0][12] == std::byte{0x88});
  assert(eapolSink.frames[0][13] == std::byte{0x8e});
  auto receiveStatistics = receivePath.statistics();
  assert(receiveStatistics.lastReceiveFailure ==
         alfa::Mt7921StationReceiveFailure::none);
  assert(receiveStatistics.lastReceiveWasCandidate);

  auto protectedEapol = downlinkEapol(true);
  eapolView.bytes = protectedEapol;
  assert(receivePath.receiveWirelessFrame(eapolView) ==
         std::errc::permission_denied);
  assert(eapolSink.frames.size() == 1);
  receiveStatistics = receivePath.statistics();
  assert(receiveStatistics.lastReceiveFailure ==
         alfa::Mt7921StationReceiveFailure::protectedFrameNotDecrypted);
  assert(receiveStatistics.lastReceiveWasCandidate);

  eapolView.bytes = eapol;
  eapolView.integrityError = true;
  assert(receivePath.receiveWirelessFrame(eapolView) == std::errc::bad_message);
  assert(eapolSink.frames.size() == 1);
  receiveStatistics = receivePath.statistics();
  assert(receiveStatistics.lastReceiveFailure ==
         alfa::Mt7921StationReceiveFailure::integrityError);
  assert(receiveStatistics.lastReceiveWasCandidate);

  auto unprotectedData = downlinkEapol();
  constexpr std::size_t kEtherTypeOffset = 26 + 6;
  unprotectedData[kEtherTypeOffset] = std::byte{0x08};
  unprotectedData[kEtherTypeOffset + 1] = std::byte{0x00};
  eapolView = {
      .bytes = unprotectedData,
      .channel = configuration.channel,
  };
  assert(
      !receivePath.configureReplayProtection(2, kZeroReceiveSequenceCounter));
  assert(!receivePath.setEncryptionEnabled(true));
  assert(!receivePath.setPortSecured(true));
  assert(receivePath.receiveWirelessFrame(eapolView) ==
         std::errc::permission_denied);
  assert(receiveEthernetSink.frames.empty());

  auto protectedData = unprotectedData;
  protectedData[1] = std::byte{0x42};
  eapolView.bytes = protectedData;
  eapolView.cipherMode = alfa::Mt7921UsbRxParser::kAesCcmpCipherMode;
  eapolView.keyIndex = 0;
  eapolView.packetNumber = 1;
  eapolView.securityProcessed = true;
  eapolView.hardwareDecrypted = true;
  assert(!receivePath.receiveWirelessFrame(eapolView));
  assert(receiveEthernetSink.frames.size() == 1);

  assert(receivePath.receiveWirelessFrame(eapolView) ==
         std::errc::permission_denied);
  receiveStatistics = receivePath.statistics();
  assert(receiveStatistics.lastReceiveFailure ==
         alfa::Mt7921StationReceiveFailure::replayedFrame);
  assert(receiveEthernetSink.frames.size() == 1);

  eapolView.packetNumber = 2;
  assert(!receivePath.receiveWirelessFrame(eapolView));
  assert(receiveEthernetSink.frames.size() == 2);

  auto protectedGroupData = protectedData;
  std::fill_n(protectedGroupData.begin() + 4, 6, std::byte{0xff});
  eapolView.bytes = protectedGroupData;
  eapolView.keyIndex = 2;
  eapolView.packetNumber = 0;
  assert(receivePath.receiveWirelessFrame(eapolView) ==
         std::errc::permission_denied);
  receiveStatistics = receivePath.statistics();
  assert(receiveStatistics.lastReceiveFailure ==
         alfa::Mt7921StationReceiveFailure::replayedFrame);

  eapolView.packetNumber = 1;
  assert(!receivePath.receiveWirelessFrame(eapolView));
  assert(receiveEthernetSink.frames.size() == 3);

  auto amsduSegment = downlinkAmsduSegment(7);
  eapolView.bytes = amsduSegment;
  eapolView.keyIndex = 0;
  eapolView.packetNumber = 3;
  eapolView.amsdu = true;
  eapolView.amsduPosition = alfa::Mt7921RxAmsduPosition::first;
  assert(!receivePath.receiveWirelessFrame(eapolView));
  assert(receiveEthernetSink.frames.size() == 4);

  eapolView.amsduPosition = alfa::Mt7921RxAmsduPosition::middle;
  assert(!receivePath.receiveWirelessFrame(eapolView));
  assert(receiveEthernetSink.frames.size() == 5);

  eapolView.amsduPosition = alfa::Mt7921RxAmsduPosition::last;
  assert(!receivePath.receiveWirelessFrame(eapolView));
  assert(receiveEthernetSink.frames.size() == 6);
  assert(receivePath.receiveWirelessFrame(eapolView) ==
         std::errc::permission_denied);
  receiveStatistics = receivePath.statistics();
  assert(receiveStatistics.lastReceiveFailure ==
         alfa::Mt7921StationReceiveFailure::aggregatedFrame);

  testReceiveBlockAckReordering(configuration);
  testBlockingUsbSendDoesNotHoldDataPathLock(configuration);
}
