#include "AlfaBluetoothUserClient.h"

#include "../../Driver/Include/Mt7921BluetoothControl.hpp"
#include "../../Driver/Include/Mt7921BluetoothFirmwareStagingService.hpp"
#include "../../Driver/Include/Mt7921BluetoothHci.hpp"
#include "../../Extension/DriverKitBluetoothHciIo.hpp"
#include "AlfaBluetoothDriver.h"

#include <DriverKit/IODispatchQueue.h>
#include <DriverKit/IOLib.h>
#include <DriverKit/OSData.h>
#include <os/log.h>

#include <array>
#include <cstddef>
#include <span>
#include <system_error>
#include <vector>

namespace {

constexpr char kExternalMethodQueueName[] =
    "BluetoothUserClientExternalMethodQueue";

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
  if (error == std::errc::operation_in_progress) {
    return kIOReturnExclusiveAccess;
  }
  if (error == std::errc::operation_not_permitted) {
    return kIOReturnNotPermitted;
  }
  if (error == std::errc::operation_canceled) {
    return kIOReturnNotReady;
  }
  if (error == std::errc::timed_out) {
    return kIOReturnTimeout;
  }
  if (error == std::errc::not_connected) {
    return kIOReturnNotAttached;
  }
  if (error == std::errc::no_buffer_space) {
    return kIOReturnNoSpace;
  }
  return kIOReturnIOError;
}

kern_return_t writeOutput(IOUserClientMethodArguments *arguments,
                          std::span<const std::byte> output) {
  if (output.empty() || output.size() > arguments->structureOutputMaximumSize) {
    return kIOReturnNoSpace;
  }
  OSData *data = OSData::withBytes(output.data(), output.size());
  if (data == nullptr) {
    return kIOReturnNoMemory;
  }
  arguments->structureOutput = data;
  return kIOReturnSuccess;
}

kern_return_t handleBluetoothControl(OSObject *target, void *,
                                     IOUserClientMethodArguments *arguments) {
  auto *client = OSDynamicCast(AlfaBluetoothUserClient, target);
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
        length > alfa::kMaximumBluetoothFirmwareAppendWireSize) {
      return kIOReturnBadArgument;
    }
    input = {static_cast<const std::byte *>(bytes), length};
  }

  auto *control = static_cast<alfa::Mt7921BluetoothControl *>(
      client->ivars->driver->ivars->control);
  if (control == nullptr) {
    return kIOReturnNotReady;
  }

  std::array<std::byte, alfa::kBluetoothFirmwareStatusWireSize> status{};
  std::span<std::byte> output;
  if (arguments->selector == alfa::kBluetoothFirmwareStatusSelector) {
    if (arguments->structureOutputMaximumSize !=
        alfa::kBluetoothFirmwareStatusWireSize) {
      return kIOReturnBadArgument;
    }
    output = status;
  } else if (arguments->structureOutputMaximumSize != 0) {
    return kIOReturnBadArgument;
  }

  if (const auto error = control->handle(arguments->selector, input, output)) {
    return translateError(error);
  }
  if (!output.empty()) {
    OSData *data = OSData::withBytes(status.data(), status.size());
    if (data == nullptr) {
      return kIOReturnNoMemory;
    }
    arguments->structureOutput = data;
  }
  return kIOReturnSuccess;
}

constexpr IOUserClientMethodDispatch kBluetoothControlDispatch{
    .function = handleBluetoothControl,
    .checkCompletionExists = false,
    .checkScalarInputCount = 0,
    .checkStructureInputSize = kIOUserClientVariableStructureSize,
    .checkScalarOutputCount = 0,
    .checkStructureOutputSize = kIOUserClientVariableStructureSize,
};

kern_return_t handleBluetoothHci(OSObject *target, void *,
                                 IOUserClientMethodArguments *arguments) {
  auto *client = OSDynamicCast(AlfaBluetoothUserClient, target);
  if (client == nullptr || client->ivars == nullptr ||
      client->ivars->driver == nullptr ||
      client->ivars->driver->ivars == nullptr || arguments == nullptr) {
    return kIOReturnNotReady;
  }
  const bool cancelsEventRead =
      arguments->selector == alfa::kBluetoothHciCancelEventReadSelector;
  const bool sendsGenericCommand =
      arguments->selector == alfa::kBluetoothHciCommandSelector;
  const bool readsAcl =
      arguments->selector == alfa::kBluetoothHciReadAclSelector;
  const bool writesAcl =
      arguments->selector == alfa::kBluetoothHciWriteAclSelector;
  const bool cancelsAclRead =
      arguments->selector == alfa::kBluetoothHciCancelAclReadSelector;
  const bool acceptsInput = sendsGenericCommand || writesAcl;
  const std::size_t expectedOutputSize =
      readsAcl ? alfa::kBluetoothMaximumAclPacketWireSize
               : (cancelsEventRead || writesAcl || cancelsAclRead
                      ? 0
                      : alfa::kBluetoothMaximumHciEventWireSize);
  if (arguments->completion != nullptr ||
      arguments->structureInputDescriptor != nullptr ||
      arguments->structureOutputDescriptor != nullptr ||
      arguments->scalarInputCount != 0 || arguments->scalarOutputCount != 0 ||
      arguments->structureOutputMaximumSize != expectedOutputSize ||
      (arguments->structureInput != nullptr) != acceptsInput) {
    return kIOReturnBadArgument;
  }

  std::span<const std::byte> input;
  if (acceptsInput) {
    const std::size_t length = arguments->structureInput->getLength();
    const void *bytes = arguments->structureInput->getBytesNoCopy();
    const std::size_t maximumLength =
        sendsGenericCommand ? alfa::kBluetoothMaximumHciCommandWireSize
                            : alfa::kBluetoothMaximumAclPacketWireSize;
    if (length == 0 || bytes == nullptr || length > maximumLength) {
      return kIOReturnBadArgument;
    }
    input = {static_cast<const std::byte *>(bytes), length};
  }

  auto *driverIvars = client->ivars->driver->ivars;
  auto *staging = static_cast<alfa::Mt7921BluetoothFirmwareStagingService *>(
      driverIvars->stagingService);
  auto *transport =
      static_cast<alfa::Mt7921BluetoothUsbTransport *>(driverIvars->transport);
  auto *hciIo = static_cast<DriverKitBluetoothHciIo *>(driverIvars->hciIo);
  if (staging == nullptr || transport == nullptr || hciIo == nullptr ||
      staging->status().state !=
          alfa::Mt7921BluetoothFirmwareStagingState::initialized) {
    return kIOReturnNotReady;
  }

  if (cancelsEventRead) {
    return translateError(hciIo->cancelEventRead());
  }
  if (cancelsAclRead) {
    return translateError(hciIo->cancelAclRead());
  }
  if (writesAcl) {
    if (!alfa::Mt7921BluetoothHci::isAclPacket(input)) {
      return kIOReturnBadArgument;
    }
    return translateError(hciIo->writeAcl(input, 1000));
  }
  if (readsAcl) {
    if (const auto error = hciIo->beginAclReadOperation()) {
      return translateError(error);
    }
    struct AclReadOperationScope final {
      DriverKitBluetoothHciIo &io;
      ~AclReadOperationScope() { io.endAclReadOperation(); }
    } aclReadOperationScope{*hciIo};
    std::array<std::byte, alfa::kBluetoothMaximumAclPacketWireSize> bytes{};
    std::size_t transferred = 0;
    if (const auto error = hciIo->readAcl(bytes, transferred, 1000)) {
      return translateError(error);
    }
    return writeOutput(arguments,
                       std::span<const std::byte>(bytes).first(transferred));
  }
  if (const auto error = hciIo->beginEventOperation(
          arguments->selector == alfa::kBluetoothHciNextEventSelector)) {
    return translateError(error);
  }
  struct EventOperationScope final {
    DriverKitBluetoothHciIo &io;
    ~EventOperationScope() { io.endEventOperation(); }
  } eventOperationScope{*hciIo};

  std::optional<std::vector<std::byte>> command;
  std::uint16_t expectedOpcode = 0;
  switch (arguments->selector) {
  case alfa::kBluetoothHciResetSelector:
    expectedOpcode = alfa::Mt7921BluetoothHci::resetOpcode;
    command = alfa::Mt7921BluetoothHci::makeResetCommand();
    break;
  case alfa::kBluetoothHciReadLocalVersionSelector:
    expectedOpcode = alfa::Mt7921BluetoothHci::readLocalVersionOpcode;
    command = alfa::Mt7921BluetoothHci::makeReadLocalVersionCommand();
    break;
  case alfa::kBluetoothHciReadAddressSelector:
    expectedOpcode = alfa::Mt7921BluetoothHci::readBdAddressOpcode;
    command = alfa::Mt7921BluetoothHci::makeReadBdAddressCommand();
    break;
  case alfa::kBluetoothHciSetEventMaskSelector:
    expectedOpcode = alfa::Mt7921BluetoothHci::setEventMaskOpcode;
    command = alfa::Mt7921BluetoothHci::makeSetEventMaskCommand();
    break;
  case alfa::kBluetoothHciSetLeEventMaskSelector:
    expectedOpcode = alfa::Mt7921BluetoothHci::leSetEventMaskOpcode;
    command = alfa::Mt7921BluetoothHci::makeLeSetEventMaskCommand();
    break;
  case alfa::kBluetoothHciSetScanParametersSelector: {
    expectedOpcode = 0x200b;
    constexpr std::array parameters{
        std::byte{1}, std::byte{0x60}, std::byte{0}, std::byte{0x30},
        std::byte{0}, std::byte{0},    std::byte{0}};
    command = alfa::Mt7921BluetoothHci::makeCommand(expectedOpcode, parameters);
    break;
  }
  case alfa::kBluetoothHciStartScanSelector:
  case alfa::kBluetoothHciStopScanSelector: {
    expectedOpcode = 0x200c;
    const std::array parameters{arguments->selector ==
                                        alfa::kBluetoothHciStartScanSelector
                                    ? std::byte{1}
                                    : std::byte{0},
                                std::byte{0}};
    command = alfa::Mt7921BluetoothHci::makeCommand(expectedOpcode, parameters);
    break;
  }
  case alfa::kBluetoothHciCommandSelector: {
    const auto opcode = alfa::Mt7921BluetoothHci::commandOpcode(input);
    if (!opcode) {
      return kIOReturnBadArgument;
    }
    expectedOpcode = *opcode;
    command.emplace(input.begin(), input.end());
    break;
  }
  case alfa::kBluetoothHciNextEventSelector:
    break;
  default:
    return kIOReturnUnsupported;
  }

  if (command) {
    os_log(OS_LOG_DEFAULT,
           "AlfaBluetoothDriver: sending HCI command opcode=0x%04x bytes=%zu",
           expectedOpcode, command->size());
    if (!transport->sendHciCommand(*command)) {
      os_log(OS_LOG_DEFAULT,
             "AlfaBluetoothDriver: HCI command send failed opcode=0x%04x",
             expectedOpcode);
      return kIOReturnIOError;
    }
  }

  std::array<std::byte, alfa::kBluetoothMaximumHciEventWireSize> eventBytes{};
  std::size_t transferred = 0;
  const auto error = command
                         ? hciIo->readCommandEvent(expectedOpcode, eventBytes,
                                                   transferred, 1000)
                         : hciIo->readEvent(eventBytes, transferred, 1000);
  if (error) {
    os_log(OS_LOG_DEFAULT,
           "AlfaBluetoothDriver: HCI event read failed opcode=0x%04x "
           "error=%d",
           expectedOpcode, error.value());
    return translateError(error);
  }
  const auto packet = std::span<const std::byte>(eventBytes).first(transferred);
  if (!command) {
    return writeOutput(arguments, packet);
  }
  const auto event = alfa::Mt7921BluetoothHci::parseEvent(packet);
  if (!event || !event->status) {
    return kIOReturnIOError;
  }
  if (*event->status != 0) {
    os_log(OS_LOG_DEFAULT,
           "AlfaBluetoothDriver: HCI command rejected opcode=0x%04x "
           "status=0x%02x",
           expectedOpcode, *event->status);
    return sendsGenericCommand ? writeOutput(arguments, packet)
                               : kIOReturnIOError;
  }
  os_log(OS_LOG_DEFAULT,
         "AlfaBluetoothDriver: HCI command completed opcode=0x%04x bytes=%zu",
         expectedOpcode, transferred);
  return writeOutput(arguments, packet);
}

constexpr IOUserClientMethodDispatch kBluetoothHciDispatch{
    .function = handleBluetoothHci,
    .checkCompletionExists = false,
    .checkScalarInputCount = 0,
    .checkStructureInputSize = kIOUserClientVariableStructureSize,
    .checkScalarOutputCount = 0,
    .checkStructureOutputSize = kIOUserClientVariableStructureSize,
};

} // namespace

kern_return_t IMPL(AlfaBluetoothUserClient, Start) {
  kern_return_t result = Start(provider, SUPERDISPATCH);
  if (result != kIOReturnSuccess) {
    return result;
  }
  auto *driver = OSDynamicCast(AlfaBluetoothDriver, provider);
  if (driver == nullptr || driver->ivars == nullptr ||
      driver->ivars->control == nullptr) {
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNotReady;
  }
  IODispatchQueue *externalMethodQueue = nullptr;
  result = IODispatchQueue::Create(kExternalMethodQueueName, 0, 0,
                                   &externalMethodQueue);
  if (result == kIOReturnSuccess && externalMethodQueue != nullptr) {
    result = SetDispatchQueue(kIOUserClientQueueNameExternalMethod,
                              externalMethodQueue);
  }
  OSSafeReleaseNULL(externalMethodQueue);
  if (result != kIOReturnSuccess) {
    Stop(provider, SUPERDISPATCH);
    return result;
  }
  ivars = IONewZero(AlfaBluetoothUserClient_IVars, 1);
  if (ivars == nullptr) {
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNoMemory;
  }
  ivars->driver = driver;
  return kIOReturnSuccess;
}

kern_return_t IMPL(AlfaBluetoothUserClient, Stop) {
  if (ivars != nullptr) {
    ivars->driver = nullptr;
  }
  IOSafeDeleteNULL(ivars, AlfaBluetoothUserClient_IVars, 1);
  return Stop(provider, SUPERDISPATCH);
}

kern_return_t AlfaBluetoothUserClient::ExternalMethod(
    uint64_t selector, IOUserClientMethodArguments *arguments,
    const IOUserClientMethodDispatch *, OSObject *, void *) {
  if (arguments == nullptr ||
      arguments->version != kIOUserClientMethodArgumentsCurrentVersion ||
      arguments->selector != selector ||
      selector < alfa::kBluetoothFirmwareBeginSelector ||
      selector > alfa::kBluetoothMaximumSelector) {
    return kIOReturnBadArgument;
  }
  const auto *dispatch = selector <= alfa::kBluetoothFirmwareStatusSelector
                             ? &kBluetoothControlDispatch
                             : &kBluetoothHciDispatch;
  return super::ExternalMethod(selector, arguments, dispatch, this, nullptr);
}
