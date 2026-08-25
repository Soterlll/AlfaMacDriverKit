#include "AlfaDiagnosticUserClient.h"

#include "../Driver/Include/Mt7921CaptureControl.hpp"
#include "../Driver/Include/Mt7921DiagnosticRuntime.hpp"
#include "../Driver/Include/Mt7921FirmwareControl.hpp"
#include "../Driver/Include/Mt7921InjectionControl.hpp"
#include "../Driver/Include/Mt7921RadioControl.hpp"
#include "../Driver/Include/Mt7921StationControl.hpp"
#include "../Driver/Include/StationConnectionControl.hpp"
#include "AlfaUsbDriver.h"
#include "DriverKitDataPacketSink.hpp"

#include <DriverKit/IOLib.h>
#include <DriverKit/IOMemoryDescriptor.h>
#include <DriverKit/IOMemoryMap.h>
#include <DriverKit/OSData.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <system_error>
#include <vector>

namespace {

kern_return_t translateError(const std::error_code &error) noexcept {
  if (!error) {
    return kIOReturnSuccess;
  }
  if (error == std::errc::function_not_supported) {
    return kIOReturnUnsupported;
  }
  if (error == std::errc::invalid_argument ||
      error == std::errc::message_size) {
    return kIOReturnBadArgument;
  }
  if (error == std::errc::timed_out) {
    return kIOReturnTimeout;
  }
  if (error == std::errc::not_connected) {
    return kIOReturnNotAttached;
  }
  if (error == std::errc::operation_canceled) {
    return kIOReturnNotReady;
  }
  if (error == std::errc::operation_in_progress) {
    return kIOReturnExclusiveAccess;
  }
  if (error == std::errc::operation_not_permitted) {
    return kIOReturnNotPermitted;
  }
  if (error == std::errc::permission_denied) {
    return kIOReturnNotPermitted;
  }
  if (error == std::errc::resource_unavailable_try_again) {
    return kIOReturnNotReady;
  }
  if (error == std::errc::no_buffer_space) {
    return kIOReturnNoSpace;
  }
  if (error == std::errc::state_not_recoverable) {
    return kIOReturnNotReady;
  }
  return kIOReturnIOError;
}

kern_return_t writeStructureOutput(IOUserClientMethodArguments *arguments,
                                   std::span<const std::byte> output) noexcept {
  if (arguments == nullptr ||
      output.size() > arguments->structureOutputMaximumSize) {
    return kIOReturnNoSpace;
  }
  if (arguments->structureOutputDescriptor == nullptr) {
    OSData *data = OSData::withBytes(output.data(), output.size());
    if (data == nullptr) {
      return kIOReturnNoMemory;
    }
    arguments->structureOutput = data;
    return kIOReturnSuccess;
  }

  uint64_t descriptorLength = 0;
  kern_return_t result =
      arguments->structureOutputDescriptor->GetLength(&descriptorLength);
  if (result != kIOReturnSuccess) {
    return result;
  }
  if (descriptorLength < output.size()) {
    return kIOReturnNoSpace;
  }

  IOMemoryMap *mapping = nullptr;
  result = arguments->structureOutputDescriptor->CreateMapping(
      0, 0, 0, static_cast<uint64_t>(output.size()), 0, &mapping);
  if (result != kIOReturnSuccess || mapping == nullptr) {
    OSSafeReleaseNULL(mapping);
    return result == kIOReturnSuccess ? kIOReturnNoMemory : result;
  }
  const uint64_t address = mapping->GetAddress();
  const uint64_t mappedLength = mapping->GetLength();
  if (address == 0 || mappedLength < output.size()) {
    OSSafeReleaseNULL(mapping);
    return kIOReturnNoSpace;
  }

  std::memcpy(reinterpret_cast<void *>(static_cast<std::uintptr_t>(address)),
              output.data(), output.size());
  OSSafeReleaseNULL(mapping);
  arguments->structureOutputMaximumSize = output.size();
  return kIOReturnSuccess;
}

kern_return_t handleDiagnosticSnapshot(OSObject *target, void *,
                                       IOUserClientMethodArguments *arguments) {
  auto *client = OSDynamicCast(AlfaDiagnosticUserClient, target);
  if (client == nullptr || client->ivars == nullptr ||
      client->ivars->driver == nullptr ||
      client->ivars->driver->ivars == nullptr || arguments == nullptr) {
    return kIOReturnNotReady;
  }
  if (arguments->completion != nullptr ||
      arguments->structureInput != nullptr ||
      arguments->structureInputDescriptor != nullptr ||
      arguments->structureOutputDescriptor != nullptr) {
    return kIOReturnBadArgument;
  }

  auto *runtime = static_cast<alfa::Mt7921DiagnosticRuntime *>(
      client->ivars->driver->ivars->diagnosticRuntime);
  if (runtime == nullptr) {
    return kIOReturnNotReady;
  }

  std::array<std::byte, alfa::kDiagnosticWireSize> output{};
  const alfa::DiagnosticRequestShape request{
      .selector = arguments->selector,
      .scalarInputCount = arguments->scalarInputCount,
      .structureInputSize = 0,
      .scalarOutputCount = arguments->scalarOutputCount,
  };
  if (const auto error = runtime->handle(request, output)) {
    return translateError(error);
  }

  OSData *data = OSData::withBytes(output.data(), output.size());
  if (data == nullptr) {
    return kIOReturnNoMemory;
  }
  arguments->structureOutput = data;
  return kIOReturnSuccess;
}

constexpr IOUserClientMethodDispatch kDiagnosticDispatch{
    .function = handleDiagnosticSnapshot,
    .checkCompletionExists = false,
    .checkScalarInputCount = 0,
    .checkStructureInputSize = 0,
    .checkScalarOutputCount = 0,
    .checkStructureOutputSize = alfa::kDiagnosticWireSize,
};

kern_return_t
handleDataPacketSinkDiagnostics(OSObject *target, void *,
                                IOUserClientMethodArguments *arguments) {
  auto *client = OSDynamicCast(AlfaDiagnosticUserClient, target);
  if (client == nullptr || client->ivars == nullptr ||
      client->ivars->driver == nullptr ||
      client->ivars->driver->ivars == nullptr || arguments == nullptr ||
      arguments->completion != nullptr ||
      arguments->structureInput != nullptr ||
      arguments->structureInputDescriptor != nullptr ||
      arguments->structureOutputDescriptor != nullptr ||
      arguments->scalarInputCount != 0 || arguments->scalarOutputCount != 0 ||
      arguments->structureOutputMaximumSize !=
          kDataPacketSinkDiagnosticsWireSize) {
    return kIOReturnBadArgument;
  }
  auto *sink = static_cast<DriverKitDataPacketSink *>(
      client->ivars->driver->ivars->dataPacketSink);
  if (sink == nullptr) {
    return kIOReturnNotReady;
  }
  const auto snapshot = sink->diagnostics();
  OSData *data = OSData::withBytes(&snapshot, sizeof(snapshot));
  if (data == nullptr) {
    return kIOReturnNoMemory;
  }
  arguments->structureOutput = data;
  return kIOReturnSuccess;
}

constexpr IOUserClientMethodDispatch kDataPacketSinkDiagnosticsDispatch{
    .function = handleDataPacketSinkDiagnostics,
    .checkCompletionExists = false,
    .checkScalarInputCount = 0,
    .checkStructureInputSize = 0,
    .checkScalarOutputCount = 0,
    .checkStructureOutputSize = kDataPacketSinkDiagnosticsWireSize,
};

kern_return_t handleFirmwareControl(OSObject *target, void *,
                                    IOUserClientMethodArguments *arguments) {
  auto *client = OSDynamicCast(AlfaDiagnosticUserClient, target);
  if (client == nullptr || client->ivars == nullptr ||
      client->ivars->driver == nullptr ||
      client->ivars->driver->ivars == nullptr || arguments == nullptr) {
    return kIOReturnNotReady;
  }
  if (arguments->completion != nullptr ||
      arguments->structureInputDescriptor != nullptr ||
      arguments->structureOutputDescriptor != nullptr ||
      arguments->scalarInputCount != 0 || arguments->scalarOutputCount != 0) {
    return kIOReturnBadArgument;
  }

  std::span<const std::byte> input;
  if (arguments->structureInput != nullptr) {
    const std::size_t length = arguments->structureInput->getLength();
    const void *bytes = arguments->structureInput->getBytesNoCopy();
    if (length == 0 || bytes == nullptr ||
        length > alfa::kMaximumFirmwareAppendWireSize) {
      return kIOReturnBadArgument;
    }
    input = {static_cast<const std::byte *>(bytes), length};
  }

  auto *control = static_cast<alfa::Mt7921FirmwareControl *>(
      client->ivars->driver->ivars->firmwareControl);
  if (control == nullptr) {
    return kIOReturnNotReady;
  }

  std::array<std::byte, alfa::kFirmwareStatusWireSize> status{};
  std::span<std::byte> output;
  if (arguments->selector == alfa::kFirmwareStatusSelector) {
    if (arguments->structureOutputMaximumSize !=
        alfa::kFirmwareStatusWireSize) {
      return kIOReturnBadArgument;
    }
    output = status;
  } else if (arguments->structureOutputMaximumSize != 0) {
    return kIOReturnBadArgument;
  }

  if (const auto error = control->handle(arguments->selector, input, output)) {
    return translateError(error);
  }
  if (arguments->selector == alfa::kFirmwareStatusSelector) {
    OSData *data = OSData::withBytes(status.data(), status.size());
    if (data == nullptr) {
      return kIOReturnNoMemory;
    }
    arguments->structureOutput = data;
  }
  return kIOReturnSuccess;
}

constexpr IOUserClientMethodDispatch kFirmwareDispatch{
    .function = handleFirmwareControl,
    .checkCompletionExists = false,
    .checkScalarInputCount = 0,
    .checkStructureInputSize = kIOUserClientVariableStructureSize,
    .checkScalarOutputCount = 0,
    .checkStructureOutputSize = kIOUserClientVariableStructureSize,
};

kern_return_t handleRadioControl(OSObject *target, void *,
                                 IOUserClientMethodArguments *arguments) {
  auto *client = OSDynamicCast(AlfaDiagnosticUserClient, target);
  if (client == nullptr || client->ivars == nullptr ||
      client->ivars->driver == nullptr ||
      client->ivars->driver->ivars == nullptr || arguments == nullptr) {
    return kIOReturnNotReady;
  }
  if (arguments->completion != nullptr ||
      arguments->structureInputDescriptor != nullptr ||
      arguments->structureOutputDescriptor != nullptr ||
      arguments->scalarInputCount != 0 || arguments->scalarOutputCount != 0) {
    return kIOReturnBadArgument;
  }

  std::span<const std::byte> input;
  if (arguments->structureInput != nullptr) {
    const std::size_t length = arguments->structureInput->getLength();
    const void *bytes = arguments->structureInput->getBytesNoCopy();
    if (length == 0 || bytes == nullptr ||
        length > alfa::kMaximumRadioInitializeWireSize) {
      return kIOReturnBadArgument;
    }
    input = {static_cast<const std::byte *>(bytes), length};
  }

  auto *control = static_cast<alfa::Mt7921RadioControl *>(
      client->ivars->driver->ivars->radioControl);
  if (control == nullptr) {
    return kIOReturnNotReady;
  }

  std::array<std::byte, alfa::kRadioChannelsWireSize> radioOutput{};
  std::span<std::byte> output;
  if (arguments->selector == alfa::kRadioStatusSelector) {
    if (arguments->structureOutputMaximumSize != alfa::kRadioStatusWireSize) {
      return kIOReturnBadArgument;
    }
    output =
        std::span<std::byte>(radioOutput).first(alfa::kRadioStatusWireSize);
  } else if (arguments->selector == alfa::kRadioChannelsSelector) {
    if (arguments->structureOutputMaximumSize != alfa::kRadioChannelsWireSize) {
      return kIOReturnBadArgument;
    }
    output = radioOutput;
  } else if (arguments->structureOutputMaximumSize != 0) {
    return kIOReturnBadArgument;
  }

  if (const auto error = control->handle(arguments->selector, input, output)) {
    return translateError(error);
  }
  if (!output.empty()) {
    OSData *data = OSData::withBytes(radioOutput.data(), output.size());
    if (data == nullptr) {
      return kIOReturnNoMemory;
    }
    arguments->structureOutput = data;
  }
  return kIOReturnSuccess;
}

constexpr IOUserClientMethodDispatch kRadioDispatch{
    .function = handleRadioControl,
    .checkCompletionExists = false,
    .checkScalarInputCount = 0,
    .checkStructureInputSize = kIOUserClientVariableStructureSize,
    .checkScalarOutputCount = 0,
    .checkStructureOutputSize = kIOUserClientVariableStructureSize,
};

kern_return_t handleStationControl(OSObject *target, void *,
                                   IOUserClientMethodArguments *arguments) {
  auto *client = OSDynamicCast(AlfaDiagnosticUserClient, target);
  if (client == nullptr || client->ivars == nullptr ||
      client->ivars->driver == nullptr ||
      client->ivars->driver->ivars == nullptr || arguments == nullptr) {
    return kIOReturnNotReady;
  }
  if (arguments->completion != nullptr ||
      arguments->structureInput != nullptr ||
      arguments->structureInputDescriptor != nullptr ||
      arguments->structureOutputDescriptor != nullptr ||
      arguments->scalarInputCount != 0 || arguments->scalarOutputCount != 0 ||
      arguments->structureOutputMaximumSize !=
          alfa::kStationCapabilitiesWireSize) {
    return kIOReturnBadArgument;
  }

  auto *control = static_cast<alfa::Mt7921StationControl *>(
      client->ivars->driver->ivars->stationControl);
  if (control == nullptr) {
    return kIOReturnNotReady;
  }

  std::array<std::byte, alfa::kStationCapabilitiesWireSize> output{};
  if (const auto error = control->handle(arguments->selector, {}, output)) {
    return translateError(error);
  }
  OSData *data = OSData::withBytes(output.data(), output.size());
  if (data == nullptr) {
    return kIOReturnNoMemory;
  }
  arguments->structureOutput = data;
  return kIOReturnSuccess;
}

constexpr IOUserClientMethodDispatch kStationDispatch{
    .function = handleStationControl,
    .checkCompletionExists = false,
    .checkScalarInputCount = 0,
    .checkStructureInputSize = 0,
    .checkScalarOutputCount = 0,
    .checkStructureOutputSize = alfa::kStationCapabilitiesWireSize,
};

kern_return_t
handleStationConnectionControl(OSObject *target, void *,
                               IOUserClientMethodArguments *arguments) {
  auto *client = OSDynamicCast(AlfaDiagnosticUserClient, target);
  if (client == nullptr || client->ivars == nullptr ||
      client->ivars->driver == nullptr ||
      client->ivars->driver->ivars == nullptr || arguments == nullptr) {
    return kIOReturnNotReady;
  }
  if (arguments->completion != nullptr ||
      arguments->structureInputDescriptor != nullptr ||
      arguments->scalarInputCount != 0 || arguments->scalarOutputCount != 0) {
    return kIOReturnBadArgument;
  }

  std::size_t maximumInputSize = 0;
  std::size_t requiredOutputSize = 0;
  bool variableOutputSize = false;
  switch (arguments->selector) {
  case alfa::kStationConnectSelector:
    maximumInputSize = alfa::kMaximumStationConnectRequestWireSize;
    break;
  case alfa::kStationStatusSelector:
    requiredOutputSize = alfa::kStationOperationStatusWireSize;
    break;
  case alfa::kStationDisconnectSelector:
    break;
  case alfa::kStationNextEapolSelector:
    requiredOutputSize = alfa::kMaximumStationEapolWireSize;
    variableOutputSize = true;
    break;
  case alfa::kStationTransmitEapolSelector:
    maximumInputSize = 8 + alfa::kMaximumStationEapolFrameSize;
    break;
  case alfa::kStationInstallKeysSelector:
    maximumInputSize = alfa::kStationKeyRequestWireSize;
    break;
  case alfa::kStationSecurePortSelector:
    break;
  case alfa::kStationSecurityProfileSelector:
    requiredOutputSize = alfa::kStationSecurityProfileWireSize;
    break;
  case alfa::kStationReplaceGroupKeySelector:
    maximumInputSize = alfa::kStationGroupKeyRequestWireSize;
    break;
  default:
    return kIOReturnUnsupported;
  }

  const bool expectsInput = maximumInputSize != 0;
  if (expectsInput != (arguments->structureInput != nullptr)) {
    return kIOReturnBadArgument;
  }
  std::span<const std::byte> input;
  if (arguments->structureInput != nullptr) {
    const std::size_t length = arguments->structureInput->getLength();
    const void *bytes = arguments->structureInput->getBytesNoCopy();
    if (length == 0 || length > maximumInputSize || bytes == nullptr ||
        (arguments->selector == alfa::kStationInstallKeysSelector &&
         length != alfa::kStationKeyRequestWireSize) ||
        (arguments->selector == alfa::kStationReplaceGroupKeySelector &&
         length != alfa::kStationGroupKeyRequestWireSize)) {
      return kIOReturnBadArgument;
    }
    input = {static_cast<const std::byte *>(bytes), length};
  }

  if (variableOutputSize) {
    if (arguments->structureOutputMaximumSize < requiredOutputSize) {
      return kIOReturnBadArgument;
    }
  } else if (arguments->structureOutputMaximumSize != requiredOutputSize) {
    return kIOReturnBadArgument;
  }

  auto *control = static_cast<alfa::StationConnectionControl *>(
      client->ivars->driver->ivars->stationConnectionControl);
  if (control == nullptr) {
    return kIOReturnNotReady;
  }

  std::vector<std::byte> output;
  std::error_code error;
  if (arguments->selector == alfa::kStationInstallKeysSelector ||
      arguments->selector == alfa::kStationReplaceGroupKeySelector) {
    std::array<std::byte, alfa::kStationKeyRequestWireSize> secretInput{};
    std::copy(input.begin(), input.end(), secretInput.begin());
    error = control->handle(
        arguments->selector,
        std::span<const std::byte>(secretInput.data(), input.size()), output);
    alfa::secureZero(secretInput);
  } else {
    error = control->handle(arguments->selector, input, output);
  }
  if (error) {
    return translateError(error);
  }
  if (output.empty()) {
    return kIOReturnSuccess;
  }
  return writeStructureOutput(arguments, output);
}

constexpr IOUserClientMethodDispatch kStationConnectionDispatch{
    .function = handleStationConnectionControl,
    .checkCompletionExists = false,
    .checkScalarInputCount = 0,
    .checkStructureInputSize = kIOUserClientVariableStructureSize,
    .checkScalarOutputCount = 0,
    .checkStructureOutputSize = kIOUserClientVariableStructureSize,
};

kern_return_t handleCaptureControl(OSObject *target, void *,
                                   IOUserClientMethodArguments *arguments) {
  auto *client = OSDynamicCast(AlfaDiagnosticUserClient, target);
  if (client == nullptr || client->ivars == nullptr ||
      client->ivars->driver == nullptr ||
      client->ivars->driver->ivars == nullptr || arguments == nullptr) {
    return kIOReturnNotReady;
  }
  if (arguments->completion != nullptr ||
      arguments->structureInput != nullptr ||
      arguments->structureInputDescriptor != nullptr ||
      arguments->scalarInputCount != 0 || arguments->scalarOutputCount != 0) {
    return kIOReturnBadArgument;
  }

  std::size_t requiredMaximum = 0;
  switch (arguments->selector) {
  case alfa::kCaptureNextSelector:
    requiredMaximum = alfa::kMaximumCapturePacketWireSize;
    break;
  case alfa::kScanSnapshotSelector:
    requiredMaximum = alfa::kMaximumScanSnapshotWireSize;
    break;
  case alfa::kCaptureStatisticsSelector:
    requiredMaximum = alfa::kCaptureStatisticsWireSize;
    break;
  case alfa::kRxPhyDiagnosticsSelector:
    requiredMaximum = alfa::kRxPhyDiagnosticsWireSize;
    break;
  case alfa::kStationBssRlmDiagnosticsSelector:
    requiredMaximum = alfa::kStationBssRlmDiagnosticsWireSize;
    break;
  case alfa::kRadioChannelCommandDiagnosticsSelector:
    requiredMaximum = alfa::kRadioChannelCommandDiagnosticsWireSize;
    break;
  case alfa::kBlockAckDiagnosticsSelector:
    requiredMaximum = alfa::kBlockAckDiagnosticsWireSize;
    break;
  default:
    return kIOReturnUnsupported;
  }
  if (arguments->structureOutputMaximumSize < requiredMaximum) {
    return kIOReturnBadArgument;
  }

  auto *control = static_cast<alfa::Mt7921CaptureControl *>(
      client->ivars->driver->ivars->captureControl);
  if (control == nullptr) {
    return kIOReturnNotReady;
  }
  std::vector<std::byte> output;
  if (const auto error = control->handle(arguments->selector, {}, output)) {
    return translateError(error);
  }
  return writeStructureOutput(arguments, output);
}

constexpr IOUserClientMethodDispatch kCaptureDispatch{
    .function = handleCaptureControl,
    .checkCompletionExists = false,
    .checkScalarInputCount = 0,
    .checkStructureInputSize = 0,
    .checkScalarOutputCount = 0,
    .checkStructureOutputSize = kIOUserClientVariableStructureSize,
};

kern_return_t handleInjectionControl(OSObject *target, void *,
                                     IOUserClientMethodArguments *arguments) {
  auto *client = OSDynamicCast(AlfaDiagnosticUserClient, target);
  if (client == nullptr || client->ivars == nullptr ||
      client->ivars->driver == nullptr ||
      client->ivars->driver->ivars == nullptr || arguments == nullptr) {
    return kIOReturnNotReady;
  }
  if (arguments->completion != nullptr ||
      arguments->structureInputDescriptor != nullptr ||
      arguments->structureOutputDescriptor != nullptr ||
      arguments->scalarInputCount != 0 || arguments->scalarOutputCount != 0) {
    return kIOReturnBadArgument;
  }

  std::span<const std::byte> input;
  if (arguments->structureInput != nullptr) {
    const std::size_t length = arguments->structureInput->getLength();
    const void *bytes = arguments->structureInput->getBytesNoCopy();
    if (length == 0 || bytes == nullptr ||
        length > alfa::kMaximumInjectionRequestWireSize) {
      return kIOReturnBadArgument;
    }
    input = {static_cast<const std::byte *>(bytes), length};
  }

  std::size_t outputSize = 0;
  switch (arguments->selector) {
  case alfa::kInjectionSubmitSelector:
    outputSize = alfa::kInjectionReceiptWireSize;
    break;
  case alfa::kInjectionStatisticsSelector:
    outputSize = alfa::kInjectionStatisticsWireSize;
    break;
  case alfa::kInjectionTxStatusSelector:
    outputSize = alfa::kInjectionTxStatusWireSize;
    break;
  default:
    return kIOReturnUnsupported;
  }
  if (arguments->structureOutputMaximumSize != outputSize) {
    return kIOReturnBadArgument;
  }

  auto *control = static_cast<alfa::Mt7921InjectionControl *>(
      client->ivars->driver->ivars->injectionControl);
  if (control == nullptr) {
    return kIOReturnNotReady;
  }
  std::array<std::byte, alfa::kInjectionStatisticsWireSize> output{};
  if (const auto error =
          control->handle(arguments->selector, input,
                          std::span<std::byte>(output).first(outputSize))) {
    return translateError(error);
  }
  OSData *data = OSData::withBytes(output.data(), outputSize);
  if (data == nullptr) {
    return kIOReturnNoMemory;
  }
  arguments->structureOutput = data;
  return kIOReturnSuccess;
}

constexpr IOUserClientMethodDispatch kInjectionDispatch{
    .function = handleInjectionControl,
    .checkCompletionExists = false,
    .checkScalarInputCount = 0,
    .checkStructureInputSize = kIOUserClientVariableStructureSize,
    .checkScalarOutputCount = 0,
    .checkStructureOutputSize = kIOUserClientVariableStructureSize,
};

} // namespace

kern_return_t IMPL(AlfaDiagnosticUserClient, Start) {
  kern_return_t result = Start(provider, SUPERDISPATCH);
  if (result != kIOReturnSuccess) {
    return result;
  }

  auto *driver = OSDynamicCast(AlfaUsbDriver, provider);
  if (driver == nullptr || driver->ivars == nullptr ||
      driver->ivars->diagnosticRuntime == nullptr ||
      driver->ivars->firmwareControl == nullptr ||
      driver->ivars->radioControl == nullptr ||
      driver->ivars->captureControl == nullptr ||
      driver->ivars->injectionControl == nullptr ||
      driver->ivars->stationControl == nullptr ||
      driver->ivars->stationConnectionControl == nullptr ||
      driver->ivars->dataPacketSink == nullptr) {
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNotReady;
  }

  ivars = IONewZero(AlfaDiagnosticUserClient_IVars, 1);
  if (ivars == nullptr) {
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNoMemory;
  }
  ivars->driver = driver;
  return kIOReturnSuccess;
}

kern_return_t IMPL(AlfaDiagnosticUserClient, Stop) {
  if (ivars != nullptr) {
    ivars->driver = nullptr;
  }
  IOSafeDeleteNULL(ivars, AlfaDiagnosticUserClient_IVars, 1);
  return Stop(provider, SUPERDISPATCH);
}

kern_return_t AlfaDiagnosticUserClient::ExternalMethod(
    uint64_t selector, IOUserClientMethodArguments *arguments,
    const IOUserClientMethodDispatch *, OSObject *, void *) {
  if (arguments == nullptr) {
    return kIOReturnBadArgument;
  }
  if (arguments->version != kIOUserClientMethodArgumentsCurrentVersion ||
      arguments->selector != selector) {
    return kIOReturnBadArgument;
  }

  if (selector != alfa::kCollectDiagnosticSnapshotSelector) {
    if (selector >= alfa::kFirmwareBeginSelector &&
        selector <= alfa::kFirmwareAdoptSelector) {
      return super::ExternalMethod(selector, arguments, &kFirmwareDispatch,
                                   this, nullptr);
    }
    if (selector >= alfa::kRadioInitializeSelector &&
        selector <= alfa::kRadioStatusSelector) {
      return super::ExternalMethod(selector, arguments, &kRadioDispatch, this,
                                   nullptr);
    }
    if (selector == alfa::kRadioChannelsSelector) {
      return super::ExternalMethod(selector, arguments, &kRadioDispatch, this,
                                   nullptr);
    }
    if (selector >= alfa::kCaptureNextSelector &&
        selector <= alfa::kCaptureStatisticsSelector) {
      return super::ExternalMethod(selector, arguments, &kCaptureDispatch, this,
                                   nullptr);
    }
    if (selector == alfa::kRxPhyDiagnosticsSelector ||
        selector == alfa::kStationBssRlmDiagnosticsSelector ||
        selector == alfa::kRadioChannelCommandDiagnosticsSelector ||
        selector == alfa::kBlockAckDiagnosticsSelector) {
      return super::ExternalMethod(selector, arguments, &kCaptureDispatch, this,
                                   nullptr);
    }
    if (selector == alfa::kInjectionSubmitSelector ||
        selector == alfa::kInjectionStatisticsSelector ||
        selector == alfa::kInjectionTxStatusSelector) {
      return super::ExternalMethod(selector, arguments, &kInjectionDispatch,
                                   this, nullptr);
    }
    if (selector == alfa::kStationCapabilitiesSelector) {
      return super::ExternalMethod(selector, arguments, &kStationDispatch, this,
                                   nullptr);
    }
    if (selector >= alfa::kStationConnectSelector &&
        selector <= alfa::kStationReplaceGroupKeySelector) {
      return super::ExternalMethod(selector, arguments,
                                   &kStationConnectionDispatch, this, nullptr);
    }
    if (selector == kDataPacketSinkDiagnosticsSelector) {
      return super::ExternalMethod(selector, arguments,
                                   &kDataPacketSinkDiagnosticsDispatch, this,
                                   nullptr);
    }
    return kIOReturnUnsupported;
  }
  return super::ExternalMethod(selector, arguments, &kDiagnosticDispatch, this,
                               nullptr);
}
