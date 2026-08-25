from __future__ import annotations

import copy
from datetime import datetime
import importlib.util
from pathlib import Path
import plistlib
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parent.parent


def load_verifier():
    path = ROOT / "Tools" / "verify_signed_app.py"
    specification = importlib.util.spec_from_file_location(
        "verify_signed_app_test",
        path,
    )
    if specification is None or specification.loader is None:
        raise RuntimeError(f"Unable to load {path}")
    module = importlib.util.module_from_spec(specification)
    sys.modules[specification.name] = module
    specification.loader.exec_module(module)
    return module


VERIFIER = load_verifier()


class SignedAppFixture:
    team_identifier = "TESTTEAM01"

    def __init__(self) -> None:
        self.temporary_directory = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary_directory.name)
        self.application = self.root / "AlfaMacDriver.app"
        self.driver_extension = (
            self.application
            / "Contents"
            / "Library"
            / "SystemExtensions"
            / f"{VERIFIER.DEXT_BUNDLE_IDENTIFIER}.dext"
        )
        self.bluetooth_driver_extension = (
            self.application
            / "Contents"
            / "Library"
            / "SystemExtensions"
            / f"{VERIFIER.BLUETOOTH_DEXT_BUNDLE_IDENTIFIER}.dext"
        )
        self.app_entitlements = {
            VERIFIER.SYSTEM_EXTENSION_ENTITLEMENT: True,
            VERIFIER.USER_CLIENT_ENTITLEMENT: copy.deepcopy(
                VERIFIER.EXPECTED_USER_CLIENT_ACCESS
            ),
        }
        self.dext_entitlements = {
            VERIFIER.DRIVERKIT_ENTITLEMENT: True,
            VERIFIER.USB_TRANSPORT_ENTITLEMENT: copy.deepcopy(
                VERIFIER.EXPECTED_USB_TRANSPORT
            ),
        }
        self.bluetooth_dext_entitlements = copy.deepcopy(
            self.dext_entitlements
        )
        self.app_profile = self.make_profile(
            "AlfaMacDriver App Development",
            "APP-PROFILE-UUID",
            VERIFIER.APP_BUNDLE_IDENTIFIER,
            self.app_entitlements,
        )
        self.dext_profile = self.make_profile(
            "AlfaMacDriver DriverKit Development",
            "DEXT-PROFILE-UUID",
            VERIFIER.DEXT_BUNDLE_IDENTIFIER,
            self.dext_entitlements,
        )
        self.bluetooth_dext_profile = self.make_profile(
            "AlfaMacDriver Bluetooth DriverKit Development",
            "BLUETOOTH-DEXT-PROFILE-UUID",
            VERIFIER.BLUETOOTH_DEXT_BUNDLE_IDENTIFIER,
            self.bluetooth_dext_entitlements,
        )
        self.app_team_identifier = self.team_identifier
        self.dext_team_identifier = self.team_identifier
        self.bluetooth_dext_team_identifier = self.team_identifier
        self.app_ad_hoc = False
        self.dext_ad_hoc = False
        self.bluetooth_dext_ad_hoc = False
        self.verify_failure_path: Path | None = None
        self.commands: list[list[str]] = []
        self.create_bundle()

    def close(self) -> None:
        self.temporary_directory.cleanup()

    def make_profile(
        self,
        name: str,
        uuid: str,
        bundle_identifier: str,
        required_entitlements: dict,
    ) -> dict:
        entitlements = {
            "application-identifier": (
                f"{self.team_identifier}.{bundle_identifier}"
            ),
            "com.apple.developer.team-identifier": self.team_identifier,
        }
        entitlements.update(copy.deepcopy(required_entitlements))
        return {
            "Name": name,
            "UUID": uuid,
            "ExpirationDate": datetime(2099, 1, 1),
            "TeamIdentifier": [self.team_identifier],
            "Entitlements": entitlements,
        }

    def create_bundle(self) -> None:
        app_contents = self.application / "Contents"
        self.driver_extension.mkdir(parents=True)
        self.write_plist(
            app_contents / "Info.plist",
            {
                "CFBundleIdentifier": VERIFIER.APP_BUNDLE_IDENTIFIER,
                "CFBundleVersion": "1",
                "CFBundleShortVersionString": "0.1.0",
            },
        )
        self.write_plist(
            self.driver_extension / "Info.plist",
            {
                "CFBundleIdentifier": (
                    VERIFIER.DEXT_BUNDLE_IDENTIFIER
                ),
                "CFBundleVersion": "1",
                "CFBundleShortVersionString": "0.1.0",
                "IOKitPersonalities": {
                    "AlfaUsbDriver": {
                        **copy.deepcopy(VERIFIER.EXPECTED_PERSONALITY),
                        "AlfaDiagnosticUserClientProperties": {
                            "IOClass": "IOUserUserClient",
                            "IOUserClass": (
                                "AlfaDiagnosticUserClient"
                            ),
                            "IOServiceDEXTEntitlements": [
                                VERIFIER.USER_CLIENT_ENTITLEMENT
                            ],
                        },
                    }
                },
            },
        )
        self.bluetooth_driver_extension.mkdir(parents=True)
        self.write_plist(
            self.bluetooth_driver_extension / "Info.plist",
            {
                "CFBundleIdentifier": (
                    VERIFIER.BLUETOOTH_DEXT_BUNDLE_IDENTIFIER
                ),
                "CFBundleVersion": "1",
                "CFBundleShortVersionString": "0.1.0",
                "IOKitPersonalities": {
                    "AlfaBluetoothDriver": {
                        **copy.deepcopy(
                            VERIFIER.EXPECTED_BLUETOOTH_PERSONALITY
                        ),
                        "AlfaBluetoothUserClientProperties": {
                            "IOClass": "IOUserUserClient",
                            "IOUserClass": (
                                "AlfaBluetoothUserClient"
                            ),
                            "IOServiceDEXTEntitlements": [
                                VERIFIER.USER_CLIENT_ENTITLEMENT
                            ],
                        },
                    }
                },
            },
        )
        (app_contents / "embedded.provisionprofile").write_bytes(
            b"app-profile"
        )
        (self.driver_extension / "embedded.provisionprofile").write_bytes(
            b"dext-profile"
        )
        (
            self.bluetooth_driver_extension
            / "embedded.provisionprofile"
        ).write_bytes(b"bluetooth-dext-profile")

    def write_plist(self, path: Path, value: dict) -> None:
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("wb") as stream:
            plistlib.dump(value, stream)

    def runner(
        self,
        arguments: list[str],
    ) -> subprocess.CompletedProcess[bytes]:
        self.commands.append(arguments)
        path = Path(arguments[-1])
        is_driver_extension = ".dext" in str(path)
        is_bluetooth_driver_extension = (
            VERIFIER.BLUETOOTH_DEXT_BUNDLE_IDENTIFIER in str(path)
        )

        if arguments[0] == "codesign" and "--verify" in arguments:
            if (
                self.verify_failure_path is not None
                and path.resolve() == self.verify_failure_path.resolve()
            ):
                return self.result(arguments, 1, stderr=b"invalid signature")
            return self.result(arguments)

        if arguments[:3] == ["codesign", "-d", "--verbose=4"]:
            identifier = (
                VERIFIER.BLUETOOTH_DEXT_BUNDLE_IDENTIFIER
                if is_bluetooth_driver_extension
                else VERIFIER.DEXT_BUNDLE_IDENTIFIER
                if is_driver_extension
                else VERIFIER.APP_BUNDLE_IDENTIFIER
            )
            team_identifier = (
                self.bluetooth_dext_team_identifier
                if is_bluetooth_driver_extension
                else self.dext_team_identifier
                if is_driver_extension
                else self.app_team_identifier
            )
            ad_hoc = (
                self.bluetooth_dext_ad_hoc
                if is_bluetooth_driver_extension
                else self.dext_ad_hoc
                if is_driver_extension
                else self.app_ad_hoc
            )
            signature = (
                "Signature=adhoc\n"
                if ad_hoc
                else (
                    "Authority=Apple Development: Test "
                    f"({team_identifier})\n"
                )
            )
            metadata = (
                f"Identifier={identifier}\n"
                "CodeDirectory v=20400 flags=0x0(none)\n"
                f"{signature}"
                f"TeamIdentifier={team_identifier}\n"
            )
            return self.result(arguments, stderr=metadata.encode())

        if arguments[:4] == [
            "codesign",
            "-d",
            "--entitlements",
            ":-",
        ]:
            entitlements = (
                self.bluetooth_dext_entitlements
                if is_bluetooth_driver_extension
                else self.dext_entitlements
                if is_driver_extension
                else self.app_entitlements
            )
            return self.result(
                arguments,
                stdout=plistlib.dumps(entitlements),
            )

        if arguments[:4] == ["security", "cms", "-D", "-i"]:
            profile = (
                self.bluetooth_dext_profile
                if is_bluetooth_driver_extension
                else self.dext_profile
                if is_driver_extension
                else self.app_profile
            )
            return self.result(
                arguments,
                stdout=plistlib.dumps(profile),
            )

        raise AssertionError(f"Unexpected command: {arguments}")

    @staticmethod
    def result(
        arguments: list[str],
        returncode: int = 0,
        *,
        stdout: bytes = b"",
        stderr: bytes = b"",
    ) -> subprocess.CompletedProcess[bytes]:
        return subprocess.CompletedProcess(
            arguments,
            returncode,
            stdout=stdout,
            stderr=stderr,
        )


class SignedAppVerifierTests(unittest.TestCase):
    def setUp(self) -> None:
        self.fixture = SignedAppFixture()

    def tearDown(self) -> None:
        self.fixture.close()

    def verify(self):
        return VERIFIER.verify_signed_app(
            self.fixture.application,
            self.fixture.runner,
        )

    def verify_local(self):
        return VERIFIER.verify_signed_app(
            self.fixture.application,
            self.fixture.runner,
            local_ad_hoc=True,
        )

    def assert_verification_error(
        self,
        expected_message: str,
    ) -> None:
        with self.assertRaises(VERIFIER.VerificationError) as context:
            self.verify()
        self.assertIn(expected_message, str(context.exception))

    def assert_local_verification_error(
        self,
        expected_message: str,
    ) -> None:
        with self.assertRaises(VERIFIER.VerificationError) as context:
            self.verify_local()
        self.assertIn(expected_message, str(context.exception))

    def test_valid_signed_bundle_passes(self) -> None:
        summary = self.verify()
        self.assertEqual(summary.signature_mode, "apple")
        self.assertEqual(
            summary.team_identifier,
            self.fixture.team_identifier,
        )
        self.assertEqual(
            summary.application_profile,
            "AlfaMacDriver App Development",
        )
        self.assertEqual(
            summary.driver_extension_profile,
            "AlfaMacDriver DriverKit Development",
        )
        self.assertEqual(
            summary.bluetooth_driver_extension_profile,
            "AlfaMacDriver Bluetooth DriverKit Development",
        )

    def test_ad_hoc_application_is_rejected(self) -> None:
        self.fixture.app_ad_hoc = True
        self.fixture.app_team_identifier = "not set"
        self.assert_verification_error("Ad-hoc signature rejected")

    def test_valid_local_ad_hoc_bundle_passes_without_profiles(self) -> None:
        self.fixture.app_ad_hoc = True
        self.fixture.dext_ad_hoc = True
        self.fixture.bluetooth_dext_ad_hoc = True
        self.fixture.app_team_identifier = "not set"
        self.fixture.dext_team_identifier = "not set"
        self.fixture.bluetooth_dext_team_identifier = "not set"
        (
            self.fixture.application
            / "Contents"
            / "embedded.provisionprofile"
        ).unlink()
        (
            self.fixture.driver_extension
            / "embedded.provisionprofile"
        ).unlink()
        (
            self.fixture.bluetooth_driver_extension
            / "embedded.provisionprofile"
        ).unlink()

        summary = self.verify_local()

        self.assertEqual(summary.signature_mode, "local-ad-hoc")
        self.assertEqual(summary.team_identifier, "not set")
        self.assertFalse(
            any(command[0] == "security" for command in self.fixture.commands)
        )

    def test_local_mode_rejects_non_ad_hoc_driver_extension(self) -> None:
        self.fixture.app_ad_hoc = True
        self.fixture.app_team_identifier = "not set"
        self.assert_local_verification_error(
            "Local mode requires an ad-hoc signature"
        )

    def test_local_mode_still_validates_driver_entitlements(self) -> None:
        self.fixture.app_ad_hoc = True
        self.fixture.dext_ad_hoc = True
        self.fixture.bluetooth_dext_ad_hoc = True
        self.fixture.app_team_identifier = "not set"
        self.fixture.dext_team_identifier = "not set"
        self.fixture.bluetooth_dext_team_identifier = "not set"
        del self.fixture.dext_entitlements[
            VERIFIER.USB_TRANSPORT_ENTITLEMENT
        ]
        self.assert_local_verification_error(
            "signed DriverKit USB transport entitlement"
        )

    def test_mismatched_signing_teams_are_rejected(self) -> None:
        self.fixture.dext_team_identifier = "OTHERTEAM1"
        self.assert_verification_error(
            "application and driver extension signing teams"
        )

    def test_missing_user_client_entitlement_is_rejected(self) -> None:
        del self.fixture.app_entitlements[
            VERIFIER.USER_CLIENT_ENTITLEMENT
        ]
        self.assert_verification_error(
            "signed DriverKit user client entitlement"
        )

    def test_wrong_usb_identity_is_rejected(self) -> None:
        self.fixture.dext_entitlements[
            VERIFIER.USB_TRANSPORT_ENTITLEMENT
        ][0]["idProduct"] = 1
        self.assert_verification_error(
            "signed DriverKit USB transport entitlement"
        )

    def test_expired_profile_is_rejected(self) -> None:
        self.fixture.dext_profile["ExpirationDate"] = datetime(2020, 1, 1)
        self.assert_verification_error(
            "Provisioning profile expired"
        )

    def test_invalid_driver_personality_is_rejected(self) -> None:
        info_path = self.fixture.driver_extension / "Info.plist"
        with info_path.open("rb") as stream:
            info = plistlib.load(stream)
        info["IOKitPersonalities"]["AlfaUsbDriver"][
            "bInterfaceNumber"
        ] = 1
        self.fixture.write_plist(info_path, info)
        self.assert_verification_error(
            "driver personality bInterfaceNumber"
        )

    def test_user_client_properties_must_be_in_personality(self) -> None:
        info_path = self.fixture.driver_extension / "Info.plist"
        with info_path.open("rb") as stream:
            info = plistlib.load(stream)
        properties = info["IOKitPersonalities"]["AlfaUsbDriver"].pop(
            "AlfaDiagnosticUserClientProperties"
        )
        info["AlfaDiagnosticUserClientProperties"] = properties
        self.fixture.write_plist(info_path, info)
        self.assert_verification_error(
            "Driver personality user client properties missing"
        )

    def test_invalid_nested_signature_is_rejected(self) -> None:
        self.fixture.verify_failure_path = self.fixture.driver_extension
        self.assert_verification_error(
            "signature verification failed"
        )

    def test_invalid_bluetooth_personality_is_rejected(self) -> None:
        info_path = self.fixture.bluetooth_driver_extension / "Info.plist"
        with info_path.open("rb") as stream:
            info = plistlib.load(stream)
        info["IOKitPersonalities"]["AlfaBluetoothDriver"][
            "bInterfaceNumber"
        ] = 3
        self.fixture.write_plist(info_path, info)
        self.assert_verification_error(
            "Bluetooth driver personality bInterfaceNumber"
        )

    def test_invalid_bluetooth_signature_is_rejected(self) -> None:
        self.fixture.verify_failure_path = (
            self.fixture.bluetooth_driver_extension
        )
        self.assert_verification_error(
            "signature verification failed"
        )

    def test_bluetooth_signing_team_must_match_application(self) -> None:
        self.fixture.bluetooth_dext_team_identifier = "OTHERTEAM2"
        self.assert_verification_error(
            "application and Bluetooth driver extension signing teams"
        )


if __name__ == "__main__":
    unittest.main()
