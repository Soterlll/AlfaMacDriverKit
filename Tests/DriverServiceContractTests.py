from __future__ import annotations

from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parent.parent
EXPECTED_SERVICE_NAME = (
    "com.MohallabKanan.AlfaMacDriver.AlfaUsbDriver"
)


def read(relative_path: str) -> str:
    return (ROOT / relative_path).read_text(encoding="utf-8")


def extract_cpp_service_name(source: str) -> str:
    match = re.search(
        r'constexpr\s+char\s+kDriverServiceName\[\]\s*=\s*"([^"]+)"',
        source,
    )
    if match is None:
        raise AssertionError("Driver service name constant missing")
    return match.group(1)


def extract_swift_service_name(source: str) -> str:
    match = re.search(
        r'private\s+static\s+let\s+serviceName\s*=\s*"([^"]+)"',
        source,
    )
    if match is None:
        raise AssertionError("Swift service name constant missing")
    return match.group(1)


class DriverServiceContractTests(unittest.TestCase):
    def test_driver_and_clients_share_registered_service_name(self) -> None:
        driver_source = read("Extension/AlfaUsbDriver.cpp")
        firmware_client = read("App/FirmwareClient.swift")
        diagnostic_client = read("App/DiagnosticClient.swift")

        self.assertEqual(
            extract_cpp_service_name(driver_source),
            EXPECTED_SERVICE_NAME,
        )
        self.assertEqual(
            extract_swift_service_name(firmware_client),
            EXPECTED_SERVICE_NAME,
        )
        self.assertEqual(
            extract_swift_service_name(diagnostic_client),
            EXPECTED_SERVICE_NAME,
        )

    def test_service_is_named_and_registered_after_initialization(
        self,
    ) -> None:
        source = read("Extension/AlfaUsbDriver.cpp")
        start = source.index("kern_return_t IMPL(AlfaUsbDriver, Start)")
        stop = source.index("kern_return_t IMPL(AlfaUsbDriver, Stop)")
        start_body = source[start:stop]

        state_ready = start_body.index(
            "ivars->diagnosticRuntime = diagnosticGraph->runtime;"
        )
        set_name = start_body.index("SetName(kDriverServiceName)")
        register = start_body.index("RegisterService()")
        ready_log = start_body.index(
            "firmware initializer graph ready"
        )
        self.assertLess(state_ready, set_name)
        self.assertLess(set_name, register)
        self.assertLess(register, ready_log)
        self.assertEqual(start_body.count("RegisterService()"), 1)

        registration_block = start_body[set_name:ready_log]
        self.assertIn(
            "service registration failed",
            registration_block,
        )
        self.assertIn(
            "destroyDiagnosticGraph",
            registration_block,
        )
        self.assertIn(
            "destroyFirmwareGraph",
            registration_block,
        )
        self.assertIn(
            "usbInterface->Close",
            registration_block,
        )

    def test_usb_buffers_use_explicit_process_mappings(self) -> None:
        helper = read("Extension/DriverKitIoBuffer.hpp")
        self.assertIn("IOBufferMemoryDescriptor::Create(", helper)
        self.assertIn("kIOMemoryDirectionOutIn", helper)
        self.assertIn("CreateMapping(", helper)
        self.assertIn("mapping_->GetAddress()", helper)
        self.assertIn("mapping_->GetLength()", helper)
        self.assertNotIn("CreateIOBuffer(", helper)

        transfer_sources = (
            "Extension/DriverKitUsbControlTransfer.cpp",
            "Extension/DriverKitFirmwarePacketSink.cpp",
            "Extension/DriverKitDataPacketSink.cpp",
            "Extension/DriverKitMcuResponseSource.cpp",
            "Extension/DriverKitRxEngine.cpp",
        )
        for path in transfer_sources:
            with self.subTest(path=path):
                source = read(path)
                self.assertNotIn("GetAddressRange(", source)
                self.assertNotRegex(
                    source,
                    r"reinterpret_cast<[^>]*>\s*\(\s*range\.address\s*\)",
                )

        direct_users = transfer_sources[:-1]
        for path in direct_users:
            with self.subTest(mapped_buffer_user=path):
                self.assertIn("DriverKitIoBuffer", read(path))
        self.assertIn(
            "DriverKitIoBuffer buffer",
            read("Extension/DriverKitRxEngine.hpp"),
        )

    def test_data_tx_queues_use_correct_usb_endpoints(self) -> None:
        source = read("Extension/DriverKitDataPacketSink.cpp")
        self.assertIn(
            """constexpr std::array<std::uint8_t, 4> kQueueEndpoints{
    0x05, // AC_BK: background
    0x04, // AC_BE: best effort and management
    0x06, // AC_VI: video
    0x07, // AC_VO: voice
};""",
            source,
        )

    def test_station_interface_does_not_advertise_unimplemented_offloads(
        self,
    ) -> None:
        interface = read("Extension/AlfaUsbDriver.iig")
        driver = read("Extension/AlfaUsbDriver.cpp")

        self.assertIn("getHardwareAssists() override", interface)
        self.assertIn(
            "AlfaUsbDriver::getHardwareAssists() { return 0; }",
            driver,
        )

    def test_driver_validates_required_usb_endpoint_layout(self) -> None:
        driver = read("Extension/AlfaUsbDriver.cpp")

        required_checks = (
            "hasDataOut4 |= address == 0x04;",
            "hasDataOut5 |= address == 0x05;",
            "hasDataOut6 |= address == 0x06;",
            "hasDataOut7 |= address == 0x07;",
            "hasCommandOut |= address == 0x08;",
            "hasHccaOut |= address == 0x09;",
        )
        for check in required_checks:
            with self.subTest(check=check):
                self.assertIn(check, driver)

        self.assertIn("type == kIOUSBEndpointTypeBulk", driver)
        self.assertIn(
            "endpointCount != expectedEndpointCount",
            driver,
        )
        self.assertIn(
            "!hasDataOut4 || !hasDataOut5 || !hasDataOut6 ||",
            driver,
        )
        self.assertIn(
            "!hasCommandOut || !hasHccaOut || !hasPacketIn ||",
            driver,
        )

    def test_rx_endpoints_share_one_semantic_contract(self) -> None:
        endpoints = read("Extension/DriverKitUsbEndpoints.hpp")
        rx_engine = read("Extension/DriverKitRxEngine.cpp")
        mcu_source = read("Extension/DriverKitMcuResponseSource.cpp")
        driver = read("Extension/AlfaUsbDriver.cpp")

        self.assertIn(
            "kCommandResponseInEndpoint = 0x84", endpoints
        )
        self.assertIn(
            "kPacketDataInEndpoint = 0x85", endpoints
        )
        self.assertIn(
            "CopyPipe(alfa::usb::kCommandResponseInEndpoint",
            rx_engine,
        )
        self.assertIn(
            "CopyPipe(alfa::usb::kPacketDataInEndpoint",
            rx_engine,
        )
        self.assertIn(
            "CopyPipe(alfa::usb::kCommandResponseInEndpoint",
            mcu_source,
        )
        self.assertIn(
            "address == alfa::usb::kCommandResponseInEndpoint",
            driver,
        )
        self.assertIn(
            "address == alfa::usb::kPacketDataInEndpoint",
            driver,
        )
        self.assertNotIn(
            "kPacketDataInEndpoint = 0x84", rx_engine
        )
        self.assertNotIn(
            "kCommandResponseInEndpoint = 0x85", rx_engine
        )

    def test_rx_completions_use_an_independent_dispatch_queue(self) -> None:
        interface = read("Extension/AlfaUsbDriver.iig")
        engine = read("Extension/DriverKitRxEngine.cpp")

        self.assertIn("QUEUENAME(RxCompletionQueue)", interface)
        self.assertIn("IODispatchQueue::Create(", engine)
        self.assertIn(
            "SetDispatchQueue(kRxCompletionQueueName, completionQueue)",
            engine,
        )

    def test_data_tx_pipelines_async_data_and_sends_management_synchronously(
        self,
    ) -> None:
        interface = read("Extension/AlfaUsbDriver.iig")
        sink = read("Extension/DriverKitDataPacketSink.cpp")
        header = read("Extension/DriverKitDataPacketSink.hpp")
        driver = read("Extension/AlfaUsbDriver.cpp")
        radio = read("Driver/Source/Mt7921RadioController.cpp")

        self.assertIn("CompleteDataOut", interface)
        self.assertIn("QUEUENAME(TxCompletionQueue)", interface)
        self.assertIn("SetDispatchQueue(kTxCompletionQueueName", sink)
        self.assertIn("->AsyncIO(", sink)
        self.assertIn("DriverKitDataPacketSink::sendControl(", sink)
        self.assertIn("pipe->IO(", sink)
        self.assertIn("controlTransferInProgress_", header)
        self.assertIn("sink.sendControl(queue, packet)", radio)
        self.assertIn(
            "wirelessSink_.sendControl(",
            read("Driver/Source/Mt7921StationDataPath.cpp"),
        )
        self.assertIn("return sink.send(queue, packet)", radio)
        self.assertIn("kTransferSlotCount = 256", header)
        self.assertIn("kMaximumConcurrentTransfers = 128", header)
        self.assertIn("kNoActiveSlot = kTransferSlotCount", header)
        self.assertIn("std::array<std::uint16_t, kTransferSlotCount>", header)
        self.assertIn("void submitNext() noexcept", header)
        self.assertIn(
            "activeTransferCount_ >= kMaximumConcurrentTransfers", sink
        )
        self.assertIn("slot.state = TransferState::inFlight", sink)
        self.assertIn("++activeTransferCount_", sink)
        self.assertIn("--activeTransferCount_", sink)
        self.assertIn("submissionInProgress_", header)
        self.assertIn("discardPendingLocked()", sink)
        self.assertIn("receivedStationTransportFailure", driver)
        self.assertIn("std::errc::no_buffer_space", sink)
        self.assertIn("kDataWriteTimeoutMilliseconds = 0", sink)
        self.assertIn("GetDescriptors(", sink)
        self.assertIn("USBToHost16(descriptors.descriptor.wMaxPacketSize)", sink)
        self.assertNotIn("kMaximumChunksPerPacket", header)
        self.assertIn("packet.data(), packet.size()", sink)
        self.assertIn(
            "selectedSlot.requestedBytes = static_cast<std::uint32_t>(packet.size())",
            sink,
        )
        self.assertIn("reportDataPathFailure()", sink)
        self.assertIn("kIOUserNetworkLinkStatusInactive", sink)
        self.assertIn("dataPathFailed_", header)
        self.assertIn("DriverKitDataPacketSink::diagnostics()", sink)
        self.assertIn("kDataPacketSinkDiagnosticsSelector = 38", header)
        self.assertIn("lastExpectedBytes_", header)
        self.assertIn("lastActualBytes_", header)
        self.assertIn("peakActiveTransferCount_", header)
        self.assertIn("peakPendingCount_", header)
        self.assertIn("noBufferRejections_", header)
        self.assertIn("maximumConcurrentTransfers", header)
        self.assertIn("DriverKitDataPacketSink::resetConnection()", sink)
        self.assertIn("resettingConnection_", header)
        self.assertIn("kIOUSBAbortSynchronous", sink)
        self.assertIn("activeQueues[slot.queue] = true", sink)
        self.assertIn("bool abortExpected", header)
        self.assertIn("slot.abortExpected = true", sink)
        self.assertIn("slot.abortExpected ||", sink)
        self.assertNotIn("activeTransferRemains", sink)

        connection = read("Driver/Source/StationConnectionControl.cpp")
        cleanup_start = connection.index(
            "StationConnectionControl::cleanupConnection("
        )
        cleanup_end = connection.index(
            "StationConnectionControl::prepareRadio(", cleanup_start
        )
        cleanup = connection[cleanup_start:cleanup_end]
        self.assertLess(
            cleanup.index("dataPath_.cancel();"),
            cleanup.index("security_.cleanup()"),
        )

        network_interface = read(
            "Extension/DriverKitStationNetworkInterface.hpp"
        )
        self.assertIn(
            "kPacketBatchSize = kQueueCapacity",
            network_interface,
        )

    def test_rx_resubmit_uses_bounded_retry_policy(self) -> None:
        engine = read("Extension/DriverKitRxEngine.cpp")
        policy = read("Driver/Include/Mt7921RxResubmitPolicy.hpp")

        self.assertIn("Mt7921RxResubmitPolicy::run(", engine)
        self.assertIn("recoverSlot(reference->slot);", engine)
        self.assertIn("kMaximumAttempts = 3", policy)
        self.assertIn("kRetryDelaysMicroseconds{250, 1000}", policy)
        self.assertIn("std::errc::operation_canceled", engine)
        self.assertIn("std::errc::not_connected", engine)

    def test_firmware_dispatch_includes_adopt_selector(self) -> None:
        source = read("Extension/AlfaDiagnosticUserClient.cpp")
        external_start = source.index(
            "kern_return_t AlfaDiagnosticUserClient::ExternalMethod"
        )
        external_body = source[external_start:]

        self.assertIn(
            "selector <= alfa::kFirmwareAdoptSelector",
            external_body,
        )
        self.assertNotIn(
            "selector <= alfa::kFirmwareStatusSelector",
            external_body,
        )

    def test_user_client_validates_argument_abi_and_selector(self) -> None:
        source = read("Extension/AlfaDiagnosticUserClient.cpp")
        external_start = source.index(
            "kern_return_t AlfaDiagnosticUserClient::ExternalMethod"
        )
        external_body = source[external_start:]

        null_check = external_body.index("if (arguments == nullptr)")
        version_check = external_body.index(
            "arguments->version != "
            "kIOUserClientMethodArgumentsCurrentVersion"
        )
        selector_check = external_body.index(
            "arguments->selector != selector"
        )
        first_dispatch = external_body.index("super::ExternalMethod")

        self.assertLess(null_check, version_check)
        self.assertLess(version_check, selector_check)
        self.assertLess(selector_check, first_dispatch)
        self.assertIn("return kIOReturnBadArgument;", external_body)

    def test_station_capability_query_is_versioned_and_bounded(
        self,
    ) -> None:
        header = read("Driver/Include/Mt7921StationControl.hpp")
        source = read("Extension/AlfaDiagnosticUserClient.cpp")
        driver = read("Extension/AlfaUsbDriver.cpp")
        interface = read("Extension/AlfaUsbDriver.iig")

        self.assertIn(
            "kStationCapabilitiesSelector = 28",
            header,
        )
        self.assertIn(
            "kStationCapabilitiesWireSize = 40",
            header,
        )
        self.assertIn(
            "selector == alfa::kStationCapabilitiesSelector",
            source,
        )
        self.assertIn(
            ".checkStructureOutputSize = "
            "alfa::kStationCapabilitiesWireSize",
            source,
        )
        self.assertIn("void* stationControl;", interface)
        self.assertIn(
            "graph->stationControl->beginShutdown();",
            driver,
        )
        self.assertLess(
            driver.index("graph->stationControl->beginShutdown();"),
            driver.index("delete graph->stationControl;"),
        )

    def test_station_state_and_capability_values_match_swift(
        self,
    ) -> None:
        cpp = read("Driver/Include/Mt7921StationControl.hpp")
        swift = read("App/StationClient.swift")

        state_names = (
            "idle",
            "scanning",
            "selectingNetwork",
            "authenticating",
            "associating",
            "performingWPA2Handshake",
            "connected",
            "disconnecting",
            "failed",
            "recoveryRequired",
        )
        for value, name in enumerate(state_names):
            with self.subTest(state=name):
                self.assertIn(f"{name} = {value}", cpp)
                self.assertIn(f"case {name} = {value}", swift)

        capabilities = {
            "passiveScan": 0,
            "activeScan": 1,
            "monitorMode": 2,
            "rawInjection": 3,
            "stationManagement": 8,
            "wpa2Personal": 9,
            "ccmp": 10,
            "ethernetDataPlane": 11,
            "nativeNetworkInterface": 12,
        }
        for name, shift in capabilities.items():
            with self.subTest(capability=name):
                self.assertRegex(
                    cpp,
                    rf"{name}\s*=\s*1ULL\s*<<\s*{shift}U",
                )
                self.assertIn(
                    f"static let {name} = Self(rawValue: 1 << {shift})",
                    swift,
                )

    def test_station_connection_boundary_is_versioned_and_bounded(
        self,
    ) -> None:
        header = read("Driver/Include/StationOperationWire.hpp")
        connection_header = read(
            "Driver/Include/StationConnectionControl.hpp"
        )
        session_header = read("Driver/Include/StationManagementSession.hpp")
        codec = read("Driver/Source/StationOperationWire.cpp")
        user_client = read("Extension/AlfaDiagnosticUserClient.cpp")
        project = read("AlfaMacDriver.xcodeproj/project.pbxproj")

        self.assertIn("kStationOperationWireVersion = 1", header)
        self.assertIn("kStationStartRequestHeaderWireSize = 48", header)
        self.assertIn(
            "kMaximumStationStartRequestWireSize =",
            header,
        )
        self.assertIn("kStationOperationStatusWireSize = 64", header)
        self.assertIn("StationManagementFrameTransmitter", session_header)
        self.assertIn("beginShutdown() noexcept", session_header)

        sensitive_terms = ("password", "passphrase", "credential", "pmk", "ptk", "gtk")
        contract_text = (header + session_header + codec).lower()
        for term in sensitive_terms:
            with self.subTest(sensitive_term=term):
                self.assertNotIn(term, contract_text)

        self.assertIn("kStationConnectSelector = 29", connection_header)
        self.assertIn("kStationSecurePortSelector = 35", connection_header)
        self.assertIn(
            "kStationSecurityProfileSelector = 36",
            connection_header,
        )
        self.assertIn(
            "kStationReplaceGroupKeySelector = 37",
            connection_header,
        )
        self.assertIn(
            "kMaximumStationConnectRequestWireSize",
            connection_header,
        )
        self.assertIn("kMaximumStationEapolWireSize", connection_header)
        self.assertIn(
            "kLegacyStationKeyRequestWireSize = 48",
            connection_header,
        )
        self.assertIn("kStationKeyRequestWireSize = 56", connection_header)
        self.assertIn(
            "kLegacyStationGroupKeyRequestWireSize = 32",
            connection_header,
        )
        self.assertIn(
            "kStationGroupKeyRequestWireSize = 40",
            connection_header,
        )
        self.assertIn(
            "kStationSecurityProfileWireSize =",
            connection_header,
        )
        self.assertIn(
            "handleStationConnectionControl",
            user_client,
        )
        self.assertIn(
            "&kStationConnectionDispatch",
            user_client,
        )
        self.assertIn(
            "Driver/Source/StationManagementSession.cpp",
            project,
        )
        self.assertIn(
            "Driver/Source/StationOperationWire.cpp",
            project,
        )
        self.assertIn(
            "Driver/Source/StationConnectionControl.cpp",
            project,
        )
        self.assertIn(
            "Driver/Source/StationConnectionControlWire.cpp",
            project,
        )

    def test_station_transport_is_internal_and_has_bounded_rx_ownership(
        self,
    ) -> None:
        driver = read("Extension/AlfaUsbDriver.cpp")
        rx_header = read("Extension/DriverKitRxEngine.hpp")
        rx_source = read("Extension/DriverKitRxEngine.cpp")
        driver_iig = read("Extension/AlfaUsbDriver.iig")
        user_client = read("Extension/AlfaDiagnosticUserClient.cpp")
        project = read("AlfaMacDriver.xcodeproj/project.pbxproj")

        self.assertIn(
            "Mt7921StationManagementTransmitter",
            driver,
        )
        self.assertIn("StationManagementRuntime", driver)
        self.assertIn(
            "setStationManagementReceiver(",
            driver,
        )
        self.assertIn(
            "setStationManagementReceiver(\n"
            "          firmwareGraph->stationConnectionControl)",
            driver,
        )
        self.assertLess(
            driver.index("graph->stationRuntime->beginShutdown();"),
            driver.index("graph->mcuClient->cancel();"),
        )

        self.assertIn("kStationFrameQueueCapacity = 32", rx_header)
        self.assertIn(
            "kCommandResponseTransferSlotCount = 128", rx_header
        )
        self.assertIn("kPacketDataTransferSlotCount = 128", rx_header)
        self.assertIn(
            "kCommandResponseTransferSlotCount + "
            "kPacketDataTransferSlotCount",
            rx_header,
        )
        self.assertIn(
            "index < kCommandResponseTransferSlotCount", rx_source
        )
        self.assertIn("StationManagementQueue", rx_source)
        self.assertIn("DispatchAsync", rx_source)
        self.assertIn("cancelStationQueue();", rx_source)
        self.assertIn("queue->Cancel(", rx_source)
        self.assertIn("StationReorderTimerOccurred", driver_iig)
        self.assertIn(
            "CreateActionStationReorderTimerOccurred", rx_source
        )
        self.assertIn("stationReorderTimer_->WakeAtTime", rx_source)
        self.assertIn("receiveReorderTimeout", rx_source)
        self.assertIn("cancelStationReorderDeadline();", rx_source)

        self.assertNotIn("StationManagementRuntime", user_client)
        self.assertIn("StationConnectionControl", user_client)
        self.assertIn(
            "Driver/Source/Mt7921StationManagementTransmitter.cpp",
            project,
        )
        self.assertIn(
            "Driver/Source/StationManagementRuntime.cpp",
            project,
        )

    def test_station_phase_2c_keeps_hardware_programming_behind_a_safe_backend(
        self,
    ) -> None:
        coordinator = read(
            "Driver/Include/StationFirmwareCoordinator.hpp"
        )
        timer = read("Driver/Include/StationPhaseTimer.hpp")
        transmitter = read(
            "Driver/Source/Mt7921StationManagementTransmitter.cpp"
        )
        runtime = read("Driver/Source/StationManagementRuntime.cpp")
        driver = read("Extension/AlfaUsbDriver.cpp")
        user_client = read("Extension/AlfaDiagnosticUserClient.cpp")
        project = read("AlfaMacDriver.xcodeproj/project.pbxproj")

        self.assertIn("class StationFirmwareBackend", coordinator)
        self.assertIn("recoveryRequired", coordinator)
        self.assertIn("beginShutdown() noexcept", coordinator)
        self.assertIn("generation", timer)
        self.assertIn("waitingForTxStatus", timer)
        self.assertIn("baselineSequence", transmitter)
        self.assertIn("Mt7921StationTxStatusGate::evaluate", runtime)
        self.assertIn("receivedStationTransmitStatus", runtime)
        self.assertIn(
            "stationTxStatusPending_",
            read("Extension/DriverKitRxEngine.cpp"),
        )
        self.assertIn("*firmwareGraph->dataPacketSink,", driver)
        self.assertIn("ivars->rxEngine);", driver)

        self.assertNotIn("StationFirmwareCoordinator", user_client)
        self.assertNotIn("pollTransmitStatus", user_client)
        for source in (
            "Driver/Source/StationFirmwareCoordinator.cpp",
            "Driver/Source/StationPhaseTimer.cpp",
            "Driver/Source/Mt7921StationTxStatusGate.cpp",
        ):
            with self.subTest(source=source):
                self.assertIn(source, project)

    def test_large_capture_outputs_support_memory_descriptors(self) -> None:
        source = read("Extension/AlfaDiagnosticUserClient.cpp")
        capture_start = source.index(
            "kern_return_t handleCaptureControl"
        )
        capture_end = source.index(
            "constexpr IOUserClientMethodDispatch kCaptureDispatch"
        )
        capture_handler = source[capture_start:capture_end]

        self.assertNotIn(
            "structureOutputDescriptor != nullptr",
            capture_handler,
        )
        self.assertIn(
            "return writeStructureOutput(arguments, output);",
            capture_handler,
        )
        self.assertIn(
            "structureOutputDescriptor->CreateMapping(",
            source,
        )
        self.assertIn(
            "static_cast<uint64_t>(output.size())",
            source,
        )
        self.assertIn(
            "arguments->structureOutputMaximumSize = output.size();",
            source,
        )

    def test_application_keeps_extension_request_alive_until_completion(
        self,
    ) -> None:
        source = read("App/ApplicationModel.swift")

        approval_start = source.index(
            "func requestNeedsUserApproval"
        )
        completion_start = source.index(
            "func request(", approval_start + 1
        )
        approval_body = source[approval_start:completion_start]

        self.assertIn("private var pendingExtensionOperation", source)
        self.assertIn("isExtensionRequestPending = true", approval_body)
        self.assertIn("then return to AlfaMacDriver", approval_body)
        self.assertIn("case .completed:", source)
        self.assertIn("case .willCompleteAfterReboot:", source)
        self.assertIn("pendingExtensionOperation = nil", source)
        self.assertIn("isExtensionRequestPending = false", source)
        self.assertNotIn("NSApp.terminate(nil)", source)

    def test_application_blocks_early_quit_during_system_request(
        self,
    ) -> None:
        main_source = read("App/main.swift")
        model_source = read("App/ApplicationModel.swift")

        self.assertIn("applicationShouldTerminate(", main_source)
        self.assertIn(".terminateCancel", main_source)
        self.assertIn("func windowShouldClose", main_source)
        self.assertIn("model.canTerminateApplication()", main_source)
        self.assertIn(
            "applicationShouldTerminateAfterLastWindowClosed",
            main_source,
        )
        self.assertIn("func canTerminateApplication()", model_source)
        self.assertIn("guard !isScanning", model_source)
        self.assertIn(
            "guard !isExtensionRequestPending",
            model_source,
        )

    def test_successful_connection_closes_password_sheet_and_shows_status(
        self,
    ) -> None:
        model_source = read("App/ApplicationModel.swift")
        view_source = read("App/MainView.swift")

        submit_start = model_source.index("func submitConnection()")
        submit_end = model_source.index(
            "func disconnectNetwork()", submit_start
        )
        submit_body = model_source[submit_start:submit_end]
        connected = submit_body.index('title: "Connected"')
        close_sheet = submit_body.index(
            "isConnectionSheetPresented = false"
        )
        monitor = submit_body.index("startConnectionMonitor")

        self.assertLess(connected, close_sheet)
        self.assertLess(close_sheet, monitor)
        self.assertIn("connectionState: model.connectionState", view_source)
        self.assertIn("disconnect: model.disconnectNetwork", view_source)
        self.assertIn('return "Connected"', view_source)
        self.assertIn('value: "Connected"', view_source)
        self.assertIn('? "Disconnect" : "Connect"', view_source)

    def test_production_application_has_no_demo_network_path(self) -> None:
        model_source = read("App/ApplicationModel.swift")
        view_source = read("App/MainView.swift")
        presentation_source = read("App/NetworkPresentation.swift")

        production_source = model_source + view_source + presentation_source
        self.assertNotIn("Demo", production_source)
        self.assertNotIn("demo", production_source)


if __name__ == "__main__":
    unittest.main()
