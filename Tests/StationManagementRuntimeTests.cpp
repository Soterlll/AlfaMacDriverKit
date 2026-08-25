#include "StationManagementRuntime.hpp"

#include <array>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <system_error>
#include <thread>
#include <vector>

namespace {

constexpr alfa::MacAddress kStation{{0x02, 0x11, 0x22, 0x33, 0x44, 0x55}};
constexpr alfa::MacAddress kBssid{{0x10, 0x20, 0x30, 0x40, 0x50, 0x60}};
constexpr alfa::Channel kChannel{6, alfa::RadioBand::band2GHz};

class MockTransmitter final : public alfa::StationManagementFrameTransmitter {
public:
  std::error_code transmitManagementFrame(alfa::Channel,
                                          alfa::StationManagementFrameKind kind,
                                          std::span<const std::byte>) override {
    kinds.push_back(kind);
    if (block.load(std::memory_order_acquire)) {
      entered.store(true, std::memory_order_release);
      entered.notify_all();
      while (!release.load(std::memory_order_acquire)) {
        release.wait(false, std::memory_order_acquire);
      }
    }
    return error;
  }

  std::optional<alfa::StationManagementTransmitReceipt>
  latestTransmitReceipt() const noexcept override {
    return receipt;
  }

  std::vector<alfa::StationManagementFrameKind> kinds;
  std::error_code error;
  std::optional<alfa::StationManagementTransmitReceipt> receipt;
  std::atomic<bool> block{false};
  std::atomic<bool> entered{false};
  std::atomic<bool> release{false};
};

class FakeTxStatusSource final : public alfa::Mt7921TxStatusSource {
public:
  bool copyTxStatus(std::uint8_t packetIdentifier,
                    alfa::Mt7921TxStatusSnapshot &output) noexcept override {
    requestedPacketIdentifier = packetIdentifier;
    if (!available) {
      return false;
    }
    output = snapshot;
    return true;
  }

  bool available{};
  std::uint8_t requestedPacketIdentifier{};
  alfa::Mt7921TxStatusSnapshot snapshot{};
};

void write16(std::vector<std::byte> &bytes, std::size_t offset,
             std::uint16_t value) {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8U);
}

void writeAddress(std::vector<std::byte> &bytes, std::size_t offset,
                  const alfa::MacAddress &address) {
  for (std::size_t index = 0; index < address.bytes.size(); ++index) {
    bytes[offset + index] = static_cast<std::byte>(address.bytes[index]);
  }
}

std::vector<std::byte> response(std::uint8_t subtype, std::size_t bodySize) {
  std::vector<std::byte> bytes(24 + bodySize);
  bytes[0] = static_cast<std::byte>(subtype << 4U);
  writeAddress(bytes, 4, kStation);
  writeAddress(bytes, 10, kBssid);
  writeAddress(bytes, 16, kBssid);
  return bytes;
}

std::vector<std::byte> probeResponse() { return response(5, 12); }

std::vector<std::byte> authenticationResponse() {
  auto bytes = response(11, 6);
  write16(bytes, 24, 0);
  write16(bytes, 26, 2);
  write16(bytes, 28, 0);
  return bytes;
}

std::vector<std::byte> associationResponse() {
  auto bytes = response(1, 9);
  write16(bytes, 24, 0x0431);
  write16(bytes, 26, 0);
  write16(bytes, 28, 0xc02a);
  bytes[30] = std::byte{1};
  bytes[31] = std::byte{1};
  bytes[32] = std::byte{0x82};
  return bytes;
}

std::vector<std::byte> disconnectFrame() {
  auto bytes = response(10, 2);
  write16(bytes, 24, 4);
  return bytes;
}

std::vector<std::byte> wpa2PskCcmpRsn() {
  return {
      std::byte{1},    std::byte{0},    std::byte{0x00}, std::byte{0x0f},
      std::byte{0xac}, std::byte{4},    std::byte{1},    std::byte{0},
      std::byte{0x00}, std::byte{0x0f}, std::byte{0xac}, std::byte{4},
      std::byte{1},    std::byte{0},    std::byte{0x00}, std::byte{0x0f},
      std::byte{0xac}, std::byte{2},    std::byte{0},    std::byte{0},
  };
}

alfa::StationManagementSessionTarget target(bool activeProbe = true) {
  return {
      .channel = kChannel,
      .management =
          {
              .stationAddress = kStation,
              .bssid = kBssid,
              .ssid =
                  {
                      std::byte{'T'},
                      std::byte{'e'},
                      std::byte{'s'},
                      std::byte{'t'},
                  },
              .supportedRates = {0x82, 0x84, 0x8b, 0x96},
              .rsnInformation = wpa2PskCcmpRsn(),
              .capabilityInformation = 0x0431,
              .listenInterval = 10,
              .activeProbeRequired = activeProbe,
          },
      .retryLimits =
          {
              .probeAttempts = 2,
              .authenticationAttempts = 2,
              .associationAttempts = 2,
              .disconnectAttempts = 2,
          },
  };
}

} // namespace

int main() {
  {
    MockTransmitter transmitter;
    alfa::StationManagementRuntime runtime{transmitter};
    assert(!runtime.begin(target()));
    assert(transmitter.kinds.size() == 1);
    assert(transmitter.kinds.back() ==
           alfa::StationManagementFrameKind::probeRequest);

    auto probe = probeResponse();
    assert(!runtime.receiveManagementFrame({11, alfa::RadioBand::band2GHz},
                                           probe));
    assert(transmitter.kinds.size() == 1);

    auto otherBssid = probe;
    otherBssid[10] = std::byte{0x12};
    assert(!runtime.receiveManagementFrame(kChannel, otherBssid));
    assert(transmitter.kinds.size() == 1);

    auto malformedProbe = probe;
    malformedProbe.push_back(std::byte{0});
    assert(!runtime.receiveManagementFrame(kChannel, malformedProbe));
    assert(transmitter.kinds.size() == 1);

    assert(!runtime.receiveManagementFrame(kChannel, probe));
    assert(transmitter.kinds.size() == 2);
    assert(transmitter.kinds.back() ==
           alfa::StationManagementFrameKind::authenticationRequest);

    assert(!runtime.receiveManagementFrame(kChannel, authenticationResponse()));
    assert(transmitter.kinds.size() == 3);
    assert(transmitter.kinds.back() ==
           alfa::StationManagementFrameKind::associationRequest);

    assert(!runtime.receiveManagementFrame(kChannel, associationResponse()));
    auto status = runtime.status();
    assert(status.phase == alfa::StationManagementPhase::associated);
    assert(status.associationIdentifier == 42);

    assert(runtime.receiveManagementFrame(kChannel, disconnectFrame()) ==
           std::errc::protocol_error);
    status = runtime.status();
    assert(status.phase == alfa::StationManagementPhase::recoveryRequired);
    assert(status.reasonCode == 4);

    const auto statistics = runtime.statistics();
    assert(statistics.targetObservations == 1);
    assert(statistics.forwardedFrames == 3);
    assert(statistics.ignoredFrames == 3);
    assert(statistics.busyDrops == 0);
  }

  {
    MockTransmitter transmitter;
    transmitter.block.store(true, std::memory_order_release);
    alfa::StationManagementRuntime runtime{transmitter};
    std::error_code beginError;
    std::thread beginThread([&] { beginError = runtime.begin(target(false)); });
    while (!transmitter.entered.load(std::memory_order_acquire)) {
      transmitter.entered.wait(false, std::memory_order_acquire);
    }
    assert(runtime.receiveManagementFrame(kChannel, authenticationResponse()) ==
           std::errc::operation_in_progress);
    assert(runtime.statistics().busyDrops == 1);
    transmitter.release.store(true, std::memory_order_release);
    transmitter.release.notify_all();
    beginThread.join();
    assert(!beginError);
    runtime.cancel();
    assert(runtime.status().phase == alfa::StationManagementPhase::idle);
  }

  {
    MockTransmitter transmitter;
    alfa::StationManagementRuntime runtime{transmitter};
    runtime.beginShutdown();
    assert(runtime.status().shuttingDown);
    assert(runtime.begin(target()) == std::errc::operation_canceled);
    assert(runtime.timeout() == std::errc::operation_canceled);
  }

  {
    MockTransmitter transmitter;
    transmitter.receipt = alfa::StationManagementTransmitReceipt{
        .packetIdentifier = 7,
        .baselineSequence = 30,
        .acknowledgementRequired = true,
        .tracked = true,
    };
    FakeTxStatusSource source;
    alfa::StationManagementRuntime runtime{transmitter, &source};
    assert(!runtime.begin(target(false)));
    assert(runtime.status().awaitingTxStatus);
    assert(runtime.pollTransmitStatus() ==
           std::errc::resource_unavailable_try_again);
    assert(source.requestedPacketIdentifier == 7);

    source.available = true;
    source.snapshot = {
        .status =
            {
                .packetIdentifier = 7,
                .state = 0,
                .acknowledged = true,
            },
        .sequence = 31,
    };
    assert(!runtime.pollTransmitStatus());
    assert(!runtime.status().awaitingTxStatus);
  }

  {
    MockTransmitter transmitter;
    transmitter.receipt = alfa::StationManagementTransmitReceipt{
        .packetIdentifier = 9,
        .baselineSequence = 100,
        .acknowledgementRequired = true,
        .tracked = true,
    };
    FakeTxStatusSource source;
    source.available = true;
    source.snapshot = {
        .status =
            {
                .packetIdentifier = 9,
                .state = 2,
                .acknowledged = false,
            },
        .sequence = 101,
    };
    alfa::StationManagementRuntime runtime{transmitter, &source};
    assert(!runtime.begin(target(false)));
    assert(!runtime.pollTransmitStatus());
    const auto status = runtime.status();
    assert(status.txStatusFailures == 1);
    assert(status.transmittedFrames == 2);
    assert(status.awaitingTxStatus);
  }
}
