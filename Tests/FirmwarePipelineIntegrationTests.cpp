#include "FirmwareLoader.hpp"
#include "Mt7921FirmwareProtocol.hpp"
#include "Mt7921FirmwareTransport.hpp"
#include "Mt7921McuCommandClient.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <system_error>
#include <vector>

namespace {

void write32(std::vector<std::byte> &bytes, std::size_t offset,
             std::uint32_t value) {
  bytes[offset] = static_cast<std::byte>(value);
  bytes[offset + 1] = static_cast<std::byte>(value >> 8);
  bytes[offset + 2] = static_cast<std::byte>(value >> 16);
  bytes[offset + 3] = static_cast<std::byte>(value >> 24);
}

std::vector<std::byte> responseFor(std::uint8_t sequence, std::uint8_t result) {
  std::vector<std::byte> packet(36);
  write32(packet, 0, 36U | (7U << 27));
  packet[28] = std::byte{1};
  packet[29] = static_cast<std::byte>(sequence);
  packet[32] = static_cast<std::byte>(result);
  return packet;
}

class ScriptedResponseSource final : public alfa::McuResponseSource {
public:
  std::deque<std::vector<std::byte>> packets;

  std::error_code read(std::span<std::byte> destination,
                       std::size_t &transferred, std::uint32_t) override {
    transferred = 0;
    if (packets.empty()) {
      return std::make_error_code(std::errc::timed_out);
    }
    const auto packet = std::move(packets.front());
    packets.pop_front();
    if (packet.size() > destination.size()) {
      return std::make_error_code(std::errc::message_size);
    }
    std::copy(packet.begin(), packet.end(), destination.begin());
    transferred = packet.size();
    return {};
  }

  void cancel() noexcept override { canceled = true; }

  bool canceled{false};
};

class ScriptedPacketSink final : public alfa::FirmwarePacketSink {
public:
  explicit ScriptedPacketSink(ScriptedResponseSource &source)
      : source_(source) {}

  std::error_code send(alfa::FirmwarePacketRoute route,
                       std::span<const std::byte> packet) override {
    if (route == alfa::FirmwarePacketRoute::firmwareScatter) {
      ++scatterCount;
      return {};
    }
    if (route != alfa::FirmwarePacketRoute::mcuCommand || packet.size() < 68) {
      return std::make_error_code(std::errc::bad_message);
    }

    const std::uint8_t command = std::to_integer<std::uint8_t>(packet[40]);
    const std::uint8_t sequence = std::to_integer<std::uint8_t>(packet[43]);
    commands.push_back(command);
    sequences.push_back(sequence);

    std::uint8_t result = 0;
    if (command == alfa::Mt7921FirmwareProtocol::kPatchSemaphoreControl) {
      const bool acquire = std::to_integer<std::uint8_t>(packet[68]) != 0;
      result = acquire ? 2 : 3;
    }
    source_.packets.push_back(responseFor(sequence, result));
    return {};
  }

  void cancel() noexcept override { canceled = true; }

  std::vector<std::uint8_t> commands;
  std::vector<std::uint8_t> sequences;
  std::size_t scatterCount{0};
  bool canceled{false};

private:
  ScriptedResponseSource &source_;
};

alfa::FirmwareDownloadPlan patchPlan() {
  return {alfa::FirmwareKind::romPatch,
          {{0x900000, 8, 0, {{0, 0x900000, 4}, {4, 0x900004, 4}}}},
          8,
          2};
}

alfa::FirmwareDownloadPlan ramPlan() {
  return {
      alfa::FirmwareKind::wmRam, {{0x100000, 4, 0, {{0, 0x100000, 4}}}}, 4, 1};
}

} // namespace

int main() {
  ScriptedResponseSource source;
  ScriptedPacketSink sink{source};
  alfa::Mt7921McuCommandClient client{sink, source};
  alfa::Mt7921FirmwareTransport transport{client};
  alfa::FirmwareLoader loader{transport};

  const std::vector<std::byte> patch(8);
  const std::vector<std::byte> ram(4);
  assert(!loader.loadPatch(patchPlan(), patch));
  assert(!loader.loadRam(ramPlan(), ram));
  assert(loader.state() == alfa::FirmwareLoadState::started);
  assert(sink.scatterCount == 3);
  assert(sink.commands ==
         std::vector<std::uint8_t>(
             {alfa::Mt7921FirmwareProtocol::kPatchSemaphoreControl,
              alfa::Mt7921FirmwareProtocol::kPatchStartRequest,
              alfa::Mt7921FirmwareProtocol::kPatchFinishRequest,
              alfa::Mt7921FirmwareProtocol::kPatchSemaphoreControl,
              alfa::Mt7921FirmwareProtocol::kTargetAddressLengthRequest,
              alfa::Mt7921FirmwareProtocol::kFirmwareStartRequest}));
  assert(sink.sequences == std::vector<std::uint8_t>({1, 2, 5, 6, 7, 9}));
  assert(source.packets.empty());

  client.cancel();
  assert(sink.canceled);
  assert(source.canceled);
  return 0;
}
