#!/usr/bin/env python3

import plistlib
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
PROJECT_PATH = "AlfaMacDriver.xcodeproj/project.pbxproj"
PROBE_DIRECTORY = Path("Experiments/BluetoothDriverKitProbe")
BLUETOOTH_TARGET_ID = "P10000000000000000000060"
BLUETOOTH_PRODUCT_ID = "P10000000000000000000015"
BLUETOOTH_DEPENDENCY_ID = "P10000000000000000000065"


def read(relative_path: str | Path) -> str:
    return (ROOT / relative_path).read_text(encoding="utf-8")


class BluetoothDriverKitProbeContractTests(unittest.TestCase):
    def test_personality_matches_only_mt7921_bluetooth_interface_zero(
        self,
    ) -> None:
        with (ROOT / PROBE_DIRECTORY / "Info.plist").open("rb") as handle:
            info = plistlib.load(handle)

        personality = info["IOKitPersonalities"]["AlfaBluetoothDriver"]
        self.assertEqual(personality["IOProviderClass"], "IOUSBHostInterface")
        self.assertEqual(personality["idVendor"], 0x0E8D)
        self.assertEqual(personality["idProduct"], 0x7961)
        self.assertEqual(personality["bConfigurationValue"], 1)
        self.assertEqual(personality["bInterfaceNumber"], 0)
        self.assertEqual(personality["bInterfaceClass"], 0xE0)
        self.assertEqual(personality["bInterfaceSubClass"], 1)
        self.assertEqual(personality["bInterfaceProtocol"], 1)

    def test_usb_entitlement_is_limited_to_the_supported_device(self) -> None:
        entitlement_path = PROBE_DIRECTORY / "AlfaBluetoothDriver.entitlements"
        with (ROOT / entitlement_path).open("rb") as handle:
            entitlements = plistlib.load(handle)

        self.assertTrue(entitlements["com.apple.developer.driverkit"])
        self.assertEqual(
            entitlements["com.apple.developer.driverkit.transport.usb"],
            [{"idVendor": 0x0E8D, "idProduct": 0x7961}],
        )

    def test_bluetooth_driver_is_embedded_in_the_main_app(
        self,
    ) -> None:
        project = read(PROJECT_PATH)
        self.assertIn("name = AlfaBluetoothDriver;", project)
        self.assertIn(
            "PRODUCT_BUNDLE_IDENTIFIER = "
            "com.MohallabKanan.AlfaMacDriver.AlfaBluetoothDriver;",
            project,
        )

        application_target_start = project.index(
            "A10000000000000000000010 = {\n"
            "\t\t\tisa = PBXNativeTarget;"
        )
        application_target_end = project.index(
            "\n\t\t};", application_target_start
        )
        application_target = project[
            application_target_start:application_target_end
        ]
        self.assertIn(BLUETOOTH_DEPENDENCY_ID, application_target)

        embed_phase_start = project.index(
            "A10000000000000000000015 = {isa = PBXCopyFilesBuildPhase;"
        )
        embed_phase_end = project.index("\n", embed_phase_start)
        embed_phase = project[embed_phase_start:embed_phase_end]
        self.assertIn("R10000000000000000000024", embed_phase)
        self.assertIn(
            "R10000000000000000000024 = {isa = PBXBuildFile; "
            f"fileRef = {BLUETOOTH_PRODUCT_ID};",
            project,
        )

    def test_probe_has_an_isolated_manual_activation_host(self) -> None:
        project = read(PROJECT_PATH)
        self.assertIn("name = AlfaBluetoothProbeHost;", project)
        self.assertIn(
            "PRODUCT_BUNDLE_IDENTIFIER = "
            "com.MohallabKanan.AlfaMacDriver.AlfaBluetoothProbeHost;",
            project,
        )
        self.assertIn(
            "dependencies = (P10000000000000000000065);",
            project,
        )
        self.assertIn(
            "files = (P10000000000000000000043); "
            'name = "Embed System Extensions";',
            project,
        )

        entitlement_path = (
            PROBE_DIRECTORY / "Host/AlfaBluetoothProbeHost.entitlements"
        )
        with (ROOT / entitlement_path).open("rb") as handle:
            entitlements = plistlib.load(handle)
        self.assertTrue(
            entitlements["com.apple.developer.system-extension.install"]
        )

        host_source = read(PROBE_DIRECTORY / "Host/main.swift")
        launch_method = host_source[
            host_source.index("func applicationDidFinishLaunching") :
        ]
        launch_method = launch_method[: launch_method.index("\n  }")]
        self.assertNotIn("submit(", launch_method)
        self.assertIn('Button("Activate Bluetooth Driver"', host_source)
        self.assertIn("func inspectDiscovery()", host_source)
        self.assertIn("try client.startDiscovery()", host_source)

    def test_start_path_validates_identity_before_exposing_control(self) -> None:
        source = read(PROBE_DIRECTORY / "AlfaBluetoothDriver.cpp")
        start = source.index("kern_return_t IMPL(AlfaBluetoothDriver, Start)")
        stop = source.index("kern_return_t IMPL(AlfaBluetoothDriver, Stop)")
        start_body = source[start:stop]

        self.assertEqual(start_body.count("transport->readRegister("), 3)
        self.assertNotIn("writeUhwRegister(", start_body)
        self.assertNotIn("sendHciCommand(", start_body)
        self.assertNotIn("sendWmtCommand(", start_body)
        self.assertIn("Mt7921BluetoothInitializer", start_body)
        self.assertLess(
            start_body.index("DriverKitBluetoothInterfaceInspector::inspect"),
            start_body.index("transport->readRegister("),
        )
        self.assertLess(
            start_body.index("kSupportedDeviceIdentifier"),
            start_body.index("RegisterService()"),
        )

    def test_hci_event_read_has_explicit_cancellation(self) -> None:
        control = read("Driver/Include/Mt7921BluetoothControl.hpp")
        user_client = read(
            PROBE_DIRECTORY / "AlfaBluetoothUserClient.cpp"
        )
        hci_io = read("Extension/DriverKitBluetoothHciIo.cpp")
        swift_client = read("App/BluetoothClient.swift")

        self.assertIn("kBluetoothHciCancelEventReadSelector = 12", control)
        self.assertIn("kBluetoothHciSetEventMaskSelector = 13", control)
        self.assertIn("kBluetoothHciSetLeEventMaskSelector = 14", control)
        self.assertIn("kBluetoothHciCommandSelector = 15", control)
        self.assertIn("kBluetoothHciReadAclSelector = 16", control)
        self.assertIn("kBluetoothHciWriteAclSelector = 17", control)
        self.assertIn("kBluetoothHciCancelAclReadSelector = 18", control)
        self.assertIn("makeSetEventMaskCommand()", user_client)
        self.assertIn("makeLeSetEventMaskCommand()", user_client)
        self.assertIn("hciIo->cancelEventRead()", user_client)
        self.assertIn("kIOUSBAbortAsynchronous", hci_io)
        self.assertIn("interruptEndpoint ? 0 : timeoutMilliseconds", hci_io)
        self.assertIn("armEventReadTimer(timeoutMilliseconds", hci_io)
        self.assertIn("eventReadTimerOccurred", hci_io)
        self.assertIn("cancelPendingEventRead()", swift_client)
        self.assertIn("hciIo->readAcl(", user_client)
        self.assertIn("hciIo->writeAcl(", user_client)
        self.assertIn("hciIo->cancelAclRead()", user_client)
        self.assertIn("cancelPendingAclRead()", swift_client)

    def test_acl_out_uses_persistent_asynchronous_transfers(self) -> None:
        driver_interface = read(
            PROBE_DIRECTORY / "AlfaBluetoothDriver.iig"
        )
        driver_source = read(PROBE_DIRECTORY / "AlfaBluetoothDriver.cpp")
        hci_header = read("Extension/DriverKitBluetoothHciIo.hpp")
        hci_source = read("Extension/DriverKitBluetoothHciIo.cpp")

        self.assertIn("CompleteBluetoothAclOut", driver_interface)
        self.assertIn(
            "TYPE(IOUSBHostPipe::CompleteAsyncIO)", driver_interface
        )
        self.assertIn(
            "QUEUENAME(BluetoothAclOutCompletionQueue)", driver_interface
        )
        self.assertIn(
            "completeAclWrite(action, status, actualByteCount)",
            driver_source,
        )
        self.assertIn("aclWriteSlotCount = 16", hci_header)
        self.assertIn(
            "slot.buffer.prepare(maximumAclPacketSize)", hci_source
        )
        self.assertIn("aclOutPipe_->AsyncIO(", hci_source)
        self.assertNotIn("aclOutPipe_->IO(", hci_source)

    def test_each_user_client_has_an_isolated_external_method_queue(
        self,
    ) -> None:
        source = read(PROBE_DIRECTORY / "AlfaBluetoothUserClient.cpp")

        self.assertIn("IODispatchQueue::Create(", source)
        self.assertIn("kIOUserClientQueueNameExternalMethod", source)
        self.assertIn("SetDispatchQueue(", source)


if __name__ == "__main__":
    unittest.main()
