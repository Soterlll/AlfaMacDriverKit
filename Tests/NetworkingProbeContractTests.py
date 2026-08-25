#!/usr/bin/env python3

import plistlib
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent


def read(relative_path: str) -> str:
    return (ROOT / relative_path).read_text(encoding="utf-8")


class NetworkingProbeContractTests(unittest.TestCase):
    def test_probe_is_an_independent_driver_extension_target(self) -> None:
        project = read("AlfaMacDriver.xcodeproj/project.pbxproj")
        self.assertIn("name = AlfaEthernetProbe;", project)
        self.assertIn(
            "path = com.MohallabKanan.AlfaMacDriver.AlfaEthernetProbe.dext;",
            project,
        )
        self.assertIn(
            "PRODUCT_BUNDLE_IDENTIFIER = "
            "com.MohallabKanan.AlfaMacDriver.AlfaEthernetProbe;",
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
        self.assertIn("A10000000000000000000032", application_target)
        self.assertNotIn("E10000000000000000000030", application_target)

        embed_phase_start = project.index(
            "A10000000000000000000015 = {isa = PBXCopyFilesBuildPhase;"
        )
        embed_phase_end = project.index("\n", embed_phase_start)
        embed_phase = project[embed_phase_start:embed_phase_end]
        self.assertIn("A10000000000000000000074", embed_phase)
        self.assertNotIn("E10000000000000000000007", embed_phase)

    def test_probe_has_an_isolated_runtime_host(self) -> None:
        project = read("AlfaMacDriver.xcodeproj/project.pbxproj")
        self.assertIn("name = AlfaEthernetProbeHost;", project)
        self.assertIn(
            "PRODUCT_BUNDLE_IDENTIFIER = "
            "com.MohallabKanan.AlfaMacDriver.AlfaEthernetProbeHost;",
            project,
        )
        self.assertIn(
            "dependencies = (F10000000000000000000032);",
            project,
        )
        self.assertIn(
            "files = (F10000000000000000000012); "
            'name = "Embed System Extensions";',
            project,
        )

        with (
            ROOT
            / "Experiments/NetworkingDriverKitProbe/Host"
            / "AlfaEthernetProbeHost.entitlements"
        ).open("rb") as handle:
            entitlements = plistlib.load(handle)
        self.assertTrue(
            entitlements["com.apple.developer.system-extension.install"]
        )

        host_source = read(
            "Experiments/NetworkingDriverKitProbe/Host/main.swift"
        )
        launch_method = host_source[
            host_source.index("func applicationDidFinishLaunching")
        :]
        launch_method = launch_method[: launch_method.index("\n  }")]
        self.assertNotIn("submit(", launch_method)
        self.assertIn('Button("Activate Probe"', host_source)

    def test_probe_uses_networking_driverkit_runtime_personality(self) -> None:
        with (
            ROOT / "Experiments/NetworkingDriverKitProbe/Info.plist"
        ).open("rb") as handle:
            info = plistlib.load(handle)
        personality = info["IOKitPersonalities"]["AlfaEthernetProbe"]
        self.assertEqual(personality["IOProviderClass"], "IOUserResources")
        self.assertEqual(personality["IOResourceMatch"], "IOKit")
        self.assertEqual(personality["IOClass"], "IOUserNetworkEthernet")
        self.assertEqual(
            personality["CFBundleIdentifierKernel"],
            "com.apple.iokit.IONetworkFamily",
        )
        self.assertEqual(info["OSBundleRequired"], "DriverKit")
        self.assertEqual(
            info["OSBundleLibraries"]["com.apple.iokit.IONetworkFamily"],
            "1.0",
        )

    def test_probe_declares_required_networking_entitlements(self) -> None:
        with (
            ROOT
            / "Experiments/NetworkingDriverKitProbe"
            / "AlfaEthernetProbe.entitlements"
        ).open("rb") as handle:
            entitlements = plistlib.load(handle)
        self.assertTrue(entitlements["com.apple.developer.driverkit"])
        self.assertTrue(
            entitlements[
                "com.apple.developer.driverkit.family.networking"
            ]
        )
        project = read("AlfaMacDriver.xcodeproj/project.pbxproj")
        self.assertIn(
            "CODE_SIGN_ENTITLEMENTS = "
            "Experiments/NetworkingDriverKitProbe/"
            "AlfaEthernetProbe.entitlements;",
            project,
        )

    def test_probe_reports_link_only_while_loopback_is_enabled(self) -> None:
        source = read(
            "Experiments/NetworkingDriverKitProbe/AlfaEthernetProbe.cpp"
        )
        self.assertIn("kIOUserNetworkLinkStatusInactive", source)
        self.assertIn("kIOUserNetworkLinkStatusActive", source)
        self.assertIn("disableQueues(ivars);", source)
        self.assertIn("lifecycle->acceptsPackets()", source)

    def test_probe_uses_four_bounded_packet_queues(self) -> None:
        source = read(
            "Experiments/NetworkingDriverKitProbe/AlfaEthernetProbe.cpp"
        )
        interface = read(
            "Experiments/NetworkingDriverKitProbe/AlfaEthernetProbe.iig"
        )
        core = read(
            "Experiments/NetworkingDriverKitProbe/"
            "SyntheticEthernetCore.hpp"
        )
        self.assertIn("kQueueCapacity = 128", source)
        self.assertIn("kSyntheticQueueCapacity = 128", core)
        self.assertIn("InterfaceLifecycle", source)
        self.assertIn("InterfaceLifecycleState", core)
        self.assertIn("txSubmissionQueue", interface)
        self.assertIn("txCompletionQueue", interface)
        self.assertIn("rxSubmissionQueue", interface)
        self.assertIn("rxCompletionQueue", interface)
        self.assertIn("CreateActionTxPacketAvailable", source)
        self.assertIn("SetDataAvailableHandler", source)

    def test_probe_connects_portable_copy_to_driverkit_queues(self) -> None:
        source = read(
            "Experiments/NetworkingDriverKitProbe/AlfaEthernetProbe.cpp"
        )
        self.assertIn("copyEthernetFrame(", source)
        self.assertIn("txSubmissionQueue->DequeuePackets", source)
        self.assertIn("rxSubmissionQueue->DequeuePackets", source)
        self.assertIn("rxCompletionQueue", source)
        self.assertIn("txCompletionQueue", source)
        self.assertIn("setCompletionStatus(kIOReturnSuccess)", source)

    def test_probe_models_sleep_wake_and_bounded_stop(self) -> None:
        source = read(
            "Experiments/NetworkingDriverKitProbe/AlfaEthernetProbe.cpp"
        )
        core = read(
            "Experiments/NetworkingDriverKitProbe/"
            "SyntheticEthernetCore.hpp"
        )
        self.assertIn("setPowerState", source)
        self.assertIn("lifecycle->suspend()", source)
        self.assertIn("lifecycle->resume()", source)
        self.assertIn("InterfaceLifecycleState::suspended", source)
        self.assertIn("LifecycleResult suspend()", core)
        self.assertIn("LifecycleResult resume()", core)


if __name__ == "__main__":
    unittest.main()
