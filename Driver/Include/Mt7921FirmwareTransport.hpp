#pragma once

#include "FirmwareLoader.hpp"
#include "Mt7921McuCommandClient.hpp"

namespace alfa {

class Mt7921FirmwareTransport final : public FirmwareLoadTransport {
public:
  explicit Mt7921FirmwareTransport(McuCommandTransport &mcu) noexcept;

  std::error_code acquirePatchSemaphore(bool &patchAlreadyLoaded) override;
  std::error_code releasePatchSemaphore() override;
  std::error_code beginRegion(FirmwareKind kind,
                              const FirmwareRegionPlan &region) override;
  std::error_code sendChunk(FirmwareKind kind, const FirmwareChunk &chunk,
                            std::span<const std::byte> data) override;
  std::error_code finishRegion(FirmwareKind kind) override;
  std::error_code startPatch() override;
  std::error_code startRam(std::uint32_t overrideAddress) override;
  void abort() noexcept override;

private:
  std::error_code execute(std::uint8_t command,
                          std::span<const std::byte> payload,
                          OwnedMcuResponse &response);

  McuCommandTransport &mcu_;
};

} // namespace alfa
