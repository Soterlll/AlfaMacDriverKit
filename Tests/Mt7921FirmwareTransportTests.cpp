#include "Mt7921FirmwareProtocol.hpp"
#include "Mt7921FirmwareTransport.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <system_error>
#include <vector>

namespace {

std::uint32_t read32(std::span<const std::byte> bytes, std::size_t offset) {
  return std::to_integer<std::uint32_t>(bytes[offset]) |
         (std::to_integer<std::uint32_t>(bytes[offset + 1]) << 8) |
         (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 16) |
         (std::to_integer<std::uint32_t>(bytes[offset + 3]) << 24);
}

struct CommandRecord {
  std::uint8_t command;
  std::vector<std::byte> payload;
};

class FakeMcu final : public alfa::McuCommandTransport {
public:
  bool patchAlreadyLoaded{false};
  std::error_code injectedError{};
  std::vector<CommandRecord> commands;
  std::vector<std::size_t> scatterSizes;
  bool canceled{false};

  std::error_code execute(std::uint8_t command,
                          std::span<const std::byte> payload,
                          alfa::OwnedMcuResponse &response) override {
    response = {};
    if (injectedError) {
      return injectedError;
    }
    commands.push_back(
        CommandRecord{command, {payload.begin(), payload.end()}});
    if (command == alfa::Mt7921FirmwareProtocol::kPatchSemaphoreControl) {
      const bool acquire = !payload.empty() && payload[0] == std::byte{1};
      response.extendedEventId = acquire ? (patchAlreadyLoaded ? 1 : 2) : 3;
    }
    return {};
  }

  std::error_code
  executeWithoutResponse(std::uint8_t command,
                         std::span<const std::byte> payload) override {
    if (injectedError) {
      return injectedError;
    }
    commands.push_back(
        CommandRecord{command, {payload.begin(), payload.end()}});
    return {};
  }

  std::error_code sendScatter(std::span<const std::byte> firmware) override {
    if (injectedError) {
      return injectedError;
    }
    scatterSizes.push_back(firmware.size());
    return {};
  }

  void cancel() noexcept override { canceled = true; }
};

alfa::FirmwareDownloadPlan patchPlan(std::uint32_t downloadInfo = 0) {
  return alfa::FirmwareDownloadPlan{
      alfa::FirmwareKind::romPatch,
      {alfa::FirmwareRegionPlan{0x900000,
                                8,
                                downloadInfo,
                                {alfa::FirmwareChunk{0, 0x900000, 4},
                                 alfa::FirmwareChunk{4, 0x900004, 4}}}},
      8,
      2};
}

alfa::FirmwareDownloadPlan ramPlan() {
  return alfa::FirmwareDownloadPlan{
      alfa::FirmwareKind::wmRam,
      {alfa::FirmwareRegionPlan{
          0x100000, 4, 0x20, {alfa::FirmwareChunk{0, 0x100000, 4}}}},
      4,
      1};
}

} // namespace

int main() {
  std::vector<std::byte> patch(8);
  std::vector<std::byte> ram(4);

  FakeMcu mcu;
  alfa::Mt7921FirmwareTransport transport{mcu};
  alfa::FirmwareLoader loader{transport};
  assert(!loader.loadPatch(patchPlan(0x01000006), patch));
  assert(loader.state() == alfa::FirmwareLoadState::patchLoaded);
  assert(mcu.commands.size() == 4);
  assert(mcu.commands[0].command ==
         alfa::Mt7921FirmwareProtocol::kPatchSemaphoreControl);
  assert(mcu.commands[1].command ==
         alfa::Mt7921FirmwareProtocol::kPatchStartRequest);
  assert(read32(mcu.commands[1].payload, 0) == 0x900000);
  assert(read32(mcu.commands[1].payload, 4) == 8);
  assert(read32(mcu.commands[1].payload, 8) == 0x8000000d);
  assert(mcu.commands[2].command ==
         alfa::Mt7921FirmwareProtocol::kPatchFinishRequest);
  assert(mcu.commands[3].command ==
         alfa::Mt7921FirmwareProtocol::kPatchSemaphoreControl);
  assert(mcu.scatterSizes == std::vector<std::size_t>({4, 4}));

  assert(!loader.loadRam(ramPlan(), ram));
  assert(loader.state() == alfa::FirmwareLoadState::started);
  assert(mcu.commands[4].command ==
         alfa::Mt7921FirmwareProtocol::kTargetAddressLengthRequest);
  assert(read32(mcu.commands[4].payload, 8) == 0x80000000);
  assert(mcu.commands[5].command ==
         alfa::Mt7921FirmwareProtocol::kFirmwareStartRequest);
  assert(read32(mcu.commands[5].payload, 0) == 1);
  assert(read32(mcu.commands[5].payload, 4) == 0x100000);

  FakeMcu loadedMcu;
  loadedMcu.patchAlreadyLoaded = true;
  alfa::Mt7921FirmwareTransport loadedTransport{loadedMcu};
  alfa::FirmwareLoader loadedLoader{loadedTransport};
  assert(!loadedLoader.loadPatch(patchPlan(), patch));
  assert(loadedMcu.commands.size() == 1);
  assert(loadedMcu.scatterSizes.empty());

  FakeMcu invalidModeMcu;
  alfa::Mt7921FirmwareTransport invalidModeTransport{invalidModeMcu};
  alfa::FirmwareLoader invalidModeLoader{invalidModeTransport};
  assert(invalidModeLoader.loadPatch(patchPlan(0x03000000), patch) ==
         std::make_error_code(std::errc::invalid_argument));
  assert(invalidModeMcu.scatterSizes.empty());
  assert(invalidModeMcu.commands.size() == 2);
  assert(invalidModeMcu.commands.back().command ==
         alfa::Mt7921FirmwareProtocol::kPatchSemaphoreControl);

  const alfa::FirmwareChunk wrongChunk{0, 0x900000, 4};
  assert(transport.sendChunk(alfa::FirmwareKind::romPatch, wrongChunk,
                             std::span<const std::byte>{patch.data(), 3}) ==
         std::make_error_code(std::errc::invalid_argument));
  return 0;
}
