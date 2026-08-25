#include "Mt7921DeviceInitializer.hpp"

#include "FirmwareDownloadPlan.hpp"
#include "FirmwareParser.hpp"
#include "Mt7921DiagnosticService.hpp"
#include "Mt7921FirmwareProtocol.hpp"

#include <array>

namespace alfa {
namespace {

constexpr std::uint32_t kChipIdentifierRegister = 0x70010200;
constexpr std::uint32_t kHardwareRevisionRegister = 0x70010204;
constexpr std::uint32_t kConnectionStatusRegister = 0x7c0600f0;
constexpr std::uint32_t kFirmwareDownloadQueueSelect = 0x74000008;
constexpr std::uint32_t kSoftwareDefinitionMode = 0x0041f23c;
constexpr std::uint32_t kFirmwarePowerOn = 0x1;
constexpr std::uint32_t kFirmwareN9Ready = 0x3;
constexpr std::uint32_t kFirmwareStateMask = 0x7;
constexpr std::uint32_t kFirmwareDownloadEnable = 1U << 3;
constexpr std::uint8_t kNicPowerControl = 0x04;
constexpr std::size_t kMaximumAllowedFirmwarePolls = 150000;

bool isExpectedChip(std::uint32_t identifier) noexcept {
  const auto model = static_cast<std::uint16_t>(identifier);
  return model == 0x7961 || model == 0x7921;
}

} // namespace

Mt7921DeviceInitializer::Mt7921DeviceInitializer(
    RegisterTransport &registers, WfsysRecovery &wfsysRecovery,
    McuPowerControl &powerControl, UsbDmaConfiguration &dmaConfiguration,
    McuCommandTransport &mcu, RuntimeMcuCommandTransport &runtimeMcu,
    FirmwareLoader &loader,
    std::size_t maximumFirmwarePolls) noexcept
    : registers_(registers), wfsysRecovery_(wfsysRecovery),
      powerControl_(powerControl), dmaConfiguration_(dmaConfiguration),
      mcu_(mcu), runtimeMcu_(runtimeMcu), loader_(loader),
      maximumFirmwarePolls_(maximumFirmwarePolls) {}

std::error_code
Mt7921DeviceInitializer::initialize(std::span<const std::byte> romPatch,
                                    std::span<const std::byte> wmRam) {
  if (state_ != Mt7921InitializationState::idle) {
    return state_ == Mt7921InitializationState::failed
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_in_progress);
  }
  if (maximumFirmwarePolls_ == 0 ||
      maximumFirmwarePolls_ > kMaximumAllowedFirmwarePolls) {
    return std::make_error_code(std::errc::invalid_argument);
  }

  phase_ = Mt7921InitializationPhase::firmwareValidation;
  const auto patchImage = FirmwareParser::parseRomPatch(romPatch);
  const auto ramImage = FirmwareParser::parseWmRam(wmRam);
  if (!patchImage || !ramImage) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  const auto patchPlan =
      FirmwareDownloadPlan::create(*patchImage, romPatch.size());
  const auto ramPlan = FirmwareDownloadPlan::create(*ramImage, wmRam.size());
  if (!patchPlan || !ramPlan) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  state_ = Mt7921InitializationState::firmwareValidated;

  phase_ = Mt7921InitializationPhase::chipProbe;
  if (const std::error_code error =
          registers_.readRegister(kChipIdentifierRegister, chipIdentifier_)) {
    return fail(error, false);
  }
  if (!isExpectedChip(chipIdentifier_)) {
    return fail(std::make_error_code(std::errc::no_such_device), false);
  }
  if (const std::error_code error = registers_.readRegister(
          kHardwareRevisionRegister, hardwareRevision_)) {
    return fail(error, false);
  }
  state_ = Mt7921InitializationState::deviceProbed;

  phase_ = Mt7921InitializationPhase::firmwareStateProbe;
  std::uint32_t firmwareState = 0;
  if (const std::error_code error =
          registers_.readRegister(kConnectionStatusRegister, firmwareState)) {
    return fail(error, false);
  }
  if ((firmwareState & kFirmwareN9Ready) != 0) {
    phase_ = Mt7921InitializationPhase::wfsysReset;
    if (const std::error_code error = wfsysRecovery_.reset()) {
      return fail(error, false);
    }
  }

  phase_ = Mt7921InitializationPhase::safetyAssessment;
  Mt7921DiagnosticService diagnostics(registers_);
  Mt7921DiagnosticSnapshot snapshot;
  if (const std::error_code error = diagnostics.collect(snapshot)) {
    return fail(error, false);
  }
  if (!snapshot.assessment.safeForDmaConfiguration) {
    return fail(std::make_error_code(std::errc::operation_not_permitted),
                false);
  }

  phase_ = Mt7921InitializationPhase::mcuPowerOn;
  if (const std::error_code error = powerControl_.powerOn()) {
    return fail(error, false);
  }
  state_ = Mt7921InitializationState::mcuPowered;

  phase_ = Mt7921InitializationPhase::dmaConfiguration;
  if (const std::error_code error = dmaConfiguration_.configure()) {
    return fail(error, false);
  }
  state_ = Mt7921InitializationState::dmaConfigured;

  phase_ = Mt7921InitializationPhase::softwareDefinition;
  if (const std::error_code error =
          registers_.writeRegister(kSoftwareDefinitionMode, 0)) {
    return fail(error, false);
  }
  phase_ = Mt7921InitializationPhase::firmwareDownloadEnable;
  if (const std::error_code error = setFirmwareDownloadMode(true)) {
    return fail(error, false);
  }
  bool firmwareDownloadEnabled = true;
  state_ = Mt7921InitializationState::firmwareLoading;

  constexpr std::array<std::byte, 4> restartRequest{std::byte{1}, std::byte{0},
                                                    std::byte{0}, std::byte{0}};
  phase_ = Mt7921InitializationPhase::nicRestartCommand;
  if (const std::error_code error =
          mcu_.executeWithoutResponse(kNicPowerControl, restartRequest)) {
    return fail(error, firmwareDownloadEnabled);
  }
  phase_ = Mt7921InitializationPhase::firmwarePowerOnWait;
  if (const std::error_code error =
          waitForFirmwareState(kFirmwareStateMask, kFirmwarePowerOn)) {
    return fail(error, firmwareDownloadEnabled);
  }
  phase_ = Mt7921InitializationPhase::romPatchLoad;
  if (const std::error_code error = loader_.loadPatch(*patchPlan, romPatch)) {
    return fail(error, firmwareDownloadEnabled);
  }
  phase_ = Mt7921InitializationPhase::wmRamLoad;
  if (const std::error_code error = loader_.loadRam(*ramPlan, wmRam)) {
    return fail(error, firmwareDownloadEnabled);
  }

  phase_ = Mt7921InitializationPhase::firmwareDownloadDisable;
  if (const std::error_code error = setFirmwareDownloadMode(false)) {
    return fail(error, firmwareDownloadEnabled);
  }
  firmwareDownloadEnabled = false;
  phase_ = Mt7921InitializationPhase::firmwareReadyWait;
  if (const std::error_code error =
          waitForFirmwareState(kFirmwareN9Ready, kFirmwareN9Ready)) {
    return fail(error, firmwareDownloadEnabled);
  }

  state_ = Mt7921InitializationState::firmwareReady;
  phase_ = Mt7921InitializationPhase::complete;
  lastError_ = 0;
  return {};
}

std::error_code Mt7921DeviceInitializer::adoptRunningFirmware() {
  if (state_ != Mt7921InitializationState::idle) {
    return state_ == Mt7921InitializationState::failed
               ? std::make_error_code(std::errc::state_not_recoverable)
               : std::make_error_code(std::errc::operation_in_progress);
  }

  const auto reject = [this](std::error_code error) {
    state_ = Mt7921InitializationState::idle;
    lastError_ = error ? error.value()
                       : std::make_error_code(std::errc::io_error).value();
    return error ? error : std::make_error_code(std::errc::io_error);
  };

  phase_ = Mt7921InitializationPhase::chipProbe;
  if (const std::error_code error =
          registers_.readRegister(kChipIdentifierRegister, chipIdentifier_)) {
    return reject(error);
  }
  if (!isExpectedChip(chipIdentifier_)) {
    return reject(std::make_error_code(std::errc::no_such_device));
  }
  if (const std::error_code error = registers_.readRegister(
          kHardwareRevisionRegister, hardwareRevision_)) {
    return reject(error);
  }
  state_ = Mt7921InitializationState::deviceProbed;

  phase_ = Mt7921InitializationPhase::firmwareStateProbe;
  std::uint32_t firmwareState = 0;
  if (const std::error_code error =
          registers_.readRegister(kConnectionStatusRegister, firmwareState)) {
    return reject(error);
  }
  if ((firmwareState & kFirmwareN9Ready) != kFirmwareN9Ready) {
    return reject(std::make_error_code(std::errc::operation_not_permitted));
  }

  phase_ = Mt7921InitializationPhase::safetyAssessment;
  Mt7921DiagnosticService diagnostics(registers_);
  Mt7921DiagnosticSnapshot snapshot;
  if (const std::error_code error = diagnostics.collect(snapshot)) {
    return reject(error);
  }
  if (snapshot.assessment.readiness != HardwareReadiness::configured) {
    return reject(std::make_error_code(std::errc::operation_not_permitted));
  }

  OwnedMcuResponse capability;
  const Mt7921RuntimeCommand query{Mt7921RuntimeCommandKind::ce, 0x8a, true};
  if (const std::error_code error =
          runtimeMcu_.executeRuntime(query, {}, &capability)) {
    return reject(error);
  }
  if (capability.payload.size() < 4) {
    return reject(std::make_error_code(std::errc::bad_message));
  }
  const std::uint16_t elements =
      std::to_integer<std::uint16_t>(capability.payload[0]) |
      (std::to_integer<std::uint16_t>(capability.payload[1]) << 8U);
  if (elements == 0) {
    return reject(std::make_error_code(std::errc::bad_message));
  }

  state_ = Mt7921InitializationState::firmwareReady;
  phase_ = Mt7921InitializationPhase::complete;
  lastError_ = 0;
  return {};
}

Mt7921InitializationState Mt7921DeviceInitializer::state() const noexcept {
  return state_;
}

Mt7921InitializationPhase Mt7921DeviceInitializer::phase() const noexcept {
  return phase_;
}

std::int32_t Mt7921DeviceInitializer::lastError() const noexcept {
  return lastError_;
}

std::uint32_t Mt7921DeviceInitializer::chipIdentifier() const noexcept {
  return chipIdentifier_;
}

std::uint32_t Mt7921DeviceInitializer::hardwareRevision() const noexcept {
  return hardwareRevision_;
}

std::error_code Mt7921DeviceInitializer::setFirmwareDownloadMode(bool enabled) {
  std::uint32_t value = 0;
  if (const std::error_code error =
          registers_.readRegister(kFirmwareDownloadQueueSelect, value)) {
    return error;
  }
  value = enabled ? value | kFirmwareDownloadEnable
                  : value & ~kFirmwareDownloadEnable;
  if (const std::error_code error =
          registers_.writeRegister(kFirmwareDownloadQueueSelect, value)) {
    return error;
  }

  std::uint32_t verified = 0;
  if (const std::error_code error =
          registers_.readRegister(kFirmwareDownloadQueueSelect, verified)) {
    return error;
  }
  const bool isEnabled = (verified & kFirmwareDownloadEnable) != 0;
  return isEnabled == enabled ? std::error_code{}
                              : std::make_error_code(std::errc::io_error);
}

std::error_code
Mt7921DeviceInitializer::waitForFirmwareState(std::uint32_t mask,
                                              std::uint32_t expected) {
  for (std::size_t poll = 0; poll < maximumFirmwarePolls_; ++poll) {
    std::uint32_t value = 0;
    if (const std::error_code error =
            registers_.readRegister(kConnectionStatusRegister, value)) {
      return error;
    }
    if ((value & mask) == expected) {
      return {};
    }
    if (poll + 1 < maximumFirmwarePolls_) {
      registers_.waitForRegisterPoll();
    }
  }
  return std::make_error_code(std::errc::timed_out);
}

std::error_code
Mt7921DeviceInitializer::fail(std::error_code error,
                              bool firmwareDownloadEnabled) noexcept {
  if (firmwareDownloadEnabled) {
    setFirmwareDownloadMode(false);
  }
  loader_.reset();
  state_ = Mt7921InitializationState::failed;
  lastError_ =
      error ? error.value() : std::make_error_code(std::errc::io_error).value();
  return error ? error : std::make_error_code(std::errc::io_error);
}

} // namespace alfa
