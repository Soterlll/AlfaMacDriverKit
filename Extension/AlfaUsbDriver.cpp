#include <DriverKit/IOLib.h>
#include <DriverKit/IOUserClient.h>
#include <DriverKit/IOUserServer.h>
#include <USBDriverKit/AppleUSBDescriptorParsing.h>
#include <USBDriverKit/IOUSBHostInterface.h>
#include <USBDriverKit/USBDriverKitDefs.h>
#include <os/log.h>

#include "../Driver/Include/FirmwareLoader.hpp"
#include "../Driver/Include/Mt7921AuDriver.hpp"
#include "../Driver/Include/Mt7921CaptureControl.hpp"
#include "../Driver/Include/Mt7921DeviceInitializer.hpp"
#include "../Driver/Include/Mt7921DiagnosticRuntime.hpp"
#include "../Driver/Include/Mt7921DmaInitializer.hpp"
#include "../Driver/Include/Mt7921EndpointResetController.hpp"
#include "../Driver/Include/Mt7921FirmwareControl.hpp"
#include "../Driver/Include/Mt7921FirmwareStagingService.hpp"
#include "../Driver/Include/Mt7921FirmwareTransport.hpp"
#include "../Driver/Include/Mt7921InjectionControl.hpp"
#include "../Driver/Include/Mt7921InjectionService.hpp"
#include "../Driver/Include/Mt7921McuCommandClient.hpp"
#include "../Driver/Include/Mt7921McuPowerController.hpp"
#include "../Driver/Include/Mt7921RadioControl.hpp"
#include "../Driver/Include/Mt7921RadioController.hpp"
#include "../Driver/Include/Mt7921RadioHardware.hpp"
#include "../Driver/Include/Mt7921RegisterTransport.hpp"
#include "../Driver/Include/Mt7921StationControl.hpp"
#include "../Driver/Include/Mt7921StationDataPath.hpp"
#include "../Driver/Include/Mt7921StationFirmwareProtocol.hpp"
#include "../Driver/Include/Mt7921StationManagementTransmitter.hpp"
#include "../Driver/Include/Mt7921UhwRegisterTransport.hpp"
#include "../Driver/Include/Mt7921UsbDmaConfigurator.hpp"
#include "../Driver/Include/Mt7921WfsysResetController.hpp"
#include "../Driver/Include/StationConnectionControl.hpp"
#include "../Driver/Include/StationConnectionOrchestrator.hpp"
#include "../Driver/Include/StationManagementRuntime.hpp"
#include "../Driver/Include/StationSecurityCoordinator.hpp"
#include "AlfaDiagnosticUserClient.h"
#include "AlfaUsbDriver.h"
#include "DriverKitDataPacketSink.hpp"
#include "DriverKitFirmwarePacketSink.hpp"
#include "DriverKitRxEngine.hpp"
#include "DriverKitStationNetworkInterface.hpp"
#include "DriverKitUsbControlTransfer.hpp"
#include "DriverKitUsbEndpoints.hpp"

#include <cstring>
#include <new>

namespace {

constexpr char kDriverServiceName[] =
    "com.MohallabKanan.AlfaMacDriver.AlfaUsbDriver";
constexpr auto kStationResources = alfa::Mt7921StationResourceLayout::compact();

struct FirmwareGraph {
  DriverKitUsbControlTransfer *controlTransfer = nullptr;
  alfa::Mt7921RegisterTransport *registerTransport = nullptr;
  alfa::Mt7921UhwRegisterTransport *uhwTransport = nullptr;
  alfa::Mt7921EndpointResetController *endpointReset = nullptr;
  alfa::Mt7921DmaInitializer *dmaInitializer = nullptr;
  alfa::Mt7921WfsysResetController *wfsysReset = nullptr;
  alfa::Mt7921UsbDmaConfigurator *dmaConfigurator = nullptr;
  alfa::Mt7921McuPowerController *powerController = nullptr;
  DriverKitFirmwarePacketSink *packetSink = nullptr;
  alfa::Mt7921McuCommandClient *mcuClient = nullptr;
  alfa::Mt7921FirmwareTransport *transport = nullptr;
  alfa::FirmwareLoader *loader = nullptr;
  alfa::Mt7921DeviceInitializer *initializer = nullptr;
  alfa::Mt7921FirmwareStagingService *stagingService = nullptr;
  alfa::Mt7921FirmwareControl *control = nullptr;
  alfa::Mt7921RadioHardware *radioHardware = nullptr;
  alfa::Mt7921RadioController *radioController = nullptr;
  alfa::Mt7921RadioControl *radioControl = nullptr;
  alfa::Mt7921CaptureControl *captureControl = nullptr;
  DriverKitDataPacketSink *dataPacketSink = nullptr;
  alfa::Mt7921InjectionService *injectionService = nullptr;
  alfa::Mt7921InjectionControl *injectionControl = nullptr;
  alfa::Mt7921StationControl *stationControl = nullptr;
  alfa::StationConnectionControl *stationConnectionControl = nullptr;
  alfa::Mt7921StationJoinController *stationJoinController = nullptr;
  alfa::Mt7921StationManagementTransmitter *stationTransmitter = nullptr;
  alfa::StationManagementRuntime *stationRuntime = nullptr;
  alfa::Mt7921StationFirmwareBackend *stationFirmwareBackend = nullptr;
  alfa::StationFirmwareCoordinator *stationFirmwareCoordinator = nullptr;
  alfa::StationConnectionOrchestrator *stationOrchestrator = nullptr;
  alfa::StationSecurityCoordinator *stationSecurityCoordinator = nullptr;
  DriverKitStationNetworkInterface *stationNetworkInterface = nullptr;
  alfa::Mt7921StationDataPath *stationDataPath = nullptr;
  DriverKitRxEngine *stationEventSource = nullptr;
};

struct DiagnosticGraph {
  DriverKitUsbControlTransfer *controlTransfer = nullptr;
  alfa::Mt7921RegisterTransport *registerTransport = nullptr;
  alfa::Mt7921DiagnosticRuntime *runtime = nullptr;
};

void destroyFirmwareGraph(FirmwareGraph *graph) {
  if (graph == nullptr) {
    return;
  }
  if (graph->stationConnectionControl != nullptr) {
    graph->stationConnectionControl->beginShutdown();
  }
  if (graph->stationDataPath != nullptr) {
    graph->stationDataPath->attachEapolSink(nullptr);
  }
  if (graph->stationSecurityCoordinator != nullptr) {
    (void)graph->stationSecurityCoordinator->beginShutdown();
  }
  if (graph->stationNetworkInterface != nullptr) {
    (void)graph->stationNetworkInterface->setLinkSecured(false);
  }
  if (graph->stationDataPath != nullptr) {
    graph->stationDataPath->beginShutdown();
  }
  if (graph->stationOrchestrator != nullptr) {
    graph->stationOrchestrator->beginShutdown();
  } else if (graph->stationRuntime != nullptr) {
    graph->stationRuntime->beginShutdown();
  }
  if (graph->stationEventSource != nullptr &&
      graph->stationConnectionControl != nullptr) {
    graph->stationEventSource->detachStationManagementReceiver(
        graph->stationConnectionControl);
  }
  if (graph->stationEventSource != nullptr &&
      graph->stationDataPath != nullptr) {
    graph->stationEventSource->detachStationDataPath(graph->stationDataPath);
  }
  if (graph->stationNetworkInterface != nullptr) {
    graph->stationNetworkInterface->attachDataPath(nullptr);
    graph->stationNetworkInterface->beginShutdown();
  }
  if (graph->mcuClient != nullptr) {
    graph->mcuClient->cancel();
  }
  if (graph->stagingService != nullptr) {
    graph->stagingService->cancel();
  }
  if (graph->dataPacketSink != nullptr) {
    graph->dataPacketSink->cancel();
  }
  if (graph->stationControl != nullptr) {
    graph->stationControl->beginShutdown();
  }
  delete graph->stationConnectionControl;
  delete graph->stationOrchestrator;
  delete graph->stationSecurityCoordinator;
  delete graph->stationDataPath;
  delete graph->stationNetworkInterface;
  delete graph->stationFirmwareCoordinator;
  delete graph->stationFirmwareBackend;
  delete graph->stationRuntime;
  delete graph->stationTransmitter;
  delete graph->stationJoinController;
  delete graph->stationControl;
  delete graph->injectionControl;
  delete graph->injectionService;
  delete graph->dataPacketSink;
  delete graph->radioControl;
  delete graph->captureControl;
  delete graph->radioController;
  delete graph->radioHardware;
  delete graph->control;
  delete graph->stagingService;
  delete graph->initializer;
  delete graph->loader;
  delete graph->transport;
  delete graph->mcuClient;
  delete graph->packetSink;
  delete graph->powerController;
  delete graph->dmaConfigurator;
  delete graph->wfsysReset;
  delete graph->dmaInitializer;
  delete graph->endpointReset;
  delete graph->uhwTransport;
  delete graph->registerTransport;
  delete graph->controlTransfer;
  delete graph;
}

void destroyDiagnosticGraph(DiagnosticGraph *graph) {
  if (graph == nullptr) {
    return;
  }
  if (graph->runtime != nullptr) {
    graph->runtime->beginShutdown();
    while (graph->runtime->hasActiveRequests()) {
      IODelay(1000);
    }
  }
  delete graph->runtime;
  delete graph->registerTransport;
  delete graph->controlTransfer;
  delete graph;
}

} // namespace

kern_return_t IMPL(AlfaUsbDriver, Start) {
  kern_return_t result = Start(provider, SUPERDISPATCH);
  if (result != kIOReturnSuccess) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: superclass Start failed: 0x%x",
           result);
    return result;
  }

  IOUSBHostInterface *usbInterface =
      OSDynamicCast(IOUSBHostInterface, provider);
  if (usbInterface == nullptr) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: provider is not an IOUSBHostInterface");
    Stop(provider, SUPERDISPATCH);
    return kIOReturnBadArgument;
  }

  result = usbInterface->Open(this, 0, nullptr);
  if (result != kIOReturnSuccess) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: unable to open USB interface: 0x%x",
           result);
    Stop(provider, SUPERDISPATCH);
    return result;
  }

  const IOUSBConfigurationDescriptor *configuration =
      usbInterface->CopyConfigurationDescriptor();
  if (configuration == nullptr) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: missing USB configuration descriptor");
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNotFound;
  }

  const IOUSBInterfaceDescriptor *descriptor =
      usbInterface->GetInterfaceDescriptor(configuration);
  if (descriptor == nullptr || descriptor->bInterfaceNumber != 3 ||
      descriptor->bInterfaceClass != 0xff ||
      descriptor->bInterfaceSubClass != 0xff ||
      descriptor->bInterfaceProtocol != 0xff) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: unexpected USB interface descriptor");
    IOUSBHostFreeDescriptor(configuration);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnUnsupported;
  }

  uint32_t endpointCount = 0;
  bool hasDataOut4 = false;
  bool hasDataOut5 = false;
  bool hasDataOut6 = false;
  bool hasDataOut7 = false;
  bool hasCommandOut = false;
  bool hasHccaOut = false;
  bool hasPacketIn = false;
  bool hasCommandResponseIn = false;
  const IOUSBEndpointDescriptor *endpoint = nullptr;
  while ((endpoint = IOUSBGetNextEndpointDescriptor(
              configuration, descriptor,
              reinterpret_cast<const IOUSBDescriptorHeader *>(endpoint))) !=
         nullptr) {
    ++endpointCount;
    const uint8_t address = IOUSBGetEndpointAddress(endpoint);
    const uint8_t type = IOUSBGetEndpointType(endpoint);
    if (type == kIOUSBEndpointTypeBulk) {
      hasDataOut4 |= address == 0x04;
      hasDataOut5 |= address == 0x05;
      hasDataOut6 |= address == 0x06;
      hasDataOut7 |= address == 0x07;
      hasCommandOut |= address == 0x08;
      hasHccaOut |= address == 0x09;
      hasCommandResponseIn |= address == alfa::usb::kCommandResponseInEndpoint;
      hasPacketIn |= address == alfa::usb::kPacketDataInEndpoint;
    }
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: endpoint address=0x%02x type=%u",
           address, type);
  }

  const uint32_t expectedEndpointCount = descriptor->bNumEndpoints;
  IOUSBHostFreeDescriptor(configuration);

  if (endpointCount == 0 || endpointCount != expectedEndpointCount ||
      !hasDataOut4 || !hasDataOut5 || !hasDataOut6 || !hasDataOut7 ||
      !hasCommandOut || !hasHccaOut || !hasPacketIn || !hasCommandResponseIn) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: invalid endpoint count: found=%u expected=%u",
           endpointCount, expectedEndpointCount);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnBadMedia;
  }

  DriverKitUsbControlTransfer controlTransfer(*usbInterface);
  alfa::Mt7921RegisterTransport registerTransport(controlTransfer);
  alfa::Mt7921AuDriver radioDriver(registerTransport);
  const std::error_code probeError = radioDriver.start();
  if (probeError) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: chip probe failed: %d",
           probeError.value());
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnIOError;
  }

  os_log(OS_LOG_DEFAULT,
         "AlfaUsbDriver: chip=0x%08x revision=0x%08x endpoints=%u",
         radioDriver.chipIdentifier(), radioDriver.hardwareRevision(),
         endpointCount);
  radioDriver.stop();

  if (ivars != nullptr) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: unexpected existing driver state");
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnBusy;
  }
  ivars = IONewZero(AlfaUsbDriver_IVars, 1);
  if (ivars == nullptr) {
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNoMemory;
  }

  auto *rxEngine = new (std::nothrow) DriverKitRxEngine(*this, *usbInterface);
  if (rxEngine == nullptr) {
    IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNoMemory;
  }
  const std::error_code rxInitializationError = rxEngine->initialize();
  if (rxInitializationError) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: RX engine initialization failed: %d",
           rxInitializationError.value());
    delete rxEngine;
    IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnIOError;
  }
  const std::error_code rxStartError = rxEngine->start();
  if (rxStartError) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: RX engine start failed: %d",
           rxStartError.value());
    delete rxEngine;
    IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnIOError;
  }
  ivars->rxEngine = rxEngine;

  auto *firmwareGraph = new (std::nothrow) FirmwareGraph;
  if (firmwareGraph == nullptr) {
    delete ivars->rxEngine;
    ivars->rxEngine = nullptr;
    IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNoMemory;
  }
  firmwareGraph->controlTransfer =
      new (std::nothrow) DriverKitUsbControlTransfer(*usbInterface);
  if (firmwareGraph->controlTransfer != nullptr) {
    firmwareGraph->registerTransport = new (std::nothrow)
        alfa::Mt7921RegisterTransport(*firmwareGraph->controlTransfer);
    firmwareGraph->uhwTransport = new (std::nothrow)
        alfa::Mt7921UhwRegisterTransport(*firmwareGraph->controlTransfer);
  }
  if (firmwareGraph->uhwTransport != nullptr) {
    firmwareGraph->endpointReset = new (std::nothrow)
        alfa::Mt7921EndpointResetController(*firmwareGraph->uhwTransport);
  }
  if (firmwareGraph->registerTransport != nullptr) {
    firmwareGraph->dmaInitializer = new (std::nothrow)
        alfa::Mt7921DmaInitializer(*firmwareGraph->registerTransport);
    firmwareGraph->powerController = new (std::nothrow)
        alfa::Mt7921McuPowerController(*firmwareGraph->controlTransfer,
                                       *firmwareGraph->registerTransport);
  }
  if (firmwareGraph->uhwTransport != nullptr &&
      firmwareGraph->endpointReset != nullptr) {
    firmwareGraph->wfsysReset = new (std::nothrow)
        alfa::Mt7921WfsysResetController(*firmwareGraph->uhwTransport,
                                         *firmwareGraph->endpointReset, 20);
  }
  if (firmwareGraph->dmaInitializer != nullptr &&
      firmwareGraph->endpointReset != nullptr &&
      firmwareGraph->wfsysReset != nullptr) {
    firmwareGraph->dmaConfigurator = new (std::nothrow)
        alfa::Mt7921UsbDmaConfigurator(*firmwareGraph->dmaInitializer,
                                       *firmwareGraph->endpointReset,
                                       *firmwareGraph->wfsysReset);
  }
  firmwareGraph->packetSink =
      new (std::nothrow) DriverKitFirmwarePacketSink(*usbInterface);
  firmwareGraph->dataPacketSink =
      new (std::nothrow) DriverKitDataPacketSink(*this, *usbInterface);
  if (firmwareGraph->controlTransfer == nullptr ||
      firmwareGraph->registerTransport == nullptr ||
      firmwareGraph->uhwTransport == nullptr ||
      firmwareGraph->endpointReset == nullptr ||
      firmwareGraph->dmaInitializer == nullptr ||
      firmwareGraph->wfsysReset == nullptr ||
      firmwareGraph->dmaConfigurator == nullptr ||
      firmwareGraph->powerController == nullptr ||
      firmwareGraph->packetSink == nullptr ||
      firmwareGraph->dataPacketSink == nullptr) {
    destroyFirmwareGraph(firmwareGraph);
    delete ivars->rxEngine;
    ivars->rxEngine = nullptr;
    IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNoMemory;
  }
  const std::error_code packetSinkError =
      firmwareGraph->packetSink->initialize();
  if (packetSinkError) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: packet sink initialization failed: %d",
           packetSinkError.value());
    destroyFirmwareGraph(firmwareGraph);
    delete ivars->rxEngine;
    ivars->rxEngine = nullptr;
    IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnIOError;
  }
  const std::error_code dataPacketSinkError =
      firmwareGraph->dataPacketSink->initialize();
  if (dataPacketSinkError) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: data packet sink initialization failed: %d",
           dataPacketSinkError.value());
    destroyFirmwareGraph(firmwareGraph);
    delete ivars->rxEngine;
    ivars->rxEngine = nullptr;
    IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnIOError;
  }

  firmwareGraph->mcuClient = new (std::nothrow) alfa::Mt7921McuCommandClient(
      *firmwareGraph->packetSink, *ivars->rxEngine);
  if (firmwareGraph->mcuClient != nullptr) {
    firmwareGraph->transport = new (std::nothrow)
        alfa::Mt7921FirmwareTransport(*firmwareGraph->mcuClient);
  }
  if (firmwareGraph->transport != nullptr) {
    firmwareGraph->loader =
        new (std::nothrow) alfa::FirmwareLoader(*firmwareGraph->transport);
  }
  if (firmwareGraph->loader != nullptr) {
    firmwareGraph->initializer =
        new (std::nothrow) alfa::Mt7921DeviceInitializer(
            *firmwareGraph->registerTransport, *firmwareGraph->wfsysReset,
            *firmwareGraph->powerController, *firmwareGraph->dmaConfigurator,
            *firmwareGraph->mcuClient, *firmwareGraph->mcuClient,
            *firmwareGraph->loader);
  }
  if (firmwareGraph->initializer != nullptr) {
    firmwareGraph->stagingService = new (std::nothrow)
        alfa::Mt7921FirmwareStagingService(*firmwareGraph->initializer);
  }
  if (firmwareGraph->stagingService != nullptr) {
    firmwareGraph->control = new (std::nothrow)
        alfa::Mt7921FirmwareControl(*firmwareGraph->stagingService);
    firmwareGraph->radioHardware = new (std::nothrow)
        alfa::Mt7921RadioHardware(*firmwareGraph->registerTransport);
  }
  if (firmwareGraph->radioHardware != nullptr) {
    firmwareGraph->radioController = new (std::nothrow)
        alfa::Mt7921RadioController(*firmwareGraph->mcuClient,
                                    *firmwareGraph->radioHardware,
                                    ivars->rxEngine);
  }
  if (firmwareGraph->radioController != nullptr) {
    firmwareGraph->radioControl = new (std::nothrow) alfa::Mt7921RadioControl(
        *firmwareGraph->radioController, *firmwareGraph->stagingService,
        *ivars->rxEngine);
    firmwareGraph->captureControl =
        new (std::nothrow) alfa::Mt7921CaptureControl(*ivars->rxEngine);
    firmwareGraph->injectionService = new (std::nothrow)
        alfa::Mt7921InjectionService(*firmwareGraph->radioController,
                                     *firmwareGraph->dataPacketSink);
  }
  if (firmwareGraph->injectionService != nullptr) {
    firmwareGraph->injectionControl = new (std::nothrow)
        alfa::Mt7921InjectionControl(*firmwareGraph->injectionService,
                                     *ivars->rxEngine);
  }
  if (firmwareGraph->mcuClient != nullptr) {
    firmwareGraph->stationJoinController = new (std::nothrow)
        alfa::Mt7921StationJoinController(*firmwareGraph->mcuClient,
                                          *firmwareGraph->mcuClient,
                                          kStationResources.bssIndex);
  }
  if (firmwareGraph->radioController != nullptr &&
      firmwareGraph->dataPacketSink != nullptr &&
      firmwareGraph->stationJoinController != nullptr) {
    firmwareGraph->stationTransmitter =
        new (std::nothrow) alfa::Mt7921StationManagementTransmitter(
            *firmwareGraph->radioController, *firmwareGraph->dataPacketSink,
            kStationResources.peerWcid, *firmwareGraph->stationJoinController,
            ivars->rxEngine);
  }
  if (firmwareGraph->stationTransmitter != nullptr) {
    firmwareGraph->stationRuntime = new (std::nothrow)
        alfa::StationManagementRuntime(*firmwareGraph->stationTransmitter,
                                       ivars->rxEngine);
  }
  if (firmwareGraph->stationRuntime != nullptr) {
    firmwareGraph->stationFirmwareBackend = new (std::nothrow)
        alfa::Mt7921StationFirmwareBackend(*firmwareGraph->mcuClient,
                                           kStationResources, ivars->rxEngine);
  }
  if (firmwareGraph->stationFirmwareBackend != nullptr) {
    firmwareGraph->stationFirmwareCoordinator =
        new (std::nothrow) alfa::StationFirmwareCoordinator(
            *firmwareGraph->stationFirmwareBackend);
  }
  if (firmwareGraph->stationFirmwareCoordinator != nullptr) {
    firmwareGraph->stationSecurityCoordinator =
        new (std::nothrow) alfa::StationSecurityCoordinator(
            *firmwareGraph->stationFirmwareBackend);
    firmwareGraph->stationOrchestrator =
        new (std::nothrow) alfa::StationConnectionOrchestrator(
            *firmwareGraph->stationRuntime,
            *firmwareGraph->stationFirmwareCoordinator, *ivars->rxEngine);
    firmwareGraph->stationEventSource = ivars->rxEngine;
  }
  firmwareGraph->stationNetworkInterface =
      new (std::nothrow) DriverKitStationNetworkInterface(*this);
  if (firmwareGraph->stationNetworkInterface != nullptr &&
      firmwareGraph->dataPacketSink != nullptr) {
    firmwareGraph->stationDataPath = new (std::nothrow)
        alfa::Mt7921StationDataPath(*firmwareGraph->dataPacketSink,
                                    *firmwareGraph->stationNetworkInterface);
  }
  if (firmwareGraph->stationNetworkInterface != nullptr &&
      firmwareGraph->stationDataPath != nullptr) {
    firmwareGraph->stationNetworkInterface->attachDataPath(
        firmwareGraph->stationDataPath);
  }
  firmwareGraph->stationControl = new (std::nothrow) alfa::Mt7921StationControl;
  if (firmwareGraph->stationControl != nullptr &&
      firmwareGraph->radioController != nullptr &&
      firmwareGraph->stationOrchestrator != nullptr &&
      firmwareGraph->stationSecurityCoordinator != nullptr &&
      firmwareGraph->stationDataPath != nullptr &&
      firmwareGraph->stationNetworkInterface != nullptr) {
    firmwareGraph->stationConnectionControl =
        new (std::nothrow) alfa::StationConnectionControl(
            *firmwareGraph->stationControl, *firmwareGraph->radioController,
            *ivars->rxEngine, *firmwareGraph->stationOrchestrator,
            *firmwareGraph->stationSecurityCoordinator,
            *firmwareGraph->stationDataPath,
            *firmwareGraph->stationNetworkInterface,
            alfa::kStationInterfaceAddress, kStationResources.peerWcid);
  }
  if (firmwareGraph->stationConnectionControl != nullptr &&
      firmwareGraph->stationDataPath != nullptr) {
    firmwareGraph->stationDataPath->attachEapolSink(
        firmwareGraph->stationConnectionControl);
  }
  if (firmwareGraph->mcuClient == nullptr ||
      firmwareGraph->transport == nullptr || firmwareGraph->loader == nullptr ||
      firmwareGraph->initializer == nullptr ||
      firmwareGraph->stagingService == nullptr ||
      firmwareGraph->control == nullptr ||
      firmwareGraph->radioHardware == nullptr ||
      firmwareGraph->radioController == nullptr ||
      firmwareGraph->radioControl == nullptr ||
      firmwareGraph->captureControl == nullptr ||
      firmwareGraph->injectionService == nullptr ||
      firmwareGraph->injectionControl == nullptr ||
      firmwareGraph->stationControl == nullptr ||
      firmwareGraph->stationConnectionControl == nullptr ||
      firmwareGraph->stationJoinController == nullptr ||
      firmwareGraph->stationTransmitter == nullptr ||
      firmwareGraph->stationRuntime == nullptr ||
      firmwareGraph->stationFirmwareBackend == nullptr ||
      firmwareGraph->stationFirmwareCoordinator == nullptr ||
      firmwareGraph->stationSecurityCoordinator == nullptr ||
      firmwareGraph->stationOrchestrator == nullptr ||
      firmwareGraph->stationNetworkInterface == nullptr ||
      firmwareGraph->stationDataPath == nullptr ||
      !ivars->rxEngine->setStationManagementReceiver(
          firmwareGraph->stationConnectionControl) ||
      !ivars->rxEngine->setStationDataPath(firmwareGraph->stationDataPath)) {
    destroyFirmwareGraph(firmwareGraph);
    delete ivars->rxEngine;
    ivars->rxEngine = nullptr;
    IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNoMemory;
  }
  ivars->firmwareGraph = firmwareGraph;
  ivars->firmwareStagingService = firmwareGraph->stagingService;
  ivars->firmwareControl = firmwareGraph->control;
  ivars->radioControl = firmwareGraph->radioControl;
  ivars->captureControl = firmwareGraph->captureControl;
  ivars->injectionControl = firmwareGraph->injectionControl;
  ivars->stationControl = firmwareGraph->stationControl;
  ivars->stationConnectionControl = firmwareGraph->stationConnectionControl;
  ivars->dataPacketSink = firmwareGraph->dataPacketSink;
  ivars->networkInterface = firmwareGraph->stationNetworkInterface;

  auto *diagnosticGraph = new (std::nothrow) DiagnosticGraph;
  if (diagnosticGraph != nullptr) {
    diagnosticGraph->controlTransfer =
        new (std::nothrow) DriverKitUsbControlTransfer(*usbInterface);
  }
  if (diagnosticGraph != nullptr &&
      diagnosticGraph->controlTransfer != nullptr) {
    diagnosticGraph->registerTransport = new (std::nothrow)
        alfa::Mt7921RegisterTransport(*diagnosticGraph->controlTransfer);
  }
  if (diagnosticGraph != nullptr &&
      diagnosticGraph->registerTransport != nullptr) {
    diagnosticGraph->runtime = new (std::nothrow)
        alfa::Mt7921DiagnosticRuntime(*diagnosticGraph->registerTransport);
  }
  if (diagnosticGraph == nullptr ||
      diagnosticGraph->controlTransfer == nullptr ||
      diagnosticGraph->registerTransport == nullptr ||
      diagnosticGraph->runtime == nullptr) {
    destroyDiagnosticGraph(diagnosticGraph);
    destroyFirmwareGraph(static_cast<FirmwareGraph *>(ivars->firmwareGraph));
    delete ivars->rxEngine;
    ivars->firmwareGraph = nullptr;
    ivars->firmwareStagingService = nullptr;
    ivars->firmwareControl = nullptr;
    ivars->radioControl = nullptr;
    ivars->captureControl = nullptr;
    ivars->injectionControl = nullptr;
    ivars->stationControl = nullptr;
    ivars->stationConnectionControl = nullptr;
    ivars->dataPacketSink = nullptr;
    ivars->rxEngine = nullptr;
    IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnNoMemory;
  }
  ivars->diagnosticGraph = diagnosticGraph;
  ivars->diagnosticRuntime = diagnosticGraph->runtime;

  const std::error_code networkInitializationError =
      ivars->networkInterface->initialize();
  if (networkInitializationError) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: network interface initialization failed: %d",
           networkInitializationError.value());
    ivars->diagnosticRuntime = nullptr;
    destroyDiagnosticGraph(
        static_cast<DiagnosticGraph *>(ivars->diagnosticGraph));
    destroyFirmwareGraph(static_cast<FirmwareGraph *>(ivars->firmwareGraph));
    delete ivars->rxEngine;
    ivars->firmwareGraph = nullptr;
    ivars->firmwareStagingService = nullptr;
    ivars->firmwareControl = nullptr;
    ivars->radioControl = nullptr;
    ivars->captureControl = nullptr;
    ivars->injectionControl = nullptr;
    ivars->stationControl = nullptr;
    ivars->stationConnectionControl = nullptr;
    ivars->dataPacketSink = nullptr;
    ivars->diagnosticGraph = nullptr;
    ivars->diagnosticRuntime = nullptr;
    ivars->networkInterface = nullptr;
    ivars->rxEngine = nullptr;
    IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return kIOReturnIOError;
  }

  result = SetName(kDriverServiceName);
  if (result == kIOReturnSuccess) {
    result = RegisterService();
  }
  if (result != kIOReturnSuccess) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: service registration failed: 0x%x",
           result);
    ivars->diagnosticRuntime = nullptr;
    destroyDiagnosticGraph(
        static_cast<DiagnosticGraph *>(ivars->diagnosticGraph));
    destroyFirmwareGraph(static_cast<FirmwareGraph *>(ivars->firmwareGraph));
    delete ivars->rxEngine;
    ivars->firmwareGraph = nullptr;
    ivars->firmwareStagingService = nullptr;
    ivars->firmwareControl = nullptr;
    ivars->radioControl = nullptr;
    ivars->captureControl = nullptr;
    ivars->injectionControl = nullptr;
    ivars->stationControl = nullptr;
    ivars->stationConnectionControl = nullptr;
    ivars->dataPacketSink = nullptr;
    ivars->networkInterface = nullptr;
    ivars->diagnosticGraph = nullptr;
    ivars->rxEngine = nullptr;
    IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);
    usbInterface->Close(this, 0);
    Stop(provider, SUPERDISPATCH);
    return result;
  }

  os_log(OS_LOG_DEFAULT,
         "AlfaUsbDriver: firmware initializer graph ready; firmware loading "
         "awaits a validated user request");
  return kIOReturnSuccess;
}

kern_return_t IMPL(AlfaUsbDriver, Stop) {
  if (ivars != nullptr) {
    ivars->diagnosticRuntime = nullptr;
    destroyDiagnosticGraph(
        static_cast<DiagnosticGraph *>(ivars->diagnosticGraph));
    destroyFirmwareGraph(static_cast<FirmwareGraph *>(ivars->firmwareGraph));
    delete ivars->rxEngine;
    ivars->firmwareGraph = nullptr;
    ivars->firmwareStagingService = nullptr;
    ivars->firmwareControl = nullptr;
    ivars->radioControl = nullptr;
    ivars->captureControl = nullptr;
    ivars->injectionControl = nullptr;
    ivars->stationControl = nullptr;
    ivars->stationConnectionControl = nullptr;
    ivars->dataPacketSink = nullptr;
    ivars->networkInterface = nullptr;
    ivars->diagnosticGraph = nullptr;
    ivars->rxEngine = nullptr;
  }
  IOSafeDeleteNULL(ivars, AlfaUsbDriver_IVars, 1);

  IOUSBHostInterface *usbInterface =
      OSDynamicCast(IOUSBHostInterface, provider);
  if (usbInterface != nullptr) {
    const kern_return_t result = usbInterface->Close(this, 0);
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: USB interface closed: 0x%x", result);
  }

  return Stop(provider, SUPERDISPATCH);
}

void IMPL(AlfaUsbDriver, CompletePrimaryIn) {
  if (ivars != nullptr && ivars->rxEngine != nullptr) {
    ivars->rxEngine->complete(action, status, actualByteCount,
                              completionTimestamp);
  }
}

void IMPL(AlfaUsbDriver, CompleteDataOut) {
  (void)completionTimestamp;
  if (ivars == nullptr || ivars->firmwareGraph == nullptr) {
    return;
  }
  auto *graph = static_cast<FirmwareGraph *>(ivars->firmwareGraph);
  if (graph->dataPacketSink != nullptr) {
    const bool transferHealthy =
        graph->dataPacketSink->complete(action, status, actualByteCount);
    if (!transferHealthy && graph->stationConnectionControl != nullptr) {
      graph->stationConnectionControl->receivedStationTransportFailure();
    }
  }
}

void IMPL(AlfaUsbDriver, StationTimerOccurred) {
  (void)action;
  if (ivars != nullptr && ivars->rxEngine != nullptr) {
    ivars->rxEngine->stationTimerOccurred(time);
  }
}

void IMPL(AlfaUsbDriver, StationReorderTimerOccurred) {
  (void)action;
  if (ivars != nullptr && ivars->rxEngine != nullptr) {
    ivars->rxEngine->stationReorderTimerOccurred(time);
  }
}

void IMPL(AlfaUsbDriver, NetworkTxAvailable) {
  (void)action;
  if (ivars != nullptr && ivars->networkInterface != nullptr) {
    ivars->networkInterface->txPacketsAvailable();
  }
}

IOReturn AlfaUsbDriver::setInterfaceEnable(bool enable) {
  if (ivars == nullptr || ivars->networkInterface == nullptr) {
    return kIOReturnNotReady;
  }
  const auto error = ivars->networkInterface->setInterfaceEnabled(enable);
  return error ? kIOReturnIOError : kIOReturnSuccess;
}

IOReturn AlfaUsbDriver::getHardwareAddress(ether_addr_t *address) {
  if (address == nullptr) {
    return kIOReturnBadArgument;
  }
  constexpr ether_addr_t stationAddress{{
      alfa::kStationInterfaceAddress.bytes[0],
      alfa::kStationInterfaceAddress.bytes[1],
      alfa::kStationInterfaceAddress.bytes[2],
      alfa::kStationInterfaceAddress.bytes[3],
      alfa::kStationInterfaceAddress.bytes[4],
      alfa::kStationInterfaceAddress.bytes[5],
  }};
  std::memcpy(address, &stationAddress, sizeof(stationAddress));
  return kIOReturnSuccess;
}

IOReturn AlfaUsbDriver::setHardwareAddress(ether_addr_t *address) {
  return address == nullptr ? kIOReturnBadArgument : kIOReturnUnsupported;
}

std::uint32_t AlfaUsbDriver::getMaxTransferUnit() { return 1500; }

std::uint32_t AlfaUsbDriver::getHardwareAssists() { return 0; }

const char *AlfaUsbDriver::getBSDNamePrefix() { return "en"; }

std::int32_t AlfaUsbDriver::getBSDUnitNumber() { return -1; }

MediaWord AlfaUsbDriver::getInitialMedia() {
  return kIOUserNetworkMediaEthernetAuto;
}

std::uint16_t AlfaUsbDriver::getTxDataOffset() { return 0; }

kern_return_t IMPL(AlfaUsbDriver, NewUserClient) {
  os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: NewUserClient type=%u", type);
  if (type != 0 || userClient == nullptr || ivars == nullptr ||
      ivars->diagnosticRuntime == nullptr) {
    os_log(OS_LOG_DEFAULT,
           "AlfaUsbDriver: NewUserClient rejected invalid state");
    return kIOReturnUnsupported;
  }

  IOService *service = nullptr;
  const kern_return_t result =
      Create(this, "AlfaDiagnosticUserClientProperties", &service);
  if (result != kIOReturnSuccess) {
    os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: user client creation failed: 0x%x",
           result);
    return result;
  }

  auto *client = OSDynamicCast(IOUserClient, service);
  if (client == nullptr) {
    OSSafeReleaseNULL(service);
    return kIOReturnError;
  }
  *userClient = client;
  os_log(OS_LOG_DEFAULT, "AlfaUsbDriver: user client created");
  return kIOReturnSuccess;
}
