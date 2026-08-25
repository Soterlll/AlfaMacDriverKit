#include "Mt7921InjectionControl.hpp"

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

void write32(std::span<std::byte> bytes, std::size_t offset,
             std::uint32_t value) {
  for (std::size_t index = 0; index < 4; ++index) {
    bytes[offset + index] = static_cast<std::byte>(value >> (index * 8U));
  }
}

std::uint32_t read32(std::span<const std::byte> bytes, std::size_t offset) {
  std::uint32_t value = 0;
  for (std::size_t index = 0; index < 4; ++index) {
    value |= std::to_integer<std::uint32_t>(bytes[offset + index])
             << (index * 8U);
  }
  return value;
}

std::uint16_t read16(std::span<const std::byte> bytes, std::size_t offset) {
  return std::to_integer<std::uint16_t>(bytes[offset]) |
         (std::to_integer<std::uint16_t>(bytes[offset + 1]) << 8U);
}

std::uint64_t read64(std::span<const std::byte> bytes, std::size_t offset) {
  std::uint64_t value = 0;
  for (std::size_t index = 0; index < 8; ++index) {
    value |= std::to_integer<std::uint64_t>(bytes[offset + index])
             << (index * 8U);
  }
  return value;
}

std::vector<std::byte> injectionRequest() {
  constexpr std::size_t frameLength = 24;
  std::vector<std::byte> request(alfa::kInjectionRequestHeaderWireSize +
                                 frameLength);
  write32(request, 0, alfa::kInjectionControlVersion);
  write16(request, 4, 6);
  request[6] = std::byte{0};
  request[7] = static_cast<std::byte>(alfa::Mt7921TxPhyMode::cck);
  request[8] = std::byte{0};
  request[9] = std::byte{1};
  request[10] = static_cast<std::byte>(alfa::Mt7921TxBandwidth::mhz20);
  request[11] = static_cast<std::byte>(alfa::Mt7921TxGuardInterval::ns800);
  request[12] = std::byte{0};
  request[13] = std::byte{7};
  request[14] = std::byte{0};
  request[15] = std::byte{0x06};
  write16(request, 16, frameLength);
  request[24] = std::byte{0x40};
  request[28] = std::byte{0x02};
  request[46] = std::byte{0x30};
  request[47] = std::byte{0x12};
  return request;
}

class FakeMcu final : public alfa::RuntimeMcuCommandTransport {
public:
  std::error_code executeRuntime(alfa::Mt7921RuntimeCommand,
                                 std::span<const std::byte>,
                                 alfa::OwnedMcuResponse *) override {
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

class FakeSink final : public alfa::Mt7921DataPacketSink {
public:
  std::size_t sends{0};
  alfa::Mt7921TxQueue queue{alfa::Mt7921TxQueue::background};
  std::vector<std::byte> packet;
  std::error_code error{};

  std::error_code send(alfa::Mt7921TxQueue selectedQueue,
                       std::span<const std::byte> bytes) override {
    ++sends;
    queue = selectedQueue;
    packet.assign(bytes.begin(), bytes.end());
    return error;
  }
};

class FakeTxStatusSource final : public alfa::Mt7921TxStatusSource {
public:
  bool available{false};
  alfa::Mt7921TxStatusSnapshot snapshot{};
  std::uint8_t requestedPacketIdentifier{0};

  bool copyTxStatus(std::uint8_t packetIdentifier,
                    alfa::Mt7921TxStatusSnapshot &output) noexcept override {
    requestedPacketIdentifier = packetIdentifier;
    if (!available || snapshot.status.packetIdentifier != packetIdentifier) {
      return false;
    }
    output = snapshot;
    return true;
  }
};

constexpr alfa::MacAddress kAddress{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};
constexpr std::array kAllowedChannels{
    alfa::Channel{6, alfa::RadioBand::band2GHz},
    alfa::Channel{36, alfa::RadioBand::band5GHz},
};

} // namespace

int main() {
  auto request = injectionRequest();
  const auto decoded = alfa::Mt7921InjectionControlWire::decodeRequest(request);
  assert(decoded);
  assert(decoded->options.channel.number == 6);
  assert(decoded->options.channel.band == alfa::RadioBand::band2GHz);
  assert(decoded->options.rate.mode == alfa::Mt7921TxPhyMode::cck);
  assert(decoded->options.packetIdentifier == 7);
  assert(!decoded->options.requestAcknowledgement);
  assert(decoded->options.requestTxStatus);
  assert(decoded->options.preserveSequenceNumber);
  assert(decoded->frame.size() == 24);

  auto badReserved = request;
  badReserved[18] = std::byte{1};
  assert(!alfa::Mt7921InjectionControlWire::decodeRequest(badReserved));
  auto badFrameLength = request;
  write16(badFrameLength, 16, 23);
  assert(!alfa::Mt7921InjectionControlWire::decodeRequest(badFrameLength));

  FakeMcu mcu;
  FakeHardware hardware;
  alfa::Mt7921RadioController radio{mcu, hardware};
  assert(!radio.markFirmwareReady());
  assert(!radio.initialize(kAddress, {3, 3}, {'D', 'E'}, kAllowedChannels,
                           kAllowedChannels[0], kAllowedChannels));
  assert(radio.isInjectionAuthorized(kAllowedChannels[0]));
  assert(!radio.enableMonitor());

  FakeSink sink;
  FakeTxStatusSource statusSource;
  alfa::Mt7921InjectionService service{radio, sink};
  alfa::Mt7921InjectionControl control{service, statusSource};
  std::array<std::byte, alfa::kInjectionReceiptWireSize> receipt{};
  assert(!control.handle(alfa::kInjectionSubmitSelector, request, receipt));
  assert(sink.sends == 1);
  assert(sink.queue == alfa::Mt7921TxQueue::bestEffort);
  assert(sink.packet.size() == 96);
  assert(read32(receipt, 0) == alfa::kInjectionControlVersion);
  assert(receipt[4] == std::byte{7});
  assert(receipt[5] == static_cast<std::byte>(alfa::Mt7921TxQueue::bestEffort));
  assert(read32(receipt, 8) == 96);
  assert(read64(receipt, 16) == 1);

  std::array<std::byte, alfa::kInjectionStatisticsWireSize> statistics{};
  assert(!control.handle(alfa::kInjectionStatisticsSelector, {}, statistics));
  assert(read64(statistics, 8) == 1);
  assert(read64(statistics, 16) == 0);
  assert(read32(statistics, 24) == 96);

  std::array<std::byte, alfa::kInjectionTxStatusRequestWireSize>
      statusRequest{};
  write32(statusRequest, 0, alfa::kInjectionControlVersion);
  statusRequest[4] = std::byte{7};
  assert(alfa::Mt7921InjectionControlWire::decodeTxStatusRequest(
             statusRequest) == 7);
  auto badStatusRequest = statusRequest;
  badStatusRequest[5] = std::byte{1};
  assert(!alfa::Mt7921InjectionControlWire::decodeTxStatusRequest(
      badStatusRequest));

  std::array<std::byte, alfa::kInjectionTxStatusWireSize> txStatus{};
  assert(!control.handle(alfa::kInjectionTxStatusSelector, statusRequest,
                         txStatus));
  assert(statusSource.requestedPacketIdentifier == 7);
  assert(read32(txStatus, 0) == alfa::kInjectionControlVersion);
  assert(txStatus[4] == std::byte{0});

  statusSource.available = true;
  statusSource.snapshot = {
      .status =
          {
              .packetIdentifier = 7,
              .finalRate = 0x12,
              .timestampMicroseconds = 0x12345678,
              .airtimeMicroseconds = 321,
              .queue = 4,
              .state = 2,
              .transmissionCount = 3,
              .finalBandwidth = 2,
              .finalGuardInterval = 1,
              .wirelessClientIndex = 513,
              .acknowledged = false,
              .ampdu = true,
              .blockAckError = true,
          },
      .sequence = 42,
  };
  assert(!control.handle(alfa::kInjectionTxStatusSelector, statusRequest,
                         txStatus));
  assert(txStatus[4] == std::byte{1});
  assert(txStatus[5] == std::byte{0});
  assert(txStatus[6] == std::byte{2});
  assert(txStatus[7] == std::byte{3});
  assert(read16(txStatus, 8) == 7);
  assert(read16(txStatus, 10) == 0x12);
  assert(read32(txStatus, 12) == 0x12345678);
  assert(read16(txStatus, 16) == 321);
  assert(txStatus[18] == std::byte{4});
  assert(txStatus[19] == std::byte{2});
  assert(txStatus[20] == std::byte{1});
  assert(read16(txStatus, 22) == 513);
  assert(read64(txStatus, 24) == 42);
  assert(txStatus[32] == std::byte{3});

  assert(!radio.setChannel(kAllowedChannels[1]));
  assert(control.handle(alfa::kInjectionSubmitSelector, request, receipt) ==
         std::make_error_code(std::errc::permission_denied));
  assert(sink.sends == 1);

  request[10] = static_cast<std::byte>(alfa::Mt7921TxBandwidth::mhz40);
  write16(request, 4, 36);
  request[6] = std::byte{1};
  request[7] = static_cast<std::byte>(alfa::Mt7921TxPhyMode::ofdm);
  request[8] = std::byte{11};
  assert(control.handle(alfa::kInjectionSubmitSelector, request, receipt) ==
         std::make_error_code(std::errc::function_not_supported));

  request[10] = static_cast<std::byte>(alfa::Mt7921TxBandwidth::mhz20);
  sink.error = std::make_error_code(std::errc::io_error);
  assert(control.handle(alfa::kInjectionSubmitSelector, request, receipt) ==
         sink.error);
  assert(sink.sends == 2);
  assert(!control.handle(alfa::kInjectionStatisticsSelector, {}, statistics));
  assert(read64(statistics, 8) == 1);
  assert(read64(statistics, 16) == 3);

  FakeMcu dfsMcu;
  FakeHardware dfsHardware;
  alfa::Mt7921RadioController dfsRadio{dfsMcu, dfsHardware};
  constexpr std::array dfsAllowed{alfa::Channel{52, alfa::RadioBand::band5GHz}};
  assert(!dfsRadio.markFirmwareReady());
  assert(dfsRadio.initialize(kAddress, {3, 3}, {'D', 'E'}, dfsAllowed,
                             dfsAllowed[0], dfsAllowed) ==
         std::make_error_code(std::errc::permission_denied));
  return 0;
}
