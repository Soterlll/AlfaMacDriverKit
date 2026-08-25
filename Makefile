CC := xcrun clang
CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -Werror
CXX := xcrun clang++
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -Werror -IDriver/Include
SWIFTC := xcrun swiftc
BUILD_DIR := build
SWIFT_DECODER_TEST_BIN := $(BUILD_DIR)/diagnostic_snapshot_decoder_tests
SWIFT_DECODER_TEST_SOURCES := App/DiagnosticSnapshotDecoder.swift Tests/DiagnosticSnapshotDecoderTests.swift
SWIFT_CLIENT_TEST_BIN := $(BUILD_DIR)/diagnostic_client_tests
SWIFT_CLIENT_TEST_SOURCES := App/DiagnosticSnapshotDecoder.swift App/DiagnosticClient.swift Tests/DiagnosticClientTests.swift
SWIFT_PRESENTER_TEST_BIN := $(BUILD_DIR)/diagnostic_snapshot_presenter_tests
SWIFT_PRESENTER_TEST_SOURCES := App/DiagnosticSnapshotDecoder.swift App/DiagnosticSnapshotPresenter.swift Tests/DiagnosticSnapshotPresenterTests.swift
SWIFT_GATE_TEST_BIN := $(BUILD_DIR)/diagnostic_feature_gate_tests
SWIFT_GATE_TEST_SOURCES := App/DiagnosticFeatureGate.swift Tests/DiagnosticFeatureGateTests.swift
SWIFT_GATE_ENABLED_TEST_BIN := $(BUILD_DIR)/diagnostic_feature_gate_enabled_tests
SWIFT_FIRMWARE_CLIENT_TEST_BIN := $(BUILD_DIR)/firmware_client_tests
SWIFT_FIRMWARE_CLIENT_TEST_SOURCES := App/FirmwareClient.swift Tests/FirmwareClientTests.swift
SWIFT_RADIO_CLIENT_TEST_BIN := $(BUILD_DIR)/radio_client_tests
SWIFT_RADIO_CLIENT_TEST_SOURCES := App/FirmwareClient.swift App/RadioClient.swift Tests/RadioClientTests.swift
SWIFT_STATION_CLIENT_TEST_BIN := $(BUILD_DIR)/station_client_tests
SWIFT_STATION_CLIENT_TEST_SOURCES := App/FirmwareClient.swift App/StationClient.swift Tests/StationClientTests.swift
SWIFT_MANAGED_CONNECTION_TEST_BIN := $(BUILD_DIR)/managed_connection_service_tests
SWIFT_MANAGED_CONNECTION_TEST_SOURCES := App/FirmwareClient.swift App/RadioClient.swift App/CaptureClient.swift App/NetworkPresentation.swift App/StationClient.swift App/WPA2PersonalSecurity.swift App/ManagedConnectionService.swift Tests/ManagedConnectionServiceTests.swift
SWIFT_WPA2_SECURITY_TEST_BIN := $(BUILD_DIR)/wpa2_personal_security_tests
SWIFT_WPA2_SECURITY_TEST_SOURCES := App/WPA2PersonalSecurity.swift Tests/WPA2PersonalSecurityTests.swift
SWIFT_CAPTURE_CLIENT_TEST_BIN := $(BUILD_DIR)/capture_client_tests
SWIFT_CAPTURE_CLIENT_TEST_SOURCES := App/FirmwareClient.swift App/RadioClient.swift App/CaptureClient.swift Tests/CaptureClientTests.swift
SWIFT_INJECTION_CLIENT_TEST_BIN := $(BUILD_DIR)/injection_client_tests
SWIFT_INJECTION_CLIENT_TEST_SOURCES := App/FirmwareClient.swift App/RadioClient.swift App/InjectionClient.swift Tests/InjectionClientTests.swift
SWIFT_PCAPNG_WRITER_TEST_BIN := $(BUILD_DIR)/pcapng_writer_tests
SWIFT_PCAPNG_WRITER_TEST_SOURCES := App/PcapngWriter.swift Tests/PcapngWriterTests.swift
SWIFT_PCAP_WRITER_TEST_BIN := $(BUILD_DIR)/pcap_writer_tests
SWIFT_PCAP_WRITER_TEST_SOURCES := App/PcapWriter.swift Tests/PcapWriterTests.swift
SWIFT_CLI_TEST_BIN := $(BUILD_DIR)/alfa_wlan_cli_tests
SWIFT_CLI_TEST_SOURCES := App/DiagnosticSnapshotDecoder.swift App/DiagnosticSnapshotPresenter.swift App/FirmwareClient.swift App/RadioClient.swift App/StationClient.swift App/CaptureClient.swift App/InjectionClient.swift App/PcapngWriter.swift App/PcapWriter.swift App/BluetoothClient.swift App/BluetoothL2CAP.swift App/BluetoothPresentation.swift App/BluetoothHIDBridge.swift App/BluetoothA2DP.swift App/BluetoothScanDumpCLI.swift Tools/alfa_wlan.swift Tests/AlfaWlanCLITests.swift
SWIFT_NETWORK_PRESENTATION_TEST_BIN := $(BUILD_DIR)/network_presentation_tests
SWIFT_NETWORK_PRESENTATION_TEST_SOURCES := App/FirmwareClient.swift App/RadioClient.swift App/CaptureClient.swift App/NetworkPresentation.swift Tests/NetworkPresentationTests.swift
SWIFT_NETWORK_SCAN_SERVICE_TEST_BIN := $(BUILD_DIR)/network_scan_service_tests
SWIFT_NETWORK_SCAN_SERVICE_TEST_SOURCES := App/FirmwareClient.swift App/RadioClient.swift App/CaptureClient.swift App/NetworkPresentation.swift App/NetworkScanService.swift Tests/NetworkScanServiceTests.swift
SWIFT_BLUETOOTH_CLIENT_TEST_BIN := $(BUILD_DIR)/bluetooth_client_tests
SWIFT_BLUETOOTH_CLIENT_TEST_SOURCES := App/BluetoothClient.swift App/BluetoothL2CAP.swift Tests/BluetoothClientTests.swift
SWIFT_BLUETOOTH_PRESENTATION_TEST_BIN := $(BUILD_DIR)/bluetooth_presentation_tests
SWIFT_BLUETOOTH_PRESENTATION_TEST_SOURCES := App/BluetoothPresentation.swift Tests/BluetoothPresentationTests.swift
SWIFT_BLUETOOTH_L2CAP_TEST_BIN := $(BUILD_DIR)/bluetooth_l2cap_tests
SWIFT_BLUETOOTH_L2CAP_TEST_SOURCES := App/BluetoothClient.swift App/BluetoothL2CAP.swift Tests/BluetoothL2CAPTests.swift
SWIFT_BLUETOOTH_HID_TEST_BIN := $(BUILD_DIR)/bluetooth_hid_profile_tests
SWIFT_BLUETOOTH_HID_TEST_SOURCES := App/BluetoothClient.swift App/BluetoothL2CAP.swift App/BluetoothHIDBridge.swift App/BluetoothHIDProfile.swift Tests/BluetoothHIDProfileTests.swift
SWIFT_BLUETOOTH_A2DP_TEST_BIN := $(BUILD_DIR)/bluetooth_a2dp_tests
SWIFT_BLUETOOTH_A2DP_TEST_SOURCES := App/BluetoothClient.swift App/BluetoothL2CAP.swift App/BluetoothA2DP.swift Tests/BluetoothA2DPTests.swift
SBC_BRIDGE_TEST_OBJECTS := $(BUILD_DIR)/AlfaSBCBridge.o $(BUILD_DIR)/sbc.o $(BUILD_DIR)/sbc_primitives.o
PCAPNG_STREAM_TEST_BIN := $(BUILD_DIR)/alfa_pcapng_stream_tests
SANITIZED_PCAPNG_STREAM_TEST_BIN := $(BUILD_DIR)/alfa_pcapng_stream_tests_sanitized
PCAPNG_STREAM_TEST_SOURCES := Tests/AlfaPcapngStreamTests.c Tools/Kismet/AlfaPcapngStream.c
KISMET_CAPTURE_CHECK := $(BUILD_DIR)/kismet_capture_adapter.check
KISMET_PLUGIN_CHECK := $(BUILD_DIR)/kismet_plugin.check
TOOL_ADAPTER_TEST_CHECK := $(BUILD_DIR)/tool_adapter_tests.check
SIGNED_APP_VERIFIER_TEST_CHECK := $(BUILD_DIR)/signed_app_verifier_tests.check
DRIVER_SERVICE_CONTRACT_TEST_CHECK := $(BUILD_DIR)/driver_service_contract_tests.check
NETWORKING_FEASIBILITY_CHECK := $(BUILD_DIR)/networking_driverkit_feasibility.check
BLUETOOTH_DRIVERKIT_FEASIBILITY_CHECK := $(BUILD_DIR)/bluetooth_driverkit_feasibility.check
BLUETOOTH_DRIVERKIT_PROBE_CONTRACT_CHECK := $(BUILD_DIR)/bluetooth_driverkit_probe_contract.check
NETWORKING_PROBE_CONTRACT_CHECK := $(BUILD_DIR)/networking_probe_contract.check
NETWORKING_RUNTIME_VERIFIER_TEST_CHECK := $(BUILD_DIR)/networking_runtime_verifier_tests.check
KISMET_SOURCE_DIR ?=
SIGNED_APP ?=
ALFA_WLAN_BIN := $(BUILD_DIR)/alfa-wlan
ALFA_WLAN_SOURCES := App/DiagnosticSnapshotDecoder.swift App/DiagnosticSnapshotPresenter.swift App/FirmwareClient.swift App/RadioClient.swift App/StationClient.swift App/CaptureClient.swift App/InjectionClient.swift App/PcapngWriter.swift App/PcapWriter.swift Tools/alfa_wlan.swift Tools/alfa_wlan_main.swift
TEST_BIN := $(BUILD_DIR)/radio_types_tests
SANITIZED_TEST_BIN := $(BUILD_DIR)/radio_types_tests_sanitized
TEST_SOURCES := Tests/RadioTypesTests.cpp Driver/Source/Mt7921AuDriver.cpp Driver/Source/Mt7921RegisterTransport.cpp
FIRMWARE_TEST_BIN := $(BUILD_DIR)/firmware_parser_tests
SANITIZED_FIRMWARE_TEST_BIN := $(BUILD_DIR)/firmware_parser_tests_sanitized
FIRMWARE_TEST_SOURCES := Tests/FirmwareParserTests.cpp Driver/Source/FirmwareParser.cpp
BLUETOOTH_FIRMWARE_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_firmware_parser_tests
SANITIZED_BLUETOOTH_FIRMWARE_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_firmware_parser_tests_sanitized
BLUETOOTH_FIRMWARE_TEST_SOURCES := Tests/Mt7921BluetoothFirmwareParserTests.cpp Driver/Source/Mt7921BluetoothFirmwareParser.cpp
BLUETOOTH_HCI_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_hci_tests
SANITIZED_BLUETOOTH_HCI_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_hci_tests_sanitized
BLUETOOTH_HCI_TEST_SOURCES := Tests/Mt7921BluetoothHciTests.cpp Driver/Source/Mt7921BluetoothHci.cpp
BLUETOOTH_USB_TRANSPORT_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_usb_transport_tests
SANITIZED_BLUETOOTH_USB_TRANSPORT_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_usb_transport_tests_sanitized
BLUETOOTH_USB_TRANSPORT_TEST_SOURCES := Tests/Mt7921BluetoothUsbTransportTests.cpp Driver/Source/Mt7921BluetoothUsbTransport.cpp Driver/Source/Mt7921BluetoothWmt.cpp Driver/Source/Mt7921BluetoothHci.cpp
BLUETOOTH_DOWNLOAD_PLAN_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_firmware_download_plan_tests
SANITIZED_BLUETOOTH_DOWNLOAD_PLAN_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_firmware_download_plan_tests_sanitized
BLUETOOTH_DOWNLOAD_PLAN_TEST_SOURCES := Tests/Mt7921BluetoothFirmwareDownloadPlanTests.cpp Driver/Source/Mt7921BluetoothFirmwareDownloadPlan.cpp
BLUETOOTH_FIRMWARE_SESSION_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_firmware_session_tests
SANITIZED_BLUETOOTH_FIRMWARE_SESSION_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_firmware_session_tests_sanitized
BLUETOOTH_FIRMWARE_SESSION_TEST_SOURCES := Tests/Mt7921BluetoothFirmwareSessionTests.cpp Driver/Source/Mt7921BluetoothFirmwareSession.cpp
BLUETOOTH_USB_INTERFACE_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_usb_interface_tests
SANITIZED_BLUETOOTH_USB_INTERFACE_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_usb_interface_tests_sanitized
BLUETOOTH_USB_INTERFACE_TEST_SOURCES := Tests/Mt7921BluetoothUsbInterfaceTests.cpp Driver/Source/Mt7921BluetoothUsbInterface.cpp
BLUETOOTH_FIRMWARE_LOADER_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_firmware_loader_tests
SANITIZED_BLUETOOTH_FIRMWARE_LOADER_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_firmware_loader_tests_sanitized
BLUETOOTH_FIRMWARE_LOADER_TEST_SOURCES := Tests/Mt7921BluetoothFirmwareLoaderTests.cpp Driver/Source/Mt7921BluetoothFirmwareLoader.cpp Driver/Source/Mt7921BluetoothFirmwareParser.cpp Driver/Source/Mt7921BluetoothFirmwareDownloadPlan.cpp Driver/Source/Mt7921BluetoothFirmwareSession.cpp Driver/Source/Mt7921BluetoothUsbTransport.cpp Driver/Source/Mt7921BluetoothWmt.cpp Driver/Source/Mt7921BluetoothHci.cpp
BLUETOOTH_INITIALIZER_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_initializer_tests
SANITIZED_BLUETOOTH_INITIALIZER_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_initializer_tests_sanitized
BLUETOOTH_INITIALIZER_TEST_SOURCES := Tests/Mt7921BluetoothInitializerTests.cpp Driver/Source/Mt7921BluetoothInitializer.cpp Driver/Source/Mt7921BluetoothFirmwareLoader.cpp Driver/Source/Mt7921BluetoothFirmwareParser.cpp Driver/Source/Mt7921BluetoothFirmwareDownloadPlan.cpp Driver/Source/Mt7921BluetoothFirmwareSession.cpp Driver/Source/Mt7921BluetoothUsbTransport.cpp Driver/Source/Mt7921BluetoothWmt.cpp Driver/Source/Mt7921BluetoothHci.cpp
BLUETOOTH_STAGING_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_firmware_staging_service_tests
SANITIZED_BLUETOOTH_STAGING_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_firmware_staging_service_tests_sanitized
BLUETOOTH_STAGING_TEST_SOURCES := Tests/Mt7921BluetoothFirmwareStagingServiceTests.cpp Driver/Source/Mt7921BluetoothFirmwareStagingService.cpp
BLUETOOTH_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_control_tests
SANITIZED_BLUETOOTH_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_bluetooth_control_tests_sanitized
BLUETOOTH_CONTROL_TEST_SOURCES := Tests/Mt7921BluetoothControlTests.cpp Driver/Source/Mt7921BluetoothControl.cpp Driver/Source/Mt7921BluetoothFirmwareStagingService.cpp
PLAN_TEST_BIN := $(BUILD_DIR)/firmware_download_plan_tests
SANITIZED_PLAN_TEST_BIN := $(BUILD_DIR)/firmware_download_plan_tests_sanitized
PLAN_TEST_SOURCES := Tests/FirmwareDownloadPlanTests.cpp Driver/Source/FirmwareDownloadPlan.cpp
FIRMWARE_INSPECT_BIN := $(BUILD_DIR)/firmware_inspect
LOADER_TEST_BIN := $(BUILD_DIR)/firmware_loader_tests
SANITIZED_LOADER_TEST_BIN := $(BUILD_DIR)/firmware_loader_tests_sanitized
LOADER_TEST_SOURCES := Tests/FirmwareLoaderTests.cpp Driver/Source/FirmwareLoader.cpp
PROTOCOL_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_protocol_tests
SANITIZED_PROTOCOL_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_protocol_tests_sanitized
PROTOCOL_TEST_SOURCES := Tests/Mt7921FirmwareProtocolTests.cpp Driver/Source/Mt7921FirmwareProtocol.cpp
RESPONSE_TEST_BIN := $(BUILD_DIR)/mt7921_mcu_response_tests
SANITIZED_RESPONSE_TEST_BIN := $(BUILD_DIR)/mt7921_mcu_response_tests_sanitized
RESPONSE_TEST_SOURCES := Tests/Mt7921McuResponseTests.cpp Driver/Source/Mt7921McuResponse.cpp
WAITER_TEST_BIN := $(BUILD_DIR)/mt7921_mcu_response_waiter_tests
SANITIZED_WAITER_TEST_BIN := $(BUILD_DIR)/mt7921_mcu_response_waiter_tests_sanitized
WAITER_TEST_SOURCES := Tests/Mt7921McuResponseWaiterTests.cpp Driver/Source/Mt7921McuResponseWaiter.cpp Driver/Source/Mt7921McuResponse.cpp
FIRMWARE_RESPONSE_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_response_tests
SANITIZED_FIRMWARE_RESPONSE_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_response_tests_sanitized
FIRMWARE_RESPONSE_TEST_SOURCES := Tests/Mt7921FirmwareResponseTests.cpp Driver/Source/Mt7921FirmwareResponse.cpp
COMMAND_CLIENT_TEST_BIN := $(BUILD_DIR)/mt7921_mcu_command_client_tests
SANITIZED_COMMAND_CLIENT_TEST_BIN := $(BUILD_DIR)/mt7921_mcu_command_client_tests_sanitized
COMMAND_CLIENT_TEST_SOURCES := Tests/Mt7921McuCommandClientTests.cpp Driver/Source/Mt7921McuCommandClient.cpp Driver/Source/Mt7921FirmwareProtocol.cpp Driver/Source/Mt7921McuResponseWaiter.cpp Driver/Source/Mt7921McuResponse.cpp
DOWNLOAD_MODE_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_download_mode_tests
SANITIZED_DOWNLOAD_MODE_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_download_mode_tests_sanitized
DOWNLOAD_MODE_TEST_SOURCES := Tests/Mt7921FirmwareDownloadModeTests.cpp Driver/Source/Mt7921FirmwareDownloadMode.cpp
FIRMWARE_TRANSPORT_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_transport_tests
SANITIZED_FIRMWARE_TRANSPORT_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_transport_tests_sanitized
FIRMWARE_TRANSPORT_TEST_SOURCES := Tests/Mt7921FirmwareTransportTests.cpp Driver/Source/Mt7921FirmwareTransport.cpp Driver/Source/FirmwareLoader.cpp Driver/Source/Mt7921FirmwareDownloadMode.cpp Driver/Source/Mt7921FirmwareProtocol.cpp Driver/Source/Mt7921FirmwareResponse.cpp
PIPELINE_TEST_BIN := $(BUILD_DIR)/firmware_pipeline_integration_tests
SANITIZED_PIPELINE_TEST_BIN := $(BUILD_DIR)/firmware_pipeline_integration_tests_sanitized
PIPELINE_TEST_SOURCES := Tests/FirmwarePipelineIntegrationTests.cpp Driver/Source/FirmwareLoader.cpp Driver/Source/Mt7921FirmwareTransport.cpp Driver/Source/Mt7921FirmwareDownloadMode.cpp Driver/Source/Mt7921FirmwareProtocol.cpp Driver/Source/Mt7921FirmwareResponse.cpp Driver/Source/Mt7921McuCommandClient.cpp Driver/Source/Mt7921McuResponseWaiter.cpp Driver/Source/Mt7921McuResponse.cpp
DMA_TEST_BIN := $(BUILD_DIR)/mt7921_dma_initializer_tests
SANITIZED_DMA_TEST_BIN := $(BUILD_DIR)/mt7921_dma_initializer_tests_sanitized
DMA_TEST_SOURCES := Tests/Mt7921DmaInitializerTests.cpp Driver/Source/Mt7921DmaInitializer.cpp
UHW_TEST_BIN := $(BUILD_DIR)/mt7921_uhw_transport_tests
SANITIZED_UHW_TEST_BIN := $(BUILD_DIR)/mt7921_uhw_transport_tests_sanitized
UHW_TEST_SOURCES := Tests/Mt7921UhwTransportTests.cpp Driver/Source/Mt7921UhwRegisterTransport.cpp Driver/Source/Mt7921EndpointResetController.cpp
DMA_CONFIGURATOR_TEST_BIN := $(BUILD_DIR)/mt7921_usb_dma_configurator_tests
SANITIZED_DMA_CONFIGURATOR_TEST_BIN := $(BUILD_DIR)/mt7921_usb_dma_configurator_tests_sanitized
DMA_CONFIGURATOR_TEST_SOURCES := Tests/Mt7921UsbDmaConfiguratorTests.cpp Driver/Source/Mt7921UsbDmaConfigurator.cpp
WFSYS_RESET_TEST_BIN := $(BUILD_DIR)/mt7921_wfsys_reset_controller_tests
SANITIZED_WFSYS_RESET_TEST_BIN := $(BUILD_DIR)/mt7921_wfsys_reset_controller_tests_sanitized
WFSYS_RESET_TEST_SOURCES := Tests/Mt7921WfsysResetControllerTests.cpp Driver/Source/Mt7921WfsysResetController.cpp
DMA_RECOVERY_INTEGRATION_TEST_BIN := $(BUILD_DIR)/usb_dma_recovery_integration_tests
SANITIZED_DMA_RECOVERY_INTEGRATION_TEST_BIN := $(BUILD_DIR)/usb_dma_recovery_integration_tests_sanitized
DMA_RECOVERY_INTEGRATION_TEST_SOURCES := Tests/UsbDmaRecoveryIntegrationTests.cpp Driver/Source/Mt7921DmaInitializer.cpp Driver/Source/Mt7921EndpointResetController.cpp Driver/Source/Mt7921UsbDmaConfigurator.cpp Driver/Source/Mt7921WfsysResetController.cpp
HARDWARE_DIAGNOSTICS_TEST_BIN := $(BUILD_DIR)/mt7921_hardware_diagnostics_tests
SANITIZED_HARDWARE_DIAGNOSTICS_TEST_BIN := $(BUILD_DIR)/mt7921_hardware_diagnostics_tests_sanitized
HARDWARE_DIAGNOSTICS_TEST_SOURCES := Tests/Mt7921HardwareDiagnosticsTests.cpp Driver/Source/Mt7921HardwareDiagnostics.cpp
HARDWARE_ASSESSMENT_TEST_BIN := $(BUILD_DIR)/mt7921_hardware_assessment_tests
SANITIZED_HARDWARE_ASSESSMENT_TEST_BIN := $(BUILD_DIR)/mt7921_hardware_assessment_tests_sanitized
HARDWARE_ASSESSMENT_TEST_SOURCES := Tests/Mt7921HardwareAssessmentTests.cpp Driver/Source/Mt7921HardwareAssessment.cpp
DIAGNOSTIC_SERVICE_TEST_BIN := $(BUILD_DIR)/mt7921_diagnostic_service_tests
SANITIZED_DIAGNOSTIC_SERVICE_TEST_BIN := $(BUILD_DIR)/mt7921_diagnostic_service_tests_sanitized
DIAGNOSTIC_SERVICE_TEST_SOURCES := Tests/Mt7921DiagnosticServiceTests.cpp Driver/Source/Mt7921DiagnosticService.cpp Driver/Source/Mt7921HardwareDiagnostics.cpp Driver/Source/Mt7921HardwareAssessment.cpp
DIAGNOSTIC_WIRE_TEST_BIN := $(BUILD_DIR)/mt7921_diagnostic_wire_format_tests
SANITIZED_DIAGNOSTIC_WIRE_TEST_BIN := $(BUILD_DIR)/mt7921_diagnostic_wire_format_tests_sanitized
DIAGNOSTIC_WIRE_TEST_SOURCES := Tests/Mt7921DiagnosticWireFormatTests.cpp Driver/Source/Mt7921DiagnosticWireFormat.cpp
DIAGNOSTIC_REQUEST_TEST_BIN := $(BUILD_DIR)/mt7921_diagnostic_request_handler_tests
SANITIZED_DIAGNOSTIC_REQUEST_TEST_BIN := $(BUILD_DIR)/mt7921_diagnostic_request_handler_tests_sanitized
DIAGNOSTIC_REQUEST_TEST_SOURCES := Tests/Mt7921DiagnosticRequestHandlerTests.cpp Driver/Source/Mt7921DiagnosticRequestHandler.cpp Driver/Source/Mt7921DiagnosticWireFormat.cpp
DIAGNOSTIC_RUNTIME_TEST_BIN := $(BUILD_DIR)/mt7921_diagnostic_runtime_tests
SANITIZED_DIAGNOSTIC_RUNTIME_TEST_BIN := $(BUILD_DIR)/mt7921_diagnostic_runtime_tests_sanitized
DIAGNOSTIC_RUNTIME_TEST_SOURCES := Tests/Mt7921DiagnosticRuntimeTests.cpp Driver/Source/Mt7921DiagnosticRuntime.cpp Driver/Source/Mt7921DiagnosticRequestHandler.cpp Driver/Source/Mt7921DiagnosticWireFormat.cpp Driver/Source/Mt7921DiagnosticService.cpp Driver/Source/Mt7921HardwareDiagnostics.cpp Driver/Source/Mt7921HardwareAssessment.cpp
USB_RX_PARSER_TEST_BIN := $(BUILD_DIR)/mt7921_usb_rx_parser_tests
SANITIZED_USB_RX_PARSER_TEST_BIN := $(BUILD_DIR)/mt7921_usb_rx_parser_tests_sanitized
USB_RX_PARSER_TEST_SOURCES := Tests/Mt7921UsbRxParserTests.cpp Driver/Source/Mt7921UsbRxParser.cpp
RADIOTAP_ENCODER_TEST_BIN := $(BUILD_DIR)/radiotap_encoder_tests
SANITIZED_RADIOTAP_ENCODER_TEST_BIN := $(BUILD_DIR)/radiotap_encoder_tests_sanitized
RADIOTAP_ENCODER_TEST_SOURCES := Tests/RadiotapEncoderTests.cpp Driver/Source/RadiotapEncoder.cpp
PCAPNG_ENCODER_TEST_BIN := $(BUILD_DIR)/pcapng_encoder_tests
SANITIZED_PCAPNG_ENCODER_TEST_BIN := $(BUILD_DIR)/pcapng_encoder_tests_sanitized
PCAPNG_ENCODER_TEST_SOURCES := Tests/PcapngEncoderTests.cpp Driver/Source/PcapngEncoder.cpp
PASSIVE_SCAN_PARSER_TEST_BIN := $(BUILD_DIR)/passive_scan_parser_tests
SANITIZED_PASSIVE_SCAN_PARSER_TEST_BIN := $(BUILD_DIR)/passive_scan_parser_tests_sanitized
PASSIVE_SCAN_PARSER_TEST_SOURCES := Tests/PassiveScanParserTests.cpp Driver/Source/PassiveScanParser.cpp
TXWI_ENCODER_TEST_BIN := $(BUILD_DIR)/mt7921_txwi_encoder_tests
SANITIZED_TXWI_ENCODER_TEST_BIN := $(BUILD_DIR)/mt7921_txwi_encoder_tests_sanitized
TXWI_ENCODER_TEST_SOURCES := Tests/Mt7921TxwiEncoderTests.cpp Driver/Source/Mt7921TxwiEncoder.cpp
MONITOR_PIPELINE_TEST_BIN := $(BUILD_DIR)/mt7921_monitor_pipeline_tests
SANITIZED_MONITOR_PIPELINE_TEST_BIN := $(BUILD_DIR)/mt7921_monitor_pipeline_tests_sanitized
MONITOR_PIPELINE_TEST_SOURCES := Tests/Mt7921MonitorPipelineTests.cpp Driver/Source/Mt7921MonitorPipeline.cpp Driver/Source/Mt7921UsbRxParser.cpp Driver/Source/RadiotapEncoder.cpp Driver/Source/PassiveScanParser.cpp
MCU_POWER_TEST_BIN := $(BUILD_DIR)/mt7921_mcu_power_controller_tests
SANITIZED_MCU_POWER_TEST_BIN := $(BUILD_DIR)/mt7921_mcu_power_controller_tests_sanitized
MCU_POWER_TEST_SOURCES := Tests/Mt7921McuPowerControllerTests.cpp Driver/Source/Mt7921McuPowerController.cpp
RADIO_PROTOCOL_TEST_BIN := $(BUILD_DIR)/mt7921_radio_protocol_tests
SANITIZED_RADIO_PROTOCOL_TEST_BIN := $(BUILD_DIR)/mt7921_radio_protocol_tests_sanitized
RADIO_PROTOCOL_TEST_SOURCES := Tests/Mt7921RadioProtocolTests.cpp Driver/Source/Mt7921RadioProtocol.cpp
RADIO_CONTROLLER_TEST_BIN := $(BUILD_DIR)/mt7921_radio_controller_tests
SANITIZED_RADIO_CONTROLLER_TEST_BIN := $(BUILD_DIR)/mt7921_radio_controller_tests_sanitized
RADIO_CONTROLLER_TEST_SOURCES := Tests/Mt7921RadioControllerTests.cpp Driver/Source/Mt7921RadioController.cpp Driver/Source/Mt7921RadioProtocol.cpp
RADIO_HARDWARE_TEST_BIN := $(BUILD_DIR)/mt7921_radio_hardware_tests
SANITIZED_RADIO_HARDWARE_TEST_BIN := $(BUILD_DIR)/mt7921_radio_hardware_tests_sanitized
RADIO_HARDWARE_TEST_SOURCES := Tests/Mt7921RadioHardwareTests.cpp Driver/Source/Mt7921RadioHardware.cpp Driver/Source/Mt7921RadioProtocol.cpp
RADIO_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_radio_control_tests
SANITIZED_RADIO_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_radio_control_tests_sanitized
RADIO_CONTROL_TEST_SOURCES := Tests/Mt7921RadioControlTests.cpp Driver/Source/Mt7921RadioControl.cpp Driver/Source/Mt7921RadioController.cpp Driver/Source/Mt7921RadioProtocol.cpp Driver/Source/Mt7921FirmwareStagingService.cpp
STATION_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_station_control_tests
SANITIZED_STATION_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_station_control_tests_sanitized
STATION_CONTROL_TEST_SOURCES := Tests/Mt7921StationControlTests.cpp Driver/Source/Mt7921StationControl.cpp
STATION_MANAGEMENT_TEST_BIN := $(BUILD_DIR)/station_management_frames_tests
SANITIZED_STATION_MANAGEMENT_TEST_BIN := $(BUILD_DIR)/station_management_frames_tests_sanitized
STATION_MANAGEMENT_TEST_SOURCES := Tests/StationManagementFramesTests.cpp Driver/Source/StationManagementFrames.cpp
STATION_STATE_MACHINE_TEST_BIN := $(BUILD_DIR)/station_management_state_machine_tests
SANITIZED_STATION_STATE_MACHINE_TEST_BIN := $(BUILD_DIR)/station_management_state_machine_tests_sanitized
STATION_STATE_MACHINE_TEST_SOURCES := Tests/StationManagementStateMachineTests.cpp Driver/Source/StationManagementStateMachine.cpp Driver/Source/StationManagementFrames.cpp
STATION_SESSION_TEST_BIN := $(BUILD_DIR)/station_management_session_tests
SANITIZED_STATION_SESSION_TEST_BIN := $(BUILD_DIR)/station_management_session_tests_sanitized
STATION_SESSION_TEST_SOURCES := Tests/StationManagementSessionTests.cpp Driver/Source/StationManagementSession.cpp Driver/Source/StationManagementStateMachine.cpp Driver/Source/StationManagementFrames.cpp
STATION_OPERATION_WIRE_TEST_BIN := $(BUILD_DIR)/station_operation_wire_tests
SANITIZED_STATION_OPERATION_WIRE_TEST_BIN := $(BUILD_DIR)/station_operation_wire_tests_sanitized
STATION_OPERATION_WIRE_TEST_SOURCES := Tests/StationOperationWireTests.cpp Driver/Source/StationOperationWire.cpp Driver/Source/StationManagementSession.cpp Driver/Source/StationManagementStateMachine.cpp Driver/Source/StationManagementFrames.cpp
STATION_CONNECTION_WIRE_TEST_BIN := $(BUILD_DIR)/station_connection_control_wire_tests
SANITIZED_STATION_CONNECTION_WIRE_TEST_BIN := $(BUILD_DIR)/station_connection_control_wire_tests_sanitized
STATION_CONNECTION_WIRE_TEST_SOURCES := Tests/StationConnectionControlWireTests.cpp Driver/Source/StationConnectionControlWire.cpp
STATION_RUNTIME_TEST_BIN := $(BUILD_DIR)/station_management_runtime_tests
SANITIZED_STATION_RUNTIME_TEST_BIN := $(BUILD_DIR)/station_management_runtime_tests_sanitized
THREAD_SANITIZED_STATION_RUNTIME_TEST_BIN := $(BUILD_DIR)/station_management_runtime_tests_tsan
STATION_RUNTIME_TEST_SOURCES := Tests/StationManagementRuntimeTests.cpp Driver/Source/StationManagementRuntime.cpp Driver/Source/StationManagementSession.cpp Driver/Source/StationManagementStateMachine.cpp Driver/Source/StationManagementFrames.cpp Driver/Source/Mt7921StationTxStatusGate.cpp
STATION_TRANSMITTER_TEST_BIN := $(BUILD_DIR)/mt7921_station_management_transmitter_tests
SANITIZED_STATION_TRANSMITTER_TEST_BIN := $(BUILD_DIR)/mt7921_station_management_transmitter_tests_sanitized
STATION_TRANSMITTER_TEST_SOURCES := Tests/Mt7921StationManagementTransmitterTests.cpp Driver/Source/Mt7921StationManagementTransmitter.cpp Driver/Source/Mt7921RadioController.cpp Driver/Source/Mt7921RadioProtocol.cpp Driver/Source/Mt7921TxwiEncoder.cpp Driver/Source/StationManagementSession.cpp Driver/Source/StationManagementStateMachine.cpp Driver/Source/StationManagementFrames.cpp
STATION_FIRMWARE_TEST_BIN := $(BUILD_DIR)/station_firmware_coordinator_tests
SANITIZED_STATION_FIRMWARE_TEST_BIN := $(BUILD_DIR)/station_firmware_coordinator_tests_sanitized
STATION_FIRMWARE_TEST_SOURCES := Tests/StationFirmwareCoordinatorTests.cpp Driver/Source/StationFirmwareCoordinator.cpp
STATION_FIRMWARE_PROTOCOL_TEST_BIN := $(BUILD_DIR)/mt7921_station_firmware_protocol_tests
SANITIZED_STATION_FIRMWARE_PROTOCOL_TEST_BIN := $(BUILD_DIR)/mt7921_station_firmware_protocol_tests_sanitized
STATION_FIRMWARE_PROTOCOL_TEST_SOURCES := Tests/Mt7921StationFirmwareProtocolTests.cpp Driver/Source/Mt7921StationFirmwareProtocol.cpp Driver/Source/StationFirmwareCoordinator.cpp Driver/Source/StationSecurityCoordinator.cpp
STATION_PHASE_TIMER_TEST_BIN := $(BUILD_DIR)/station_phase_timer_tests
SANITIZED_STATION_PHASE_TIMER_TEST_BIN := $(BUILD_DIR)/station_phase_timer_tests_sanitized
STATION_PHASE_TIMER_TEST_SOURCES := Tests/StationPhaseTimerTests.cpp Driver/Source/StationPhaseTimer.cpp
STATION_ORCHESTRATOR_TEST_BIN := $(BUILD_DIR)/station_connection_orchestrator_tests
SANITIZED_STATION_ORCHESTRATOR_TEST_BIN := $(BUILD_DIR)/station_connection_orchestrator_tests_sanitized
STATION_ORCHESTRATOR_TEST_SOURCES := Tests/StationConnectionOrchestratorTests.cpp Driver/Source/StationConnectionOrchestrator.cpp Driver/Source/StationFirmwareCoordinator.cpp Driver/Source/StationManagementRuntime.cpp Driver/Source/StationManagementSession.cpp Driver/Source/StationManagementStateMachine.cpp Driver/Source/StationManagementFrames.cpp Driver/Source/Mt7921StationTxStatusGate.cpp Driver/Source/StationPhaseTimer.cpp
STATION_SECURITY_TEST_BIN := $(BUILD_DIR)/station_security_coordinator_tests
SANITIZED_STATION_SECURITY_TEST_BIN := $(BUILD_DIR)/station_security_coordinator_tests_sanitized
STATION_SECURITY_TEST_SOURCES := Tests/StationSecurityCoordinatorTests.cpp Driver/Source/StationSecurityCoordinator.cpp
STATION_DATA_PLANE_TEST_BIN := $(BUILD_DIR)/station_data_plane_tests
SANITIZED_STATION_DATA_PLANE_TEST_BIN := $(BUILD_DIR)/station_data_plane_tests_sanitized
STATION_DATA_PLANE_TEST_SOURCES := Tests/StationDataPlaneTests.cpp Driver/Source/StationDataPlane.cpp
STATION_DATA_PATH_TEST_BIN := $(BUILD_DIR)/mt7921_station_data_path_tests
SANITIZED_STATION_DATA_PATH_TEST_BIN := $(BUILD_DIR)/mt7921_station_data_path_tests_sanitized
STATION_DATA_PATH_TEST_SOURCES := Tests/Mt7921StationDataPathTests.cpp Driver/Source/Mt7921StationDataPath.cpp Driver/Source/StationDataPlane.cpp Driver/Source/Mt7921TxwiEncoder.cpp
STATION_TX_STATUS_GATE_TEST_BIN := $(BUILD_DIR)/mt7921_station_tx_status_gate_tests
SANITIZED_STATION_TX_STATUS_GATE_TEST_BIN := $(BUILD_DIR)/mt7921_station_tx_status_gate_tests_sanitized
STATION_TX_STATUS_GATE_TEST_SOURCES := Tests/Mt7921StationTxStatusGateTests.cpp Driver/Source/Mt7921StationTxStatusGate.cpp
SYNTHETIC_ETHERNET_TEST_BIN := $(BUILD_DIR)/synthetic_ethernet_core_tests
SANITIZED_SYNTHETIC_ETHERNET_TEST_BIN := $(BUILD_DIR)/synthetic_ethernet_core_tests_sanitized
SYNTHETIC_ETHERNET_TEST_SOURCES := Tests/SyntheticEthernetCoreTests.cpp Experiments/NetworkingDriverKitProbe/SyntheticEthernetCore.cpp
CAPTURE_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_capture_control_tests
SANITIZED_CAPTURE_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_capture_control_tests_sanitized
CAPTURE_CONTROL_TEST_SOURCES := Tests/Mt7921CaptureControlTests.cpp Driver/Source/Mt7921CaptureControl.cpp
INJECTION_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_injection_control_tests
SANITIZED_INJECTION_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_injection_control_tests_sanitized
INJECTION_CONTROL_TEST_SOURCES := Tests/Mt7921InjectionControlTests.cpp Driver/Source/Mt7921InjectionControl.cpp Driver/Source/Mt7921InjectionService.cpp Driver/Source/Mt7921TxwiEncoder.cpp Driver/Source/Mt7921RadioController.cpp Driver/Source/Mt7921RadioProtocol.cpp
DEVICE_INITIALIZER_TEST_BIN := $(BUILD_DIR)/mt7921_device_initializer_tests
SANITIZED_DEVICE_INITIALIZER_TEST_BIN := $(BUILD_DIR)/mt7921_device_initializer_tests_sanitized
DEVICE_INITIALIZER_TEST_SOURCES := Tests/Mt7921DeviceInitializerTests.cpp Driver/Source/Mt7921DeviceInitializer.cpp Driver/Source/Mt7921DiagnosticService.cpp Driver/Source/Mt7921HardwareDiagnostics.cpp Driver/Source/Mt7921HardwareAssessment.cpp Driver/Source/FirmwareParser.cpp Driver/Source/FirmwareDownloadPlan.cpp Driver/Source/FirmwareLoader.cpp Driver/Source/Mt7921FirmwareTransport.cpp Driver/Source/Mt7921FirmwareDownloadMode.cpp Driver/Source/Mt7921FirmwareProtocol.cpp Driver/Source/Mt7921FirmwareResponse.cpp
FIRMWARE_STAGING_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_staging_service_tests
SANITIZED_FIRMWARE_STAGING_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_staging_service_tests_sanitized
FIRMWARE_STAGING_TEST_SOURCES := Tests/Mt7921FirmwareStagingServiceTests.cpp Driver/Source/Mt7921FirmwareStagingService.cpp
FIRMWARE_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_control_tests
SANITIZED_FIRMWARE_CONTROL_TEST_BIN := $(BUILD_DIR)/mt7921_firmware_control_tests_sanitized
FIRMWARE_CONTROL_TEST_SOURCES := Tests/Mt7921FirmwareControlTests.cpp Driver/Source/Mt7921FirmwareControl.cpp Driver/Source/Mt7921FirmwareStagingService.cpp
RX_RESUBMIT_POLICY_TEST_BIN := $(BUILD_DIR)/mt7921_rx_resubmit_policy_tests
SANITIZED_RX_RESUBMIT_POLICY_TEST_BIN := $(BUILD_DIR)/mt7921_rx_resubmit_policy_tests_sanitized
RX_RESUBMIT_POLICY_TEST_SOURCES := Tests/Mt7921RxResubmitPolicyTests.cpp

.PHONY: test sanitize thread-sanitize alfa-wlan firmware-inspect kismet-adapter networking-feasibility bluetooth-driverkit-feasibility verify-public-tree verify-signed-app verify-local-adhoc-app clean

test: $(STATION_STATE_MACHINE_TEST_BIN) $(STATION_SESSION_TEST_BIN) $(STATION_OPERATION_WIRE_TEST_BIN) $(STATION_CONNECTION_WIRE_TEST_BIN) $(STATION_RUNTIME_TEST_BIN) $(STATION_TRANSMITTER_TEST_BIN) $(STATION_FIRMWARE_TEST_BIN) $(STATION_FIRMWARE_PROTOCOL_TEST_BIN) $(STATION_PHASE_TIMER_TEST_BIN) $(STATION_ORCHESTRATOR_TEST_BIN) $(STATION_SECURITY_TEST_BIN) $(STATION_DATA_PLANE_TEST_BIN) $(STATION_DATA_PATH_TEST_BIN) $(STATION_TX_STATUS_GATE_TEST_BIN) $(SYNTHETIC_ETHERNET_TEST_BIN) $(NETWORKING_PROBE_CONTRACT_CHECK) $(NETWORKING_RUNTIME_VERIFIER_TEST_CHECK)
test: $(BLUETOOTH_USB_TRANSPORT_TEST_BIN)
test: $(BLUETOOTH_DOWNLOAD_PLAN_TEST_BIN)
test: $(BLUETOOTH_FIRMWARE_SESSION_TEST_BIN)
test: $(BLUETOOTH_USB_INTERFACE_TEST_BIN)
test: $(BLUETOOTH_FIRMWARE_LOADER_TEST_BIN)
test: $(BLUETOOTH_INITIALIZER_TEST_BIN)
test: $(BLUETOOTH_STAGING_TEST_BIN) $(BLUETOOTH_CONTROL_TEST_BIN)
test: $(SWIFT_BLUETOOTH_CLIENT_TEST_BIN) $(SWIFT_BLUETOOTH_PRESENTATION_TEST_BIN) $(SWIFT_BLUETOOTH_L2CAP_TEST_BIN) $(SWIFT_BLUETOOTH_HID_TEST_BIN) $(SWIFT_BLUETOOTH_A2DP_TEST_BIN)
test: $(BLUETOOTH_DRIVERKIT_FEASIBILITY_CHECK)
test: $(BLUETOOTH_DRIVERKIT_PROBE_CONTRACT_CHECK)
sanitize: $(SANITIZED_STATION_STATE_MACHINE_TEST_BIN) $(SANITIZED_STATION_SESSION_TEST_BIN) $(SANITIZED_STATION_OPERATION_WIRE_TEST_BIN) $(SANITIZED_STATION_CONNECTION_WIRE_TEST_BIN) $(SANITIZED_STATION_RUNTIME_TEST_BIN) $(SANITIZED_STATION_TRANSMITTER_TEST_BIN) $(SANITIZED_STATION_FIRMWARE_TEST_BIN) $(SANITIZED_STATION_FIRMWARE_PROTOCOL_TEST_BIN) $(SANITIZED_STATION_PHASE_TIMER_TEST_BIN) $(SANITIZED_STATION_ORCHESTRATOR_TEST_BIN) $(SANITIZED_STATION_SECURITY_TEST_BIN) $(SANITIZED_STATION_DATA_PLANE_TEST_BIN) $(SANITIZED_STATION_DATA_PATH_TEST_BIN) $(SANITIZED_STATION_TX_STATUS_GATE_TEST_BIN) $(SANITIZED_SYNTHETIC_ETHERNET_TEST_BIN)
sanitize: $(SANITIZED_BLUETOOTH_USB_TRANSPORT_TEST_BIN)
sanitize: $(SANITIZED_BLUETOOTH_DOWNLOAD_PLAN_TEST_BIN)
sanitize: $(SANITIZED_BLUETOOTH_FIRMWARE_SESSION_TEST_BIN)
sanitize: $(SANITIZED_BLUETOOTH_USB_INTERFACE_TEST_BIN)
sanitize: $(SANITIZED_BLUETOOTH_FIRMWARE_LOADER_TEST_BIN)
sanitize: $(SANITIZED_BLUETOOTH_INITIALIZER_TEST_BIN)
sanitize: $(SANITIZED_BLUETOOTH_STAGING_TEST_BIN) $(SANITIZED_BLUETOOTH_CONTROL_TEST_BIN)
thread-sanitize: $(THREAD_SANITIZED_STATION_RUNTIME_TEST_BIN)
	TSAN_OPTIONS=halt_on_error=1 $(THREAD_SANITIZED_STATION_RUNTIME_TEST_BIN)

test: $(TEST_BIN) $(FIRMWARE_TEST_BIN) $(BLUETOOTH_FIRMWARE_TEST_BIN) $(BLUETOOTH_HCI_TEST_BIN) $(PLAN_TEST_BIN) $(LOADER_TEST_BIN) $(PROTOCOL_TEST_BIN) $(RESPONSE_TEST_BIN) $(WAITER_TEST_BIN) $(FIRMWARE_RESPONSE_TEST_BIN) $(COMMAND_CLIENT_TEST_BIN) $(DOWNLOAD_MODE_TEST_BIN) $(FIRMWARE_TRANSPORT_TEST_BIN) $(PIPELINE_TEST_BIN) $(DMA_TEST_BIN) $(UHW_TEST_BIN) $(DMA_CONFIGURATOR_TEST_BIN) $(WFSYS_RESET_TEST_BIN) $(DMA_RECOVERY_INTEGRATION_TEST_BIN) $(HARDWARE_DIAGNOSTICS_TEST_BIN) $(HARDWARE_ASSESSMENT_TEST_BIN) $(DIAGNOSTIC_SERVICE_TEST_BIN) $(DIAGNOSTIC_WIRE_TEST_BIN) $(DIAGNOSTIC_REQUEST_TEST_BIN) $(DIAGNOSTIC_RUNTIME_TEST_BIN) $(USB_RX_PARSER_TEST_BIN) $(RADIOTAP_ENCODER_TEST_BIN) $(PCAPNG_ENCODER_TEST_BIN) $(PASSIVE_SCAN_PARSER_TEST_BIN) $(TXWI_ENCODER_TEST_BIN) $(MONITOR_PIPELINE_TEST_BIN) $(MCU_POWER_TEST_BIN) $(RADIO_PROTOCOL_TEST_BIN) $(RADIO_CONTROLLER_TEST_BIN) $(RADIO_HARDWARE_TEST_BIN) $(RADIO_CONTROL_TEST_BIN) $(STATION_CONTROL_TEST_BIN) $(STATION_MANAGEMENT_TEST_BIN) $(CAPTURE_CONTROL_TEST_BIN) $(INJECTION_CONTROL_TEST_BIN) $(DEVICE_INITIALIZER_TEST_BIN) $(FIRMWARE_STAGING_TEST_BIN) $(FIRMWARE_CONTROL_TEST_BIN) $(RX_RESUBMIT_POLICY_TEST_BIN) $(SWIFT_DECODER_TEST_BIN) $(SWIFT_CLIENT_TEST_BIN) $(SWIFT_PRESENTER_TEST_BIN) $(SWIFT_GATE_TEST_BIN) $(SWIFT_GATE_ENABLED_TEST_BIN) $(SWIFT_FIRMWARE_CLIENT_TEST_BIN) $(SWIFT_RADIO_CLIENT_TEST_BIN) $(SWIFT_STATION_CLIENT_TEST_BIN) $(SWIFT_MANAGED_CONNECTION_TEST_BIN) $(SWIFT_WPA2_SECURITY_TEST_BIN) $(SWIFT_CAPTURE_CLIENT_TEST_BIN) $(SWIFT_INJECTION_CLIENT_TEST_BIN) $(SWIFT_PCAPNG_WRITER_TEST_BIN) $(SWIFT_PCAP_WRITER_TEST_BIN) $(SWIFT_CLI_TEST_BIN) $(SWIFT_NETWORK_PRESENTATION_TEST_BIN) $(SWIFT_NETWORK_SCAN_SERVICE_TEST_BIN) $(PCAPNG_STREAM_TEST_BIN) $(FIRMWARE_INSPECT_BIN) $(KISMET_CAPTURE_CHECK) $(KISMET_PLUGIN_CHECK) $(TOOL_ADAPTER_TEST_CHECK) $(SIGNED_APP_VERIFIER_TEST_CHECK) $(DRIVER_SERVICE_CONTRACT_TEST_CHECK) $(NETWORKING_FEASIBILITY_CHECK)
	$(TEST_BIN)
	$(FIRMWARE_TEST_BIN)
	$(BLUETOOTH_FIRMWARE_TEST_BIN)
	$(BLUETOOTH_HCI_TEST_BIN)
	$(BLUETOOTH_USB_TRANSPORT_TEST_BIN)
	$(BLUETOOTH_DOWNLOAD_PLAN_TEST_BIN)
	$(BLUETOOTH_FIRMWARE_SESSION_TEST_BIN)
	$(BLUETOOTH_USB_INTERFACE_TEST_BIN)
	$(BLUETOOTH_FIRMWARE_LOADER_TEST_BIN)
	$(BLUETOOTH_INITIALIZER_TEST_BIN)
	$(BLUETOOTH_STAGING_TEST_BIN)
	$(BLUETOOTH_CONTROL_TEST_BIN)
	$(PLAN_TEST_BIN)
	$(LOADER_TEST_BIN)
	$(PROTOCOL_TEST_BIN)
	$(RESPONSE_TEST_BIN)
	$(WAITER_TEST_BIN)
	$(FIRMWARE_RESPONSE_TEST_BIN)
	$(COMMAND_CLIENT_TEST_BIN)
	$(DOWNLOAD_MODE_TEST_BIN)
	$(FIRMWARE_TRANSPORT_TEST_BIN)
	$(PIPELINE_TEST_BIN)
	$(DMA_TEST_BIN)
	$(UHW_TEST_BIN)
	$(DMA_CONFIGURATOR_TEST_BIN)
	$(WFSYS_RESET_TEST_BIN)
	$(DMA_RECOVERY_INTEGRATION_TEST_BIN)
	$(HARDWARE_DIAGNOSTICS_TEST_BIN)
	$(HARDWARE_ASSESSMENT_TEST_BIN)
	$(DIAGNOSTIC_SERVICE_TEST_BIN)
	$(DIAGNOSTIC_WIRE_TEST_BIN)
	$(DIAGNOSTIC_REQUEST_TEST_BIN)
	$(DIAGNOSTIC_RUNTIME_TEST_BIN)
	$(USB_RX_PARSER_TEST_BIN)
	$(RADIOTAP_ENCODER_TEST_BIN)
	$(PCAPNG_ENCODER_TEST_BIN)
	$(PASSIVE_SCAN_PARSER_TEST_BIN)
	$(TXWI_ENCODER_TEST_BIN)
	$(MONITOR_PIPELINE_TEST_BIN)
	$(MCU_POWER_TEST_BIN)
	$(RADIO_PROTOCOL_TEST_BIN)
	$(RADIO_CONTROLLER_TEST_BIN)
	$(RADIO_HARDWARE_TEST_BIN)
	$(RADIO_CONTROL_TEST_BIN)
	$(STATION_CONTROL_TEST_BIN)
	$(STATION_MANAGEMENT_TEST_BIN)
	$(STATION_STATE_MACHINE_TEST_BIN)
	$(STATION_SESSION_TEST_BIN)
	$(STATION_OPERATION_WIRE_TEST_BIN)
	$(STATION_CONNECTION_WIRE_TEST_BIN)
	$(STATION_RUNTIME_TEST_BIN)
	$(STATION_TRANSMITTER_TEST_BIN)
	$(STATION_FIRMWARE_TEST_BIN)
	$(STATION_FIRMWARE_PROTOCOL_TEST_BIN)
	$(STATION_PHASE_TIMER_TEST_BIN)
	$(STATION_ORCHESTRATOR_TEST_BIN)
	$(STATION_SECURITY_TEST_BIN)
	$(STATION_DATA_PLANE_TEST_BIN)
	$(STATION_DATA_PATH_TEST_BIN)
	$(STATION_TX_STATUS_GATE_TEST_BIN)
	$(SYNTHETIC_ETHERNET_TEST_BIN)
	$(CAPTURE_CONTROL_TEST_BIN)
	$(INJECTION_CONTROL_TEST_BIN)
	$(DEVICE_INITIALIZER_TEST_BIN)
	$(FIRMWARE_STAGING_TEST_BIN)
	$(FIRMWARE_CONTROL_TEST_BIN)
	$(RX_RESUBMIT_POLICY_TEST_BIN)
	$(SWIFT_DECODER_TEST_BIN)
	$(SWIFT_CLIENT_TEST_BIN)
	$(SWIFT_PRESENTER_TEST_BIN)
	$(SWIFT_GATE_TEST_BIN)
	$(SWIFT_GATE_ENABLED_TEST_BIN)
	$(SWIFT_FIRMWARE_CLIENT_TEST_BIN)
	$(SWIFT_RADIO_CLIENT_TEST_BIN)
	$(SWIFT_STATION_CLIENT_TEST_BIN)
	$(SWIFT_MANAGED_CONNECTION_TEST_BIN)
	$(SWIFT_WPA2_SECURITY_TEST_BIN)
	$(SWIFT_CAPTURE_CLIENT_TEST_BIN)
	$(SWIFT_INJECTION_CLIENT_TEST_BIN)
	$(SWIFT_PCAPNG_WRITER_TEST_BIN)
	$(SWIFT_PCAP_WRITER_TEST_BIN)
	$(SWIFT_CLI_TEST_BIN)
	$(SWIFT_NETWORK_PRESENTATION_TEST_BIN)
	$(SWIFT_NETWORK_SCAN_SERVICE_TEST_BIN)
	$(SWIFT_BLUETOOTH_CLIENT_TEST_BIN)
	$(SWIFT_BLUETOOTH_PRESENTATION_TEST_BIN)
	$(SWIFT_BLUETOOTH_L2CAP_TEST_BIN)
	$(SWIFT_BLUETOOTH_HID_TEST_BIN)
	$(SWIFT_BLUETOOTH_A2DP_TEST_BIN)
	$(PCAPNG_STREAM_TEST_BIN)

sanitize: $(SANITIZED_TEST_BIN) $(SANITIZED_FIRMWARE_TEST_BIN) $(SANITIZED_BLUETOOTH_FIRMWARE_TEST_BIN) $(SANITIZED_BLUETOOTH_HCI_TEST_BIN) $(SANITIZED_PLAN_TEST_BIN) $(SANITIZED_LOADER_TEST_BIN) $(SANITIZED_PROTOCOL_TEST_BIN) $(SANITIZED_RESPONSE_TEST_BIN) $(SANITIZED_WAITER_TEST_BIN) $(SANITIZED_FIRMWARE_RESPONSE_TEST_BIN) $(SANITIZED_COMMAND_CLIENT_TEST_BIN) $(SANITIZED_DOWNLOAD_MODE_TEST_BIN) $(SANITIZED_FIRMWARE_TRANSPORT_TEST_BIN) $(SANITIZED_PIPELINE_TEST_BIN) $(SANITIZED_DMA_TEST_BIN) $(SANITIZED_UHW_TEST_BIN) $(SANITIZED_DMA_CONFIGURATOR_TEST_BIN) $(SANITIZED_WFSYS_RESET_TEST_BIN) $(SANITIZED_DMA_RECOVERY_INTEGRATION_TEST_BIN) $(SANITIZED_HARDWARE_DIAGNOSTICS_TEST_BIN) $(SANITIZED_HARDWARE_ASSESSMENT_TEST_BIN) $(SANITIZED_DIAGNOSTIC_SERVICE_TEST_BIN) $(SANITIZED_DIAGNOSTIC_WIRE_TEST_BIN) $(SANITIZED_DIAGNOSTIC_REQUEST_TEST_BIN) $(SANITIZED_DIAGNOSTIC_RUNTIME_TEST_BIN) $(SANITIZED_USB_RX_PARSER_TEST_BIN) $(SANITIZED_RADIOTAP_ENCODER_TEST_BIN) $(SANITIZED_PCAPNG_ENCODER_TEST_BIN) $(SANITIZED_PASSIVE_SCAN_PARSER_TEST_BIN) $(SANITIZED_TXWI_ENCODER_TEST_BIN) $(SANITIZED_MONITOR_PIPELINE_TEST_BIN) $(SANITIZED_MCU_POWER_TEST_BIN) $(SANITIZED_RADIO_PROTOCOL_TEST_BIN) $(SANITIZED_RADIO_CONTROLLER_TEST_BIN) $(SANITIZED_RADIO_HARDWARE_TEST_BIN) $(SANITIZED_RADIO_CONTROL_TEST_BIN) $(SANITIZED_STATION_CONTROL_TEST_BIN) $(SANITIZED_STATION_MANAGEMENT_TEST_BIN) $(SANITIZED_CAPTURE_CONTROL_TEST_BIN) $(SANITIZED_INJECTION_CONTROL_TEST_BIN) $(SANITIZED_DEVICE_INITIALIZER_TEST_BIN) $(SANITIZED_FIRMWARE_STAGING_TEST_BIN) $(SANITIZED_FIRMWARE_CONTROL_TEST_BIN) $(SANITIZED_RX_RESUBMIT_POLICY_TEST_BIN) $(SANITIZED_PCAPNG_STREAM_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_FIRMWARE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_BLUETOOTH_FIRMWARE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_BLUETOOTH_HCI_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_BLUETOOTH_USB_TRANSPORT_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_BLUETOOTH_DOWNLOAD_PLAN_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_BLUETOOTH_FIRMWARE_SESSION_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_BLUETOOTH_USB_INTERFACE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_BLUETOOTH_FIRMWARE_LOADER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_BLUETOOTH_INITIALIZER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_PLAN_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_LOADER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_PROTOCOL_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_RESPONSE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_WAITER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_FIRMWARE_RESPONSE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_COMMAND_CLIENT_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_DOWNLOAD_MODE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_FIRMWARE_TRANSPORT_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_PIPELINE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_DMA_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_UHW_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_DMA_CONFIGURATOR_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_WFSYS_RESET_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_DMA_RECOVERY_INTEGRATION_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_HARDWARE_DIAGNOSTICS_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_HARDWARE_ASSESSMENT_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_DIAGNOSTIC_SERVICE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_DIAGNOSTIC_WIRE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_DIAGNOSTIC_REQUEST_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_DIAGNOSTIC_RUNTIME_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_USB_RX_PARSER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_RADIOTAP_ENCODER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_PCAPNG_ENCODER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_PASSIVE_SCAN_PARSER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_TXWI_ENCODER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_MONITOR_PIPELINE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_MCU_POWER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_RADIO_PROTOCOL_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_RADIO_CONTROLLER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_RADIO_HARDWARE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_RADIO_CONTROL_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_CONTROL_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_MANAGEMENT_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_STATE_MACHINE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_SESSION_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_OPERATION_WIRE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_CONNECTION_WIRE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_RUNTIME_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_TRANSMITTER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_FIRMWARE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_FIRMWARE_PROTOCOL_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_PHASE_TIMER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_ORCHESTRATOR_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_SECURITY_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_DATA_PLANE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_DATA_PATH_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_STATION_TX_STATUS_GATE_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_SYNTHETIC_ETHERNET_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_CAPTURE_CONTROL_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_INJECTION_CONTROL_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_DEVICE_INITIALIZER_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_FIRMWARE_STAGING_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_FIRMWARE_CONTROL_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_RX_RESUBMIT_POLICY_TEST_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 $(SANITIZED_PCAPNG_STREAM_TEST_BIN)

$(TEST_BIN): $(TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_TEST_BIN): $(TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(FIRMWARE_TEST_BIN): $(FIRMWARE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_FIRMWARE_TEST_BIN): $(FIRMWARE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(BLUETOOTH_FIRMWARE_TEST_BIN): $(BLUETOOTH_FIRMWARE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_BLUETOOTH_FIRMWARE_TEST_BIN): $(BLUETOOTH_FIRMWARE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(BLUETOOTH_HCI_TEST_BIN): $(BLUETOOTH_HCI_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_BLUETOOTH_HCI_TEST_BIN): $(BLUETOOTH_HCI_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(BLUETOOTH_USB_TRANSPORT_TEST_BIN): $(BLUETOOTH_USB_TRANSPORT_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_BLUETOOTH_USB_TRANSPORT_TEST_BIN): $(BLUETOOTH_USB_TRANSPORT_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(BLUETOOTH_DOWNLOAD_PLAN_TEST_BIN): $(BLUETOOTH_DOWNLOAD_PLAN_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_BLUETOOTH_DOWNLOAD_PLAN_TEST_BIN): $(BLUETOOTH_DOWNLOAD_PLAN_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(BLUETOOTH_FIRMWARE_SESSION_TEST_BIN): $(BLUETOOTH_FIRMWARE_SESSION_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_BLUETOOTH_FIRMWARE_SESSION_TEST_BIN): $(BLUETOOTH_FIRMWARE_SESSION_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(BLUETOOTH_USB_INTERFACE_TEST_BIN): $(BLUETOOTH_USB_INTERFACE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_BLUETOOTH_USB_INTERFACE_TEST_BIN): $(BLUETOOTH_USB_INTERFACE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(BLUETOOTH_FIRMWARE_LOADER_TEST_BIN): $(BLUETOOTH_FIRMWARE_LOADER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_BLUETOOTH_FIRMWARE_LOADER_TEST_BIN): $(BLUETOOTH_FIRMWARE_LOADER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(BLUETOOTH_INITIALIZER_TEST_BIN): $(BLUETOOTH_INITIALIZER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_BLUETOOTH_INITIALIZER_TEST_BIN): $(BLUETOOTH_INITIALIZER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(BLUETOOTH_STAGING_TEST_BIN): $(BLUETOOTH_STAGING_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_BLUETOOTH_STAGING_TEST_BIN): $(BLUETOOTH_STAGING_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(BLUETOOTH_CONTROL_TEST_BIN): $(BLUETOOTH_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_BLUETOOTH_CONTROL_TEST_BIN): $(BLUETOOTH_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(PLAN_TEST_BIN): $(PLAN_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_PLAN_TEST_BIN): $(PLAN_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(LOADER_TEST_BIN): $(LOADER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_LOADER_TEST_BIN): $(LOADER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(PROTOCOL_TEST_BIN): $(PROTOCOL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_PROTOCOL_TEST_BIN): $(PROTOCOL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(RESPONSE_TEST_BIN): $(RESPONSE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_RESPONSE_TEST_BIN): $(RESPONSE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(WAITER_TEST_BIN): $(WAITER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_WAITER_TEST_BIN): $(WAITER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(FIRMWARE_RESPONSE_TEST_BIN): $(FIRMWARE_RESPONSE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_FIRMWARE_RESPONSE_TEST_BIN): $(FIRMWARE_RESPONSE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(COMMAND_CLIENT_TEST_BIN): $(COMMAND_CLIENT_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_COMMAND_CLIENT_TEST_BIN): $(COMMAND_CLIENT_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(DOWNLOAD_MODE_TEST_BIN): $(DOWNLOAD_MODE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_DOWNLOAD_MODE_TEST_BIN): $(DOWNLOAD_MODE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(FIRMWARE_TRANSPORT_TEST_BIN): $(FIRMWARE_TRANSPORT_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_FIRMWARE_TRANSPORT_TEST_BIN): $(FIRMWARE_TRANSPORT_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(PIPELINE_TEST_BIN): $(PIPELINE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_PIPELINE_TEST_BIN): $(PIPELINE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(DMA_TEST_BIN): $(DMA_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_DMA_TEST_BIN): $(DMA_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(UHW_TEST_BIN): $(UHW_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_UHW_TEST_BIN): $(UHW_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(DMA_CONFIGURATOR_TEST_BIN): $(DMA_CONFIGURATOR_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_DMA_CONFIGURATOR_TEST_BIN): $(DMA_CONFIGURATOR_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(WFSYS_RESET_TEST_BIN): $(WFSYS_RESET_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_WFSYS_RESET_TEST_BIN): $(WFSYS_RESET_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(DMA_RECOVERY_INTEGRATION_TEST_BIN): $(DMA_RECOVERY_INTEGRATION_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_DMA_RECOVERY_INTEGRATION_TEST_BIN): $(DMA_RECOVERY_INTEGRATION_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(HARDWARE_DIAGNOSTICS_TEST_BIN): $(HARDWARE_DIAGNOSTICS_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_HARDWARE_DIAGNOSTICS_TEST_BIN): $(HARDWARE_DIAGNOSTICS_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(HARDWARE_ASSESSMENT_TEST_BIN): $(HARDWARE_ASSESSMENT_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_HARDWARE_ASSESSMENT_TEST_BIN): $(HARDWARE_ASSESSMENT_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(DIAGNOSTIC_SERVICE_TEST_BIN): $(DIAGNOSTIC_SERVICE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_DIAGNOSTIC_SERVICE_TEST_BIN): $(DIAGNOSTIC_SERVICE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(DIAGNOSTIC_WIRE_TEST_BIN): $(DIAGNOSTIC_WIRE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_DIAGNOSTIC_WIRE_TEST_BIN): $(DIAGNOSTIC_WIRE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(DIAGNOSTIC_REQUEST_TEST_BIN): $(DIAGNOSTIC_REQUEST_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_DIAGNOSTIC_REQUEST_TEST_BIN): $(DIAGNOSTIC_REQUEST_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(DIAGNOSTIC_RUNTIME_TEST_BIN): $(DIAGNOSTIC_RUNTIME_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_DIAGNOSTIC_RUNTIME_TEST_BIN): $(DIAGNOSTIC_RUNTIME_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(USB_RX_PARSER_TEST_BIN): $(USB_RX_PARSER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_USB_RX_PARSER_TEST_BIN): $(USB_RX_PARSER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(RADIOTAP_ENCODER_TEST_BIN): $(RADIOTAP_ENCODER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_RADIOTAP_ENCODER_TEST_BIN): $(RADIOTAP_ENCODER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(PCAPNG_ENCODER_TEST_BIN): $(PCAPNG_ENCODER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_PCAPNG_ENCODER_TEST_BIN): $(PCAPNG_ENCODER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(PASSIVE_SCAN_PARSER_TEST_BIN): $(PASSIVE_SCAN_PARSER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_PASSIVE_SCAN_PARSER_TEST_BIN): $(PASSIVE_SCAN_PARSER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(TXWI_ENCODER_TEST_BIN): $(TXWI_ENCODER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_TXWI_ENCODER_TEST_BIN): $(TXWI_ENCODER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(MONITOR_PIPELINE_TEST_BIN): $(MONITOR_PIPELINE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_MONITOR_PIPELINE_TEST_BIN): $(MONITOR_PIPELINE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(MCU_POWER_TEST_BIN): $(MCU_POWER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_MCU_POWER_TEST_BIN): $(MCU_POWER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(RADIO_PROTOCOL_TEST_BIN): $(RADIO_PROTOCOL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_RADIO_PROTOCOL_TEST_BIN): $(RADIO_PROTOCOL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(RADIO_CONTROLLER_TEST_BIN): $(RADIO_CONTROLLER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_RADIO_CONTROLLER_TEST_BIN): $(RADIO_CONTROLLER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(RADIO_HARDWARE_TEST_BIN): $(RADIO_HARDWARE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_RADIO_HARDWARE_TEST_BIN): $(RADIO_HARDWARE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(RADIO_CONTROL_TEST_BIN): $(RADIO_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_RADIO_CONTROL_TEST_BIN): $(RADIO_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_CONTROL_TEST_BIN): $(STATION_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_CONTROL_TEST_BIN): $(STATION_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_MANAGEMENT_TEST_BIN): $(STATION_MANAGEMENT_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_MANAGEMENT_TEST_BIN): $(STATION_MANAGEMENT_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_STATE_MACHINE_TEST_BIN): $(STATION_STATE_MACHINE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_STATE_MACHINE_TEST_BIN): $(STATION_STATE_MACHINE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_SESSION_TEST_BIN): $(STATION_SESSION_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_SESSION_TEST_BIN): $(STATION_SESSION_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_OPERATION_WIRE_TEST_BIN): $(STATION_OPERATION_WIRE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_OPERATION_WIRE_TEST_BIN): $(STATION_OPERATION_WIRE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_CONNECTION_WIRE_TEST_BIN): $(STATION_CONNECTION_WIRE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_CONNECTION_WIRE_TEST_BIN): $(STATION_CONNECTION_WIRE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_RUNTIME_TEST_BIN): $(STATION_RUNTIME_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_RUNTIME_TEST_BIN): $(STATION_RUNTIME_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(THREAD_SANITIZED_STATION_RUNTIME_TEST_BIN): $(STATION_RUNTIME_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=thread $^ -o $@

$(STATION_TRANSMITTER_TEST_BIN): $(STATION_TRANSMITTER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_TRANSMITTER_TEST_BIN): $(STATION_TRANSMITTER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_FIRMWARE_TEST_BIN): $(STATION_FIRMWARE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_FIRMWARE_TEST_BIN): $(STATION_FIRMWARE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_FIRMWARE_PROTOCOL_TEST_BIN): $(STATION_FIRMWARE_PROTOCOL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_FIRMWARE_PROTOCOL_TEST_BIN): $(STATION_FIRMWARE_PROTOCOL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_PHASE_TIMER_TEST_BIN): $(STATION_PHASE_TIMER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_PHASE_TIMER_TEST_BIN): $(STATION_PHASE_TIMER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_ORCHESTRATOR_TEST_BIN): $(STATION_ORCHESTRATOR_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_ORCHESTRATOR_TEST_BIN): $(STATION_ORCHESTRATOR_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_SECURITY_TEST_BIN): $(STATION_SECURITY_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_SECURITY_TEST_BIN): $(STATION_SECURITY_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_DATA_PLANE_TEST_BIN): $(STATION_DATA_PLANE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_DATA_PLANE_TEST_BIN): $(STATION_DATA_PLANE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_DATA_PATH_TEST_BIN): $(STATION_DATA_PATH_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_DATA_PATH_TEST_BIN): $(STATION_DATA_PATH_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(STATION_TX_STATUS_GATE_TEST_BIN): $(STATION_TX_STATUS_GATE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_STATION_TX_STATUS_GATE_TEST_BIN): $(STATION_TX_STATUS_GATE_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(SYNTHETIC_ETHERNET_TEST_BIN): $(SYNTHETIC_ETHERNET_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -IExperiments/NetworkingDriverKitProbe $^ -o $@

$(SANITIZED_SYNTHETIC_ETHERNET_TEST_BIN): $(SYNTHETIC_ETHERNET_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -IExperiments/NetworkingDriverKitProbe \
		-fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(CAPTURE_CONTROL_TEST_BIN): $(CAPTURE_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_CAPTURE_CONTROL_TEST_BIN): $(CAPTURE_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(INJECTION_CONTROL_TEST_BIN): $(INJECTION_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_INJECTION_CONTROL_TEST_BIN): $(INJECTION_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(DEVICE_INITIALIZER_TEST_BIN): $(DEVICE_INITIALIZER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_DEVICE_INITIALIZER_TEST_BIN): $(DEVICE_INITIALIZER_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(FIRMWARE_STAGING_TEST_BIN): $(FIRMWARE_STAGING_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_FIRMWARE_STAGING_TEST_BIN): $(FIRMWARE_STAGING_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(FIRMWARE_CONTROL_TEST_BIN): $(FIRMWARE_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(SANITIZED_FIRMWARE_CONTROL_TEST_BIN): $(FIRMWARE_CONTROL_TEST_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@

$(RX_RESUBMIT_POLICY_TEST_BIN): $(RX_RESUBMIT_POLICY_TEST_SOURCES) Driver/Include/Mt7921RxResubmitPolicy.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(RX_RESUBMIT_POLICY_TEST_SOURCES) -o $@

$(SANITIZED_RX_RESUBMIT_POLICY_TEST_BIN): $(RX_RESUBMIT_POLICY_TEST_SOURCES) Driver/Include/Mt7921RxResubmitPolicy.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $(RX_RESUBMIT_POLICY_TEST_SOURCES) -o $@

$(SWIFT_DECODER_TEST_BIN): $(SWIFT_DECODER_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_CLIENT_TEST_BIN): $(SWIFT_CLIENT_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_PRESENTER_TEST_BIN): $(SWIFT_PRESENTER_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_GATE_TEST_BIN): $(SWIFT_GATE_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_GATE_ENABLED_TEST_BIN): $(SWIFT_GATE_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -D DIAGNOSTICS_UI_ENABLED -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_FIRMWARE_CLIENT_TEST_BIN): $(SWIFT_FIRMWARE_CLIENT_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_RADIO_CLIENT_TEST_BIN): $(SWIFT_RADIO_CLIENT_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_STATION_CLIENT_TEST_BIN): $(SWIFT_STATION_CLIENT_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_MANAGED_CONNECTION_TEST_BIN): $(SWIFT_MANAGED_CONNECTION_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_WPA2_SECURITY_TEST_BIN): $(SWIFT_WPA2_SECURITY_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_CAPTURE_CLIENT_TEST_BIN): $(SWIFT_CAPTURE_CLIENT_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_INJECTION_CLIENT_TEST_BIN): $(SWIFT_INJECTION_CLIENT_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_PCAPNG_WRITER_TEST_BIN): $(SWIFT_PCAPNG_WRITER_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_PCAP_WRITER_TEST_BIN): $(SWIFT_PCAP_WRITER_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_CLI_TEST_BIN): $(SWIFT_CLI_TEST_SOURCES) $(SBC_BRIDGE_TEST_OBJECTS) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors \
		-import-objc-header App/AlfaMacDriver-Bridging-Header.h $^ -o $@

$(SWIFT_NETWORK_PRESENTATION_TEST_BIN): $(SWIFT_NETWORK_PRESENTATION_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_NETWORK_SCAN_SERVICE_TEST_BIN): $(SWIFT_NETWORK_SCAN_SERVICE_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_BLUETOOTH_CLIENT_TEST_BIN): $(SWIFT_BLUETOOTH_CLIENT_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_BLUETOOTH_PRESENTATION_TEST_BIN): $(SWIFT_BLUETOOTH_PRESENTATION_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_BLUETOOTH_L2CAP_TEST_BIN): $(SWIFT_BLUETOOTH_L2CAP_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(SWIFT_BLUETOOTH_HID_TEST_BIN): $(SWIFT_BLUETOOTH_HID_TEST_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

$(BUILD_DIR)/AlfaSBCBridge.o: App/AlfaSBCBridge.c App/AlfaSBCBridge.h ThirdParty/libsbc/sbc.h | $(BUILD_DIR)
	$(CC) -std=c17 -Wall -Wextra -Werror -IThirdParty/libsbc -c $< -o $@

$(BUILD_DIR)/sbc.o: ThirdParty/libsbc/sbc.c ThirdParty/libsbc/sbc.h | $(BUILD_DIR)
	$(CC) -std=c17 -Wall -Wextra -Werror -Wno-unused-parameter \
		-Wno-ignored-attributes -Wno-shorten-64-to-32 -DSBC_HIGH_PRECISION \
		-IThirdParty/libsbc -c $< -o $@

$(BUILD_DIR)/sbc_primitives.o: ThirdParty/libsbc/sbc_primitives.c ThirdParty/libsbc/sbc_primitives.h | $(BUILD_DIR)
	$(CC) -std=c17 -Wall -Wextra -Werror -Wno-unused-parameter \
		-Wno-ignored-attributes -DSBC_HIGH_PRECISION -IThirdParty/libsbc \
		-c $< -o $@

$(SWIFT_BLUETOOTH_A2DP_TEST_BIN): $(SWIFT_BLUETOOTH_A2DP_TEST_SOURCES) $(SBC_BRIDGE_TEST_OBJECTS) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors \
		-import-objc-header App/AlfaMacDriver-Bridging-Header.h $^ -o $@

$(PCAPNG_STREAM_TEST_BIN): $(PCAPNG_STREAM_TEST_SOURCES) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -ITools/Kismet $^ -o $@

$(SANITIZED_PCAPNG_STREAM_TEST_BIN): $(PCAPNG_STREAM_TEST_SOURCES) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -ITools/Kismet -fsanitize=address,undefined \
		-fno-omit-frame-pointer $^ -o $@

$(KISMET_CAPTURE_CHECK): Tools/Kismet/kismet_cap_alfawlan.c Tools/Kismet/AlfaPcapngStream.c Tools/Kismet/AlfaPcapngStream.h Tests/KismetStubs/capture_framework.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -ITests/KismetStubs -ITools/Kismet \
		-fsyntax-only Tools/Kismet/kismet_cap_alfawlan.c \
		Tools/Kismet/AlfaPcapngStream.c
	touch $@

$(KISMET_PLUGIN_CHECK): Tools/Kismet/alfawlan_plugin.cc Tools/Kismet/datasource_alfawlan.h Tests/KismetStubs/kis_datasource.h Tests/KismetStubs/datasourcetracker.h Tests/KismetStubs/globalregistry.h Tests/KismetStubs/plugintracker.h Tests/KismetStubs/version.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -ITests/KismetStubs -ITools/Kismet \
		-fsyntax-only Tools/Kismet/alfawlan_plugin.cc
	touch $@

$(TOOL_ADAPTER_TEST_CHECK): Tests/ToolAdaptersTests.py Tools/alfa_wlan_extcap.py Tools/alfa_scapy.py | $(BUILD_DIR)
	PYTHONDONTWRITEBYTECODE=1 python3 Tests/ToolAdaptersTests.py
	touch $@

$(SIGNED_APP_VERIFIER_TEST_CHECK): Tests/SignedAppVerifierTests.py Tools/verify_signed_app.py | $(BUILD_DIR)
	PYTHONDONTWRITEBYTECODE=1 python3 Tests/SignedAppVerifierTests.py
	touch $@

$(DRIVER_SERVICE_CONTRACT_TEST_CHECK): Tests/DriverServiceContractTests.py AlfaMacDriver.xcodeproj/project.pbxproj Extension/AlfaUsbDriver.cpp Extension/AlfaUsbDriver.iig Extension/AlfaDiagnosticUserClient.cpp Extension/DriverKitIoBuffer.hpp Extension/DriverKitUsbControlTransfer.cpp Extension/DriverKitFirmwarePacketSink.cpp Extension/DriverKitDataPacketSink.cpp Extension/DriverKitMcuResponseSource.cpp Extension/DriverKitRxEngine.hpp Extension/DriverKitRxEngine.cpp Driver/Include/Mt7921RxResubmitPolicy.hpp Driver/Include/Mt7921StationControl.hpp Driver/Include/Mt7921StationManagementTransmitter.hpp Driver/Include/StationManagementSession.hpp Driver/Include/StationManagementRuntime.hpp Driver/Include/StationOperationWire.hpp Driver/Include/StationConnectionControl.hpp Driver/Source/Mt7921StationManagementTransmitter.cpp Driver/Source/StationManagementRuntime.cpp Driver/Source/StationOperationWire.cpp Driver/Source/StationConnectionControl.cpp Driver/Source/StationConnectionControlWire.cpp App/FirmwareClient.swift App/DiagnosticClient.swift App/StationClient.swift App/ManagedConnectionService.swift App/ApplicationModel.swift App/main.swift | $(BUILD_DIR)
	PYTHONDONTWRITEBYTECODE=1 python3 Tests/DriverServiceContractTests.py
	touch $@

$(NETWORKING_FEASIBILITY_CHECK): Experiments/NetworkingDriverKitProbe/NetworkingApiProbe.cpp | $(BUILD_DIR)
	xcrun --sdk driverkit clang++ -std=c++20 -Wall -Wextra -Wpedantic \
		-Werror -target arm64-apple-driverkit25.5 -fsyntax-only $<
	xcrun --sdk driverkit clang++ -std=c++20 -Wall -Wextra -Wpedantic \
		-Werror -target x86_64-apple-driverkit25.5 -fsyntax-only $<
	touch $@

$(BLUETOOTH_DRIVERKIT_FEASIBILITY_CHECK): Extension/DriverKitBluetoothUsbIo.cpp Extension/DriverKitBluetoothUsbIo.hpp Extension/DriverKitBluetoothInterfaceInspector.cpp Extension/DriverKitBluetoothInterfaceInspector.hpp Extension/DriverKitUsbControlTransfer.hpp Driver/Include/Mt7921BluetoothUsbTransport.hpp Driver/Include/Mt7921BluetoothWmt.hpp Driver/Include/Mt7921BluetoothUsbInterface.hpp | $(BUILD_DIR)
	xcrun --sdk driverkit clang++ -std=c++20 -Wall -Wextra -Wpedantic \
		-Werror -target arm64-apple-driverkit25.5 -IDriver/Include \
		-IExtension -fsyntax-only Extension/DriverKitBluetoothUsbIo.cpp \
		Extension/DriverKitBluetoothInterfaceInspector.cpp
	xcrun --sdk driverkit clang++ -std=c++20 -Wall -Wextra -Wpedantic \
		-Werror -target x86_64-apple-driverkit25.5 -IDriver/Include \
		-IExtension -fsyntax-only Extension/DriverKitBluetoothUsbIo.cpp \
		Extension/DriverKitBluetoothInterfaceInspector.cpp
	touch $@

$(BLUETOOTH_DRIVERKIT_PROBE_CONTRACT_CHECK): Tests/BluetoothDriverKitProbeContractTests.py AlfaMacDriver.xcodeproj/project.pbxproj Experiments/BluetoothDriverKitProbe/Info.plist Experiments/BluetoothDriverKitProbe/AlfaBluetoothDriver.entitlements Experiments/BluetoothDriverKitProbe/AlfaBluetoothDriver.iig Experiments/BluetoothDriverKitProbe/AlfaBluetoothDriver.cpp Experiments/BluetoothDriverKitProbe/AlfaBluetoothUserClient.cpp Experiments/BluetoothDriverKitProbe/Host/main.swift Experiments/BluetoothDriverKitProbe/Host/Info.plist Experiments/BluetoothDriverKitProbe/Host/AlfaBluetoothProbeHost.entitlements | $(BUILD_DIR)
	PYTHONDONTWRITEBYTECODE=1 python3 Tests/BluetoothDriverKitProbeContractTests.py
	touch $@

$(NETWORKING_PROBE_CONTRACT_CHECK): Tests/NetworkingProbeContractTests.py AlfaMacDriver.xcodeproj/project.pbxproj Experiments/NetworkingDriverKitProbe/Info.plist Experiments/NetworkingDriverKitProbe/AlfaEthernetProbe.entitlements Experiments/NetworkingDriverKitProbe/AlfaEthernetProbe.iig Experiments/NetworkingDriverKitProbe/AlfaEthernetProbe.cpp Experiments/NetworkingDriverKitProbe/SyntheticEthernetCore.hpp Experiments/NetworkingDriverKitProbe/Host/main.swift Experiments/NetworkingDriverKitProbe/Host/Info.plist Experiments/NetworkingDriverKitProbe/Host/AlfaEthernetProbeHost.entitlements | $(BUILD_DIR)
	PYTHONDONTWRITEBYTECODE=1 python3 Tests/NetworkingProbeContractTests.py
	touch $@

$(NETWORKING_RUNTIME_VERIFIER_TEST_CHECK): Tests/NetworkingProbeRuntimeVerifierTests.py Tools/verify_ethernet_probe_runtime.py | $(BUILD_DIR)
	PYTHONDONTWRITEBYTECODE=1 python3 Tests/NetworkingProbeRuntimeVerifierTests.py
	touch $@

networking-feasibility: $(NETWORKING_FEASIBILITY_CHECK)

bluetooth-driverkit-feasibility: $(BLUETOOTH_DRIVERKIT_FEASIBILITY_CHECK)

$(ALFA_WLAN_BIN): $(ALFA_WLAN_SOURCES) | $(BUILD_DIR)
	$(SWIFTC) -parse-as-library -warnings-as-errors $^ -o $@

alfa-wlan: $(ALFA_WLAN_BIN)

kismet-adapter:
	@test -n "$(KISMET_SOURCE_DIR)" || \
		{ echo "Set KISMET_SOURCE_DIR to a configured Kismet source tree."; exit 1; }
	$(MAKE) -C Tools/Kismet KIS_SRC_DIR="$(KISMET_SOURCE_DIR)"

verify-public-tree:
	PYTHONDONTWRITEBYTECODE=1 python3 Tools/verify_public_tree.py

verify-signed-app:
	@test -n "$(SIGNED_APP)" || \
		{ echo "Set SIGNED_APP to the signed AlfaMacDriver.app path."; exit 1; }
	PYTHONDONTWRITEBYTECODE=1 python3 Tools/verify_signed_app.py "$(SIGNED_APP)"

verify-local-adhoc-app:
	@test -n "$(SIGNED_APP)" || \
		{ echo "Set SIGNED_APP to the local ad-hoc AlfaMacDriver.app path."; exit 1; }
	PYTHONDONTWRITEBYTECODE=1 python3 Tools/verify_signed_app.py \
		--local-ad-hoc "$(SIGNED_APP)"

$(FIRMWARE_INSPECT_BIN): Tools/firmware_inspect.cpp Driver/Source/FirmwareParser.cpp Driver/Source/FirmwareDownloadPlan.cpp Driver/Source/Mt7921BluetoothFirmwareParser.cpp Driver/Source/Mt7921BluetoothFirmwareDownloadPlan.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

firmware-inspect: $(FIRMWARE_INSPECT_BIN)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -f $(BLUETOOTH_FIRMWARE_TEST_BIN) $(SANITIZED_BLUETOOTH_FIRMWARE_TEST_BIN) $(BLUETOOTH_HCI_TEST_BIN) $(SANITIZED_BLUETOOTH_HCI_TEST_BIN)
	rm -f $(BLUETOOTH_USB_TRANSPORT_TEST_BIN) $(SANITIZED_BLUETOOTH_USB_TRANSPORT_TEST_BIN)
	rm -f $(BLUETOOTH_DOWNLOAD_PLAN_TEST_BIN) $(SANITIZED_BLUETOOTH_DOWNLOAD_PLAN_TEST_BIN)
	rm -f $(BLUETOOTH_FIRMWARE_SESSION_TEST_BIN) $(SANITIZED_BLUETOOTH_FIRMWARE_SESSION_TEST_BIN)
	rm -f $(BLUETOOTH_USB_INTERFACE_TEST_BIN) $(SANITIZED_BLUETOOTH_USB_INTERFACE_TEST_BIN)
	rm -f $(BLUETOOTH_FIRMWARE_LOADER_TEST_BIN) $(SANITIZED_BLUETOOTH_FIRMWARE_LOADER_TEST_BIN)
	rm -f $(BLUETOOTH_INITIALIZER_TEST_BIN) $(SANITIZED_BLUETOOTH_INITIALIZER_TEST_BIN)
	rm -f $(BLUETOOTH_STAGING_TEST_BIN) $(SANITIZED_BLUETOOTH_STAGING_TEST_BIN) $(BLUETOOTH_CONTROL_TEST_BIN) $(SANITIZED_BLUETOOTH_CONTROL_TEST_BIN)
	rm -f $(SWIFT_BLUETOOTH_CLIENT_TEST_BIN) $(SWIFT_BLUETOOTH_PRESENTATION_TEST_BIN) $(SWIFT_BLUETOOTH_L2CAP_TEST_BIN) $(SWIFT_BLUETOOTH_HID_TEST_BIN) $(SWIFT_BLUETOOTH_A2DP_TEST_BIN) $(SWIFT_WPA2_SECURITY_TEST_BIN) $(SBC_BRIDGE_TEST_OBJECTS)
	rm -f $(TEST_BIN) $(SANITIZED_TEST_BIN) $(FIRMWARE_TEST_BIN) $(SANITIZED_FIRMWARE_TEST_BIN) $(PLAN_TEST_BIN) $(SANITIZED_PLAN_TEST_BIN) $(LOADER_TEST_BIN) $(SANITIZED_LOADER_TEST_BIN) $(PROTOCOL_TEST_BIN) $(SANITIZED_PROTOCOL_TEST_BIN) $(RESPONSE_TEST_BIN) $(SANITIZED_RESPONSE_TEST_BIN) $(WAITER_TEST_BIN) $(SANITIZED_WAITER_TEST_BIN) $(FIRMWARE_RESPONSE_TEST_BIN) $(SANITIZED_FIRMWARE_RESPONSE_TEST_BIN) $(COMMAND_CLIENT_TEST_BIN) $(SANITIZED_COMMAND_CLIENT_TEST_BIN) $(DOWNLOAD_MODE_TEST_BIN) $(SANITIZED_DOWNLOAD_MODE_TEST_BIN) $(FIRMWARE_TRANSPORT_TEST_BIN) $(SANITIZED_FIRMWARE_TRANSPORT_TEST_BIN) $(PIPELINE_TEST_BIN) $(SANITIZED_PIPELINE_TEST_BIN) $(DMA_TEST_BIN) $(SANITIZED_DMA_TEST_BIN) $(UHW_TEST_BIN) $(SANITIZED_UHW_TEST_BIN) $(DMA_CONFIGURATOR_TEST_BIN) $(SANITIZED_DMA_CONFIGURATOR_TEST_BIN) $(WFSYS_RESET_TEST_BIN) $(SANITIZED_WFSYS_RESET_TEST_BIN) $(DMA_RECOVERY_INTEGRATION_TEST_BIN) $(SANITIZED_DMA_RECOVERY_INTEGRATION_TEST_BIN) $(HARDWARE_DIAGNOSTICS_TEST_BIN) $(SANITIZED_HARDWARE_DIAGNOSTICS_TEST_BIN) $(DIAGNOSTIC_SERVICE_TEST_BIN) $(SANITIZED_DIAGNOSTIC_SERVICE_TEST_BIN) $(DIAGNOSTIC_WIRE_TEST_BIN) $(SANITIZED_DIAGNOSTIC_WIRE_TEST_BIN) $(SANITIZED_DIAGNOSTIC_REQUEST_TEST_BIN) $(SANITIZED_DIAGNOSTIC_RUNTIME_TEST_BIN) $(USB_RX_PARSER_TEST_BIN) $(SANITIZED_USB_RX_PARSER_TEST_BIN) $(SANITIZED_RADIOTAP_ENCODER_TEST_BIN) $(SANITIZED_PCAPNG_ENCODER_TEST_BIN) $(SANITIZED_PASSIVE_SCAN_PARSER_TEST_BIN) $(SANITIZED_TXWI_ENCODER_TEST_BIN) $(SANITIZED_MONITOR_PIPELINE_TEST_BIN) $(SANITIZED_MCU_POWER_TEST_BIN) $(SANITIZED_RADIO_PROTOCOL_TEST_BIN) $(SANITIZED_RADIO_CONTROLLER_TEST_BIN) $(SANITIZED_RADIO_HARDWARE_TEST_BIN) $(SANITIZED_RADIO_CONTROL_TEST_BIN) $(STATION_CONTROL_TEST_BIN) $(SANITIZED_STATION_CONTROL_TEST_BIN) $(STATION_MANAGEMENT_TEST_BIN) $(SANITIZED_STATION_MANAGEMENT_TEST_BIN) $(SANITIZED_CAPTURE_CONTROL_TEST_BIN) $(SANITIZED_INJECTION_CONTROL_TEST_BIN) $(SANITIZED_DEVICE_INITIALIZER_TEST_BIN) $(SANITIZED_FIRMWARE_STAGING_TEST_BIN) $(SANITIZED_FIRMWARE_CONTROL_TEST_BIN) $(RX_RESUBMIT_POLICY_TEST_BIN) $(SANITIZED_RX_RESUBMIT_POLICY_TEST_BIN) $(SWIFT_DECODER_TEST_BIN) $(SWIFT_CLIENT_TEST_BIN) $(SWIFT_PRESENTER_TEST_BIN) $(SWIFT_GATE_TEST_BIN) $(SWIFT_GATE_ENABLED_TEST_BIN) $(SWIFT_FIRMWARE_CLIENT_TEST_BIN) $(SWIFT_RADIO_CLIENT_TEST_BIN) $(SWIFT_STATION_CLIENT_TEST_BIN) $(SWIFT_MANAGED_CONNECTION_TEST_BIN) $(SWIFT_CAPTURE_CLIENT_TEST_BIN) $(SWIFT_INJECTION_CLIENT_TEST_BIN) $(SWIFT_PCAPNG_WRITER_TEST_BIN) $(SWIFT_PCAP_WRITER_TEST_BIN) $(SWIFT_CLI_TEST_BIN) $(SWIFT_NETWORK_PRESENTATION_TEST_BIN) $(SWIFT_NETWORK_SCAN_SERVICE_TEST_BIN) $(PCAPNG_STREAM_TEST_BIN) $(SANITIZED_PCAPNG_STREAM_TEST_BIN) $(KISMET_CAPTURE_CHECK) $(KISMET_PLUGIN_CHECK) $(TOOL_ADAPTER_TEST_CHECK) $(ALFA_WLAN_BIN) $(FIRMWARE_INSPECT_BIN)
	rm -f $(HARDWARE_ASSESSMENT_TEST_BIN) $(SANITIZED_HARDWARE_ASSESSMENT_TEST_BIN) $(DIAGNOSTIC_REQUEST_TEST_BIN) $(DIAGNOSTIC_RUNTIME_TEST_BIN) $(RADIOTAP_ENCODER_TEST_BIN) $(PCAPNG_ENCODER_TEST_BIN) $(PASSIVE_SCAN_PARSER_TEST_BIN) $(TXWI_ENCODER_TEST_BIN) $(MONITOR_PIPELINE_TEST_BIN) $(MCU_POWER_TEST_BIN) $(RADIO_PROTOCOL_TEST_BIN) $(RADIO_CONTROLLER_TEST_BIN) $(RADIO_HARDWARE_TEST_BIN) $(RADIO_CONTROL_TEST_BIN) $(CAPTURE_CONTROL_TEST_BIN) $(INJECTION_CONTROL_TEST_BIN) $(DEVICE_INITIALIZER_TEST_BIN) $(FIRMWARE_STAGING_TEST_BIN) $(FIRMWARE_CONTROL_TEST_BIN) $(SIGNED_APP_VERIFIER_TEST_CHECK) $(DRIVER_SERVICE_CONTRACT_TEST_CHECK)
	rm -f $(NETWORKING_FEASIBILITY_CHECK)
	rm -f $(BLUETOOTH_DRIVERKIT_FEASIBILITY_CHECK)
	rm -f $(BLUETOOTH_DRIVERKIT_PROBE_CONTRACT_CHECK)
	rm -f $(SYNTHETIC_ETHERNET_TEST_BIN) $(SANITIZED_SYNTHETIC_ETHERNET_TEST_BIN) $(NETWORKING_PROBE_CONTRACT_CHECK) $(NETWORKING_RUNTIME_VERIFIER_TEST_CHECK)
	rm -f $(STATION_STATE_MACHINE_TEST_BIN) $(SANITIZED_STATION_STATE_MACHINE_TEST_BIN) $(STATION_SESSION_TEST_BIN) $(SANITIZED_STATION_SESSION_TEST_BIN) $(STATION_OPERATION_WIRE_TEST_BIN) $(SANITIZED_STATION_OPERATION_WIRE_TEST_BIN) $(STATION_CONNECTION_WIRE_TEST_BIN) $(SANITIZED_STATION_CONNECTION_WIRE_TEST_BIN) $(STATION_RUNTIME_TEST_BIN) $(SANITIZED_STATION_RUNTIME_TEST_BIN) $(THREAD_SANITIZED_STATION_RUNTIME_TEST_BIN) $(STATION_TRANSMITTER_TEST_BIN) $(SANITIZED_STATION_TRANSMITTER_TEST_BIN) $(STATION_FIRMWARE_TEST_BIN) $(SANITIZED_STATION_FIRMWARE_TEST_BIN) $(STATION_FIRMWARE_PROTOCOL_TEST_BIN) $(SANITIZED_STATION_FIRMWARE_PROTOCOL_TEST_BIN) $(STATION_PHASE_TIMER_TEST_BIN) $(SANITIZED_STATION_PHASE_TIMER_TEST_BIN) $(STATION_ORCHESTRATOR_TEST_BIN) $(SANITIZED_STATION_ORCHESTRATOR_TEST_BIN) $(STATION_SECURITY_TEST_BIN) $(SANITIZED_STATION_SECURITY_TEST_BIN) $(STATION_DATA_PLANE_TEST_BIN) $(SANITIZED_STATION_DATA_PLANE_TEST_BIN) $(STATION_DATA_PATH_TEST_BIN) $(SANITIZED_STATION_DATA_PATH_TEST_BIN) $(STATION_TX_STATUS_GATE_TEST_BIN) $(SANITIZED_STATION_TX_STATUS_GATE_TEST_BIN)
