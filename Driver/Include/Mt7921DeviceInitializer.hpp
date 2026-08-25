#pragma once

#include "FirmwareLoader.hpp"
#include "Mt7921McuCommandClient.hpp"
#include "Mt7921McuPowerController.hpp"
#include "Mt7921UsbDmaConfigurator.hpp"
#include "Mt7921WfsysResetController.hpp"
#include "RegisterTransport.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>

namespace alfa {

enum class Mt7921InitializationState : std::uint8_t {
  idle,
  firmwareValidated,
  deviceProbed,
  mcuPowered,
  dmaConfigured,
  firmwareLoading,
  firmwareReady,
  failed,
};

enum class Mt7921InitializationPhase : std::uint32_t {
  idle,
  firmwareValidation,
  chipProbe,
  firmwareStateProbe,
  wfsysReset,
  safetyAssessment,
  mcuPowerOn,
  dmaConfiguration,
  softwareDefinition,
  firmwareDownloadEnable,
  nicRestartCommand,
  firmwarePowerOnWait,
  romPatchLoad,
  wmRamLoad,
  firmwareDownloadDisable,
  firmwareReadyWait,
  complete,
};

class DeviceFirmwareInitialization {
public:
  virtual ~DeviceFirmwareInitialization() = default;
  virtual std::error_code initialize(std::span<const std::byte> romPatch,
                                     std::span<const std::byte> wmRam) = 0;
  virtual std::error_code adoptRunningFirmware() {
    return std::make_error_code(std::errc::function_not_supported);
  }
  virtual Mt7921InitializationPhase phase() const noexcept {
    return Mt7921InitializationPhase::idle;
  }
  virtual std::int32_t lastError() const noexcept { return 0; }
};

class Mt7921DeviceInitializer final : public DeviceFirmwareInitialization {
public:
  Mt7921DeviceInitializer(RegisterTransport &registers,
                          WfsysRecovery &wfsysRecovery,
                          McuPowerControl &powerControl,
                          UsbDmaConfiguration &dmaConfiguration,
                          McuCommandTransport &mcu,
                          RuntimeMcuCommandTransport &runtimeMcu,
                          FirmwareLoader &loader,
                          std::size_t maximumFirmwarePolls = 150000) noexcept;

  std::error_code initialize(std::span<const std::byte> romPatch,
                             std::span<const std::byte> wmRam) override;
  std::error_code adoptRunningFirmware() override;

  Mt7921InitializationState state() const noexcept;
  Mt7921InitializationPhase phase() const noexcept override;
  std::int32_t lastError() const noexcept override;
  std::uint32_t chipIdentifier() const noexcept;
  std::uint32_t hardwareRevision() const noexcept;

private:
  std::error_code setFirmwareDownloadMode(bool enabled);
  std::error_code waitForFirmwareState(std::uint32_t mask,
                                       std::uint32_t expected);
  std::error_code fail(std::error_code error,
                       bool firmwareDownloadEnabled) noexcept;

  RegisterTransport &registers_;
  WfsysRecovery &wfsysRecovery_;
  McuPowerControl &powerControl_;
  UsbDmaConfiguration &dmaConfiguration_;
  McuCommandTransport &mcu_;
  RuntimeMcuCommandTransport &runtimeMcu_;
  FirmwareLoader &loader_;
  std::size_t maximumFirmwarePolls_;
  Mt7921InitializationState state_{Mt7921InitializationState::idle};
  Mt7921InitializationPhase phase_{Mt7921InitializationPhase::idle};
  std::int32_t lastError_{0};
  std::uint32_t chipIdentifier_{0};
  std::uint32_t hardwareRevision_{0};
};

} // namespace alfa
