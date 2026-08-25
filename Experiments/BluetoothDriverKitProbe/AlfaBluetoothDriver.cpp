#include "AlfaBluetoothDriver.h"

#include "../../Driver/Include/Mt7921BluetoothControl.hpp"
#include "../../Driver/Include/Mt7921BluetoothFirmwareStagingService.hpp"
#include "../../Driver/Include/Mt7921BluetoothUsbTransport.hpp"
#include "../../Extension/DriverKitBluetoothInterfaceInspector.hpp"
#include "../../Extension/DriverKitBluetoothFirmwareTiming.hpp"
#include "../../Extension/DriverKitBluetoothHciIo.hpp"
#include "../../Extension/DriverKitBluetoothUsbIo.hpp"

#include <DriverKit/IOLib.h>
#include <DriverKit/IOUserClient.h>
#include <USBDriverKit/IOUSBHostInterface.h>
#include <os/log.h>

#include <new>

namespace {

constexpr char kBluetoothDriverServiceName[] =
    "com.MohallabKanan.AlfaMacDriver.AlfaBluetoothDriver";
constexpr std::uint32_t kDeviceIdentifierRegister = 0x70010200;
constexpr std::uint32_t kFirmwareVersionRegister = 0x80021004;
constexpr std::uint32_t kFirmwareFlavorRegister = 0x70010020;
constexpr std::uint32_t kSupportedDeviceIdentifier = 0x00007961;

void releaseCore(AlfaBluetoothDriver_IVars *ivars) noexcept {
  if (ivars == nullptr) {
    return;
  }
  auto *staging = static_cast<alfa::Mt7921BluetoothFirmwareStagingService *>(
      ivars->stagingService);
  if (staging != nullptr) {
    staging->cancel();
  }
  delete static_cast<DriverKitBluetoothHciIo *>(ivars->hciIo);
  delete static_cast<alfa::Mt7921BluetoothControl *>(ivars->control);
  delete staging;
  delete static_cast<alfa::Mt7921BluetoothInitializer *>(ivars->initializer);
  delete static_cast<DriverKitBluetoothFirmwareTiming *>(ivars->timing);
  delete static_cast<alfa::Mt7921BluetoothUsbTransport *>(ivars->transport);
  delete static_cast<DriverKitBluetoothUsbIo *>(ivars->usbIo);
  ivars->control = nullptr;
  ivars->hciIo = nullptr;
  ivars->stagingService = nullptr;
  ivars->initializer = nullptr;
  ivars->timing = nullptr;
  ivars->transport = nullptr;
  ivars->usbIo = nullptr;
}

} // namespace

kern_return_t IMPL(AlfaBluetoothDriver, Start) {
  kern_return_t result = Start(provider, SUPERDISPATCH);
  if (result != kIOReturnSuccess) {
    os_log(OS_LOG_DEFAULT, "AlfaBluetoothDriver: superclass Start failed: 0x%x",
           result);
    return result;
  }

  IOUSBHostInterface *usbInterface =
      OSDynamicCast(IOUSBHostInterface, provider);
  if (usbInterface == nullptr) {
    Stop(provider, SUPERDISPATCH);
    return kIOReturnBadArgument;
  }

  result = usbInterface->Open(this, 0, nullptr);
  if (result != kIOReturnSuccess) {
    os_log(OS_LOG_DEFAULT,
           "AlfaBluetoothDriver: unable to open USB interface: 0x%x", result);
    Stop(provider, SUPERDISPATCH);
    return result;
  }

  const auto endpointLayout =
      DriverKitBluetoothInterfaceInspector::inspect(*usbInterface);
  if (!endpointLayout) {
    os_log(OS_LOG_DEFAULT,
           "AlfaBluetoothDriver: rejected unexpected USB interface");
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnUnsupported;
  }

  ivars = IONewZero(AlfaBluetoothDriver_IVars, 1);
  if (ivars == nullptr) {
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNoMemory;
  }

  auto *usbIo = new (std::nothrow) DriverKitBluetoothUsbIo(*usbInterface);
  auto *transport = usbIo == nullptr
                        ? nullptr
                        : new (std::nothrow)
                              alfa::Mt7921BluetoothUsbTransport(*usbIo);
  auto *timing = transport == nullptr
                     ? nullptr
                     : new (std::nothrow) DriverKitBluetoothFirmwareTiming();
  auto *initializer =
      timing == nullptr
          ? nullptr
          : new (std::nothrow)
                alfa::Mt7921BluetoothInitializer(*transport, *timing);
  auto *stagingService =
      initializer == nullptr
          ? nullptr
          : new (std::nothrow) alfa::Mt7921BluetoothFirmwareStagingService(
                *initializer);
  auto *control = stagingService == nullptr
                      ? nullptr
                      : new (std::nothrow)
                            alfa::Mt7921BluetoothControl(*stagingService);
  OSAction *eventReadTimerAction = nullptr;
  if (control != nullptr) {
    result = CreateActionBluetoothEventReadTimerOccurred(
        0, &eventReadTimerAction);
  }
  auto *hciIo = control == nullptr || result != kIOReturnSuccess
                    ? nullptr
                    : new (std::nothrow) DriverKitBluetoothHciIo(
                          *this, *usbInterface, endpointLayout->eventIn,
                          endpointLayout->aclIn, endpointLayout->aclOut,
                          eventReadTimerAction);
  OSSafeReleaseNULL(eventReadTimerAction);
  ivars->usbIo = usbIo;
  ivars->transport = transport;
  ivars->timing = timing;
  ivars->initializer = initializer;
  ivars->stagingService = stagingService;
  ivars->control = control;
  ivars->hciIo = hciIo;
  if (hciIo == nullptr || hciIo->initialize()) {
    releaseCore(ivars);
    IOSafeDeleteNULL(ivars, AlfaBluetoothDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return result == kIOReturnSuccess ? kIOReturnNoMemory : result;
  }

  const auto deviceIdentifier =
      transport->readRegister(kDeviceIdentifierRegister);
  const auto firmwareVersion =
      transport->readRegister(kFirmwareVersionRegister);
  const auto firmwareFlavor = transport->readRegister(kFirmwareFlavorRegister);
  if (!deviceIdentifier || !firmwareVersion || !firmwareFlavor) {
    os_log(OS_LOG_DEFAULT,
           "AlfaBluetoothDriver: read-only identity probe failed");
    releaseCore(ivars);
    IOSafeDeleteNULL(ivars, AlfaBluetoothDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnIOError;
  }
  if (*deviceIdentifier != kSupportedDeviceIdentifier) {
    os_log(OS_LOG_DEFAULT,
           "AlfaBluetoothDriver: unsupported device identifier: 0x%08x",
           *deviceIdentifier);
    releaseCore(ivars);
    IOSafeDeleteNULL(ivars, AlfaBluetoothDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnUnsupported;
  }

  ivars->deviceIdentifier = *deviceIdentifier;
  ivars->firmwareVersion = *firmwareVersion;
  ivars->firmwareFlavor = *firmwareFlavor;
  ivars->eventInEndpoint = endpointLayout->eventIn;
  ivars->aclInEndpoint = endpointLayout->aclIn;
  ivars->aclOutEndpoint = endpointLayout->aclOut;

  result = SetName(kBluetoothDriverServiceName);
  if (result == kIOReturnSuccess) {
    result = RegisterService();
  }
  if (result != kIOReturnSuccess) {
    os_log(OS_LOG_DEFAULT,
           "AlfaBluetoothDriver: service registration failed: 0x%x", result);
    releaseCore(ivars);
    IOSafeDeleteNULL(ivars, AlfaBluetoothDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return result;
  }

  os_log(OS_LOG_DEFAULT,
         "AlfaBluetoothDriver: firmware control ready id=0x%08x fw=0x%08x "
         "flavor=0x%08x event=0x%02x acl-in=0x%02x acl-out=0x%02x",
         ivars->deviceIdentifier, ivars->firmwareVersion, ivars->firmwareFlavor,
         ivars->eventInEndpoint, ivars->aclInEndpoint, ivars->aclOutEndpoint);
  return kIOReturnSuccess;
}

kern_return_t IMPL(AlfaBluetoothDriver, NewUserClient) {
  if (type != 0 || userClient == nullptr || ivars == nullptr ||
      ivars->control == nullptr) {
    return kIOReturnUnsupported;
  }
  IOService *service = nullptr;
  const kern_return_t result =
      Create(this, "AlfaBluetoothUserClientProperties", &service);
  if (result != kIOReturnSuccess) {
    return result;
  }
  auto *client = OSDynamicCast(IOUserClient, service);
  if (client == nullptr) {
    OSSafeReleaseNULL(service);
    return kIOReturnError;
  }
  *userClient = client;
  return kIOReturnSuccess;
}

void IMPL(AlfaBluetoothDriver, BluetoothEventReadTimerOccurred) {
  (void)action;
  if (ivars != nullptr && ivars->hciIo != nullptr) {
    static_cast<DriverKitBluetoothHciIo *>(ivars->hciIo)
        ->eventReadTimerOccurred(time);
  }
}

void IMPL(AlfaBluetoothDriver, CompleteBluetoothAclOut) {
  (void)completionTimestamp;
  if (ivars != nullptr && ivars->hciIo != nullptr) {
    static_cast<DriverKitBluetoothHciIo *>(ivars->hciIo)
        ->completeAclWrite(action, status, actualByteCount);
  }
}

kern_return_t IMPL(AlfaBluetoothDriver, Stop) {
  releaseCore(ivars);
  IOSafeDeleteNULL(ivars, AlfaBluetoothDriver_IVars, 1);

  IOUSBHostInterface *usbInterface =
      OSDynamicCast(IOUSBHostInterface, provider);
  if (usbInterface != nullptr) {
    const kern_return_t result = usbInterface->Close(this, 0);
    os_log(OS_LOG_DEFAULT, "AlfaBluetoothDriver: USB interface closed: 0x%x",
           result);
  }
  return Stop(provider, SUPERDISPATCH);
}
