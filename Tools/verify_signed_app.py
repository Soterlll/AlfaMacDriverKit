#!/usr/bin/env python3

from __future__ import annotations

import argparse
from collections.abc import Callable
from dataclasses import asdict, dataclass
from datetime import datetime, timezone
import json
from pathlib import Path
import plistlib
import subprocess
import sys
from typing import Any


APP_BUNDLE_IDENTIFIER = "com.MohallabKanan.AlfaMacDriver"
DEXT_BUNDLE_IDENTIFIER = (
    "com.MohallabKanan.AlfaMacDriver.AlfaUsbDriver"
)
BLUETOOTH_DEXT_BUNDLE_IDENTIFIER = (
    "com.MohallabKanan.AlfaMacDriver.AlfaBluetoothDriver"
)
EXPECTED_USER_CLIENT_ACCESS = [
    DEXT_BUNDLE_IDENTIFIER,
    BLUETOOTH_DEXT_BUNDLE_IDENTIFIER,
]
USER_CLIENT_ENTITLEMENT = (
    "com.apple.developer.driverkit.userclient-access"
)
SYSTEM_EXTENSION_ENTITLEMENT = (
    "com.apple.developer.system-extension.install"
)
DRIVERKIT_ENTITLEMENT = "com.apple.developer.driverkit"
USB_TRANSPORT_ENTITLEMENT = (
    "com.apple.developer.driverkit.transport.usb"
)
EXPECTED_USB_TRANSPORT = [{"idVendor": 0x0E8D, "idProduct": 0x7961}]
EXPECTED_PERSONALITY = {
    "idVendor": 0x0E8D,
    "idProduct": 0x7961,
    "bConfigurationValue": 1,
    "bInterfaceNumber": 3,
    "bInterfaceClass": 0xFF,
    "bInterfaceSubClass": 0xFF,
    "bInterfaceProtocol": 0xFF,
    "IOProviderClass": "IOUSBHostInterface",
}
EXPECTED_BLUETOOTH_PERSONALITY = {
    "idVendor": 0x0E8D,
    "idProduct": 0x7961,
    "bConfigurationValue": 1,
    "bInterfaceNumber": 0,
    "bInterfaceClass": 0xE0,
    "bInterfaceSubClass": 0x01,
    "bInterfaceProtocol": 0x01,
    "IOProviderClass": "IOUSBHostInterface",
}
APPLE_SIGNING_AUTHORITIES = (
    "Apple Development:",
    "Apple Distribution:",
    "Developer ID Application:",
    "Mac Developer:",
    "3rd Party Mac Developer Application:",
)


class VerificationError(RuntimeError):
    pass


@dataclass(frozen=True)
class CodeSignature:
    identifier: str
    team_identifier: str
    authority: str
    entitlements: dict[str, Any]


@dataclass(frozen=True)
class ProvisioningProfile:
    name: str
    uuid: str
    expiration: datetime
    entitlements: dict[str, Any]


@dataclass(frozen=True)
class VerificationSummary:
    application: str
    driver_extension: str
    bluetooth_driver_extension: str
    signature_mode: str
    team_identifier: str
    application_profile: str
    driver_extension_profile: str
    bluetooth_driver_extension_profile: str


CommandRunner = Callable[
    [list[str]], subprocess.CompletedProcess[bytes]
]


def run_command(arguments: list[str]) -> subprocess.CompletedProcess[bytes]:
    return subprocess.run(
        arguments,
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )


def verify_signed_app(
    application: Path,
    command_runner: CommandRunner = run_command,
    *,
    local_ad_hoc: bool = False,
) -> VerificationSummary:
    application = application.expanduser().resolve()
    if not application.is_dir() or application.suffix != ".app":
        raise VerificationError(
            f"Application bundle not found: {application}"
        )

    app_info = load_plist(
        application / "Contents" / "Info.plist",
        "application Info.plist",
    )
    require_equal(
        app_info.get("CFBundleIdentifier"),
        APP_BUNDLE_IDENTIFIER,
        "application bundle identifier",
    )

    driver_extension = (
        application
        / "Contents"
        / "Library"
        / "SystemExtensions"
        / f"{DEXT_BUNDLE_IDENTIFIER}.dext"
    )
    if not driver_extension.is_dir():
        raise VerificationError(
            f"Driver extension not found: {driver_extension}"
        )
    require_inside(driver_extension, application)

    dext_info = load_plist(
        driver_extension / "Info.plist",
        "driver extension Info.plist",
    )
    validate_driver_extension_info(dext_info)
    require_equal(
        dext_info.get("CFBundleVersion"),
        app_info.get("CFBundleVersion"),
        "application and driver extension bundle versions",
    )
    require_equal(
        dext_info.get("CFBundleShortVersionString"),
        app_info.get("CFBundleShortVersionString"),
        "application and driver extension short versions",
    )

    bluetooth_driver_extension = (
        application
        / "Contents"
        / "Library"
        / "SystemExtensions"
        / f"{BLUETOOTH_DEXT_BUNDLE_IDENTIFIER}.dext"
    )
    if not bluetooth_driver_extension.is_dir():
        raise VerificationError(
            "Bluetooth DriverKit extension not found: "
            f"{bluetooth_driver_extension}"
        )
    require_inside(bluetooth_driver_extension, application)
    bluetooth_dext_info = load_plist(
        bluetooth_driver_extension / "Info.plist",
        "Bluetooth driver extension Info.plist",
    )
    validate_bluetooth_driver_extension_info(bluetooth_dext_info)
    require_equal(
        bluetooth_dext_info.get("CFBundleVersion"),
        app_info.get("CFBundleVersion"),
        "application and Bluetooth driver extension bundle versions",
    )
    require_equal(
        bluetooth_dext_info.get("CFBundleShortVersionString"),
        app_info.get("CFBundleShortVersionString"),
        "application and Bluetooth driver extension short versions",
    )

    app_signature = inspect_signature(
        application,
        deep=True,
        command_runner=command_runner,
        local_ad_hoc=local_ad_hoc,
    )
    dext_signature = inspect_signature(
        driver_extension,
        deep=False,
        command_runner=command_runner,
        local_ad_hoc=local_ad_hoc,
    )
    bluetooth_dext_signature = inspect_signature(
        bluetooth_driver_extension,
        deep=False,
        command_runner=command_runner,
        local_ad_hoc=local_ad_hoc,
    )
    require_equal(
        app_signature.identifier,
        APP_BUNDLE_IDENTIFIER,
        "signed application identifier",
    )
    require_equal(
        dext_signature.identifier,
        DEXT_BUNDLE_IDENTIFIER,
        "signed driver extension identifier",
    )
    require_equal(
        dext_signature.team_identifier,
        app_signature.team_identifier,
        "application and driver extension signing teams",
    )
    require_equal(
        bluetooth_dext_signature.identifier,
        BLUETOOTH_DEXT_BUNDLE_IDENTIFIER,
        "signed Bluetooth driver extension identifier",
    )
    require_equal(
        bluetooth_dext_signature.team_identifier,
        app_signature.team_identifier,
        "application and Bluetooth driver extension signing teams",
    )

    validate_application_entitlements(app_signature.entitlements)
    validate_driver_extension_entitlements(
        dext_signature.entitlements
    )
    validate_driver_extension_entitlements(
        bluetooth_dext_signature.entitlements
    )

    if local_ad_hoc:
        app_profile_name = "not required (local ad-hoc mode)"
        dext_profile_name = "not required (local ad-hoc mode)"
        bluetooth_dext_profile_name = (
            "not required (local ad-hoc mode)"
        )
    else:
        app_profile = inspect_profile(
            application / "Contents" / "embedded.provisionprofile",
            APP_BUNDLE_IDENTIFIER,
            app_signature.team_identifier,
            command_runner,
        )
        dext_profile = inspect_profile(
            driver_extension / "embedded.provisionprofile",
            DEXT_BUNDLE_IDENTIFIER,
            dext_signature.team_identifier,
            command_runner,
        )
        bluetooth_dext_profile = inspect_profile(
            bluetooth_driver_extension / "embedded.provisionprofile",
            BLUETOOTH_DEXT_BUNDLE_IDENTIFIER,
            bluetooth_dext_signature.team_identifier,
            command_runner,
        )
        validate_profile_entitlement(
            app_profile,
            SYSTEM_EXTENSION_ENTITLEMENT,
            True,
        )
        validate_profile_entitlement(
            app_profile,
            USER_CLIENT_ENTITLEMENT,
            EXPECTED_USER_CLIENT_ACCESS,
        )
        validate_profile_entitlement(
            dext_profile,
            DRIVERKIT_ENTITLEMENT,
            True,
        )
        validate_profile_entitlement(
            dext_profile,
            USB_TRANSPORT_ENTITLEMENT,
            EXPECTED_USB_TRANSPORT,
        )
        validate_profile_entitlement(
            bluetooth_dext_profile,
            DRIVERKIT_ENTITLEMENT,
            True,
        )
        validate_profile_entitlement(
            bluetooth_dext_profile,
            USB_TRANSPORT_ENTITLEMENT,
            EXPECTED_USB_TRANSPORT,
        )
        app_profile_name = app_profile.name
        dext_profile_name = dext_profile.name
        bluetooth_dext_profile_name = bluetooth_dext_profile.name

    return VerificationSummary(
        application=str(application),
        driver_extension=str(driver_extension),
        bluetooth_driver_extension=str(bluetooth_driver_extension),
        signature_mode="local-ad-hoc" if local_ad_hoc else "apple",
        team_identifier=app_signature.team_identifier,
        application_profile=app_profile_name,
        driver_extension_profile=dext_profile_name,
        bluetooth_driver_extension_profile=bluetooth_dext_profile_name,
    )


def inspect_signature(
    path: Path,
    *,
    deep: bool,
    command_runner: CommandRunner,
    local_ad_hoc: bool,
) -> CodeSignature:
    verify_arguments = ["codesign", "--verify", "--strict", "--verbose=2"]
    if deep:
        verify_arguments.append("--deep")
    verify_arguments.append(str(path))
    require_command_success(
        command_runner(verify_arguments),
        f"signature verification failed for {path}",
    )

    metadata_result = command_runner(
        ["codesign", "-d", "--verbose=4", str(path)]
    )
    require_command_success(
        metadata_result,
        f"unable to read signature metadata for {path}",
    )
    metadata = parse_codesign_metadata(
        metadata_result.stdout + b"\n" + metadata_result.stderr
    )
    identifier = require_metadata(metadata, "Identifier", path)
    team_identifier = require_metadata(
        metadata, "TeamIdentifier", path
    )
    flags = " ".join(metadata.get("CodeDirectory", []))
    signatures = metadata.get("Signature", [])
    is_ad_hoc = (
        team_identifier == "not set"
        or "adhoc" in flags.lower()
        or any("adhoc" in value.lower() for value in signatures)
    )

    authorities = metadata.get("Authority", [])
    if local_ad_hoc:
        if not is_ad_hoc:
            raise VerificationError(
                f"Local mode requires an ad-hoc signature: {path}"
            )
        if team_identifier != "not set":
            raise VerificationError(
                f"Ad-hoc TeamIdentifier must be unset: {path}"
            )
        if authorities:
            raise VerificationError(
                f"Ad-hoc signature has an unexpected authority: {path}"
            )
        authority = "ad-hoc"
    elif is_ad_hoc:
        raise VerificationError(f"Ad-hoc signature rejected: {path}")
    else:
        if not authorities:
            raise VerificationError(
                f"Apple signing authority missing: {path}"
            )
        authority = authorities[0]
        if not authority.startswith(APPLE_SIGNING_AUTHORITIES):
            raise VerificationError(
                f"Unsupported signing authority for {path}: {authority}"
            )

    entitlements_result = command_runner(
        ["codesign", "-d", "--entitlements", ":-", str(path)]
    )
    require_command_success(
        entitlements_result,
        f"unable to read signed entitlements for {path}",
    )
    entitlements = load_plist_bytes(
        entitlements_result.stdout,
        f"signed entitlements for {path}",
    )
    return CodeSignature(
        identifier=identifier,
        team_identifier=team_identifier,
        authority=authority,
        entitlements=entitlements,
    )


def inspect_profile(
    path: Path,
    bundle_identifier: str,
    team_identifier: str,
    command_runner: CommandRunner,
) -> ProvisioningProfile:
    if not path.is_file():
        raise VerificationError(
            f"Embedded provisioning profile not found: {path}"
        )
    result = command_runner(
        ["security", "cms", "-D", "-i", str(path)]
    )
    require_command_success(
        result,
        f"unable to decode provisioning profile {path}",
    )
    profile = load_plist_bytes(
        result.stdout,
        f"provisioning profile {path}",
    )

    name = profile.get("Name")
    uuid = profile.get("UUID")
    expiration = profile.get("ExpirationDate")
    profile_teams = profile.get("TeamIdentifier")
    entitlements = profile.get("Entitlements")
    if not isinstance(name, str) or not name:
        raise VerificationError(f"Profile name missing: {path}")
    if not isinstance(uuid, str) or not uuid:
        raise VerificationError(f"Profile UUID missing: {path}")
    if not isinstance(expiration, datetime):
        raise VerificationError(
            f"Profile expiration date missing: {path}"
        )
    current_time = datetime.now(timezone.utc).replace(tzinfo=None)
    comparable_expiration = expiration.replace(tzinfo=None)
    if comparable_expiration <= current_time:
        raise VerificationError(
            f"Provisioning profile expired: {name}"
        )
    if (
        not isinstance(profile_teams, list)
        or team_identifier not in profile_teams
    ):
        raise VerificationError(
            f"Profile team does not match signature: {name}"
        )
    if not isinstance(entitlements, dict):
        raise VerificationError(
            f"Profile entitlements missing: {name}"
        )
    require_equal(
        entitlements.get("com.apple.developer.team-identifier"),
        team_identifier,
        f"profile team entitlement for {name}",
    )
    application_identifier = entitlements.get(
        "application-identifier"
    )
    require_equal(
        application_identifier,
        f"{team_identifier}.{bundle_identifier}",
        f"profile application identifier for {name}",
    )
    return ProvisioningProfile(
        name=name,
        uuid=uuid,
        expiration=expiration,
        entitlements=entitlements,
    )


def validate_application_entitlements(
    entitlements: dict[str, Any],
) -> None:
    require_equal(
        entitlements.get(SYSTEM_EXTENSION_ENTITLEMENT),
        True,
        "signed system extension install entitlement",
    )
    require_equal(
        entitlements.get(USER_CLIENT_ENTITLEMENT),
        EXPECTED_USER_CLIENT_ACCESS,
        "signed DriverKit user client entitlement",
    )


def validate_driver_extension_entitlements(
    entitlements: dict[str, Any],
) -> None:
    require_equal(
        entitlements.get(DRIVERKIT_ENTITLEMENT),
        True,
        "signed DriverKit entitlement",
    )
    require_equal(
        entitlements.get(USB_TRANSPORT_ENTITLEMENT),
        EXPECTED_USB_TRANSPORT,
        "signed DriverKit USB transport entitlement",
    )


def validate_profile_entitlement(
    profile: ProvisioningProfile,
    key: str,
    expected: Any,
) -> None:
    require_equal(
        profile.entitlements.get(key),
        expected,
        f"profile entitlement {key} in {profile.name}",
    )


def validate_driver_extension_info(info: dict[str, Any]) -> None:
    require_equal(
        info.get("CFBundleIdentifier"),
        DEXT_BUNDLE_IDENTIFIER,
        "driver extension bundle identifier",
    )
    personalities = info.get("IOKitPersonalities")
    if not isinstance(personalities, dict):
        raise VerificationError(
            "Driver extension IOKit personalities missing"
        )
    personality = personalities.get("AlfaUsbDriver")
    if not isinstance(personality, dict):
        raise VerificationError(
            "AlfaUsbDriver IOKit personality missing"
        )
    for key, expected in EXPECTED_PERSONALITY.items():
        require_equal(
            personality.get(key),
            expected,
            f"driver personality {key}",
        )

    user_client = personality.get(
        "AlfaDiagnosticUserClientProperties"
    )
    if not isinstance(user_client, dict):
        raise VerificationError(
            "Driver personality user client properties missing"
        )
    require_equal(
        user_client.get("IOClass"),
        "IOUserUserClient",
        "driver user client kernel class",
    )
    require_equal(
        user_client.get("IOUserClass"),
        "AlfaDiagnosticUserClient",
        "driver user client class",
    )
    require_equal(
        user_client.get("IOServiceDEXTEntitlements"),
        [USER_CLIENT_ENTITLEMENT],
        "driver extension user client access policy",
    )


def validate_bluetooth_driver_extension_info(
    info: dict[str, Any],
) -> None:
    require_equal(
        info.get("CFBundleIdentifier"),
        BLUETOOTH_DEXT_BUNDLE_IDENTIFIER,
        "Bluetooth driver extension bundle identifier",
    )
    personalities = info.get("IOKitPersonalities")
    if not isinstance(personalities, dict):
        raise VerificationError(
            "Bluetooth driver extension IOKit personalities missing"
        )
    personality = personalities.get("AlfaBluetoothDriver")
    if not isinstance(personality, dict):
        raise VerificationError(
            "AlfaBluetoothDriver IOKit personality missing"
        )
    for key, expected in EXPECTED_BLUETOOTH_PERSONALITY.items():
        require_equal(
            personality.get(key),
            expected,
            f"Bluetooth driver personality {key}",
        )

    user_client = personality.get(
        "AlfaBluetoothUserClientProperties"
    )
    if not isinstance(user_client, dict):
        raise VerificationError(
            "Bluetooth driver personality user client properties missing"
        )
    require_equal(
        user_client.get("IOClass"),
        "IOUserUserClient",
        "Bluetooth driver user client kernel class",
    )
    require_equal(
        user_client.get("IOUserClass"),
        "AlfaBluetoothUserClient",
        "Bluetooth driver user client class",
    )
    require_equal(
        user_client.get("IOServiceDEXTEntitlements"),
        [USER_CLIENT_ENTITLEMENT],
        "Bluetooth driver extension user client access policy",
    )


def parse_codesign_metadata(
    output: bytes,
) -> dict[str, list[str]]:
    metadata: dict[str, list[str]] = {}
    for line in output.decode("utf-8", errors="replace").splitlines():
        key, separator, value = line.partition("=")
        if separator:
            metadata.setdefault(key.strip(), []).append(value.strip())
    return metadata


def require_metadata(
    metadata: dict[str, list[str]],
    key: str,
    path: Path,
) -> str:
    values = metadata.get(key)
    if not values or not values[0]:
        raise VerificationError(
            f"Signature metadata {key} missing: {path}"
        )
    return values[0]


def require_command_success(
    result: subprocess.CompletedProcess[bytes],
    message: str,
) -> None:
    if result.returncode == 0:
        return
    detail = (result.stderr or result.stdout).decode(
        "utf-8", errors="replace"
    ).strip()
    if detail:
        raise VerificationError(f"{message}: {detail}")
    raise VerificationError(message)


def load_plist(
    path: Path,
    label: str,
) -> dict[str, Any]:
    if not path.is_file():
        raise VerificationError(f"{label} not found: {path}")
    try:
        with path.open("rb") as stream:
            value = plistlib.load(stream)
    except (OSError, plistlib.InvalidFileException) as error:
        raise VerificationError(
            f"Unable to read {label}: {error}"
        ) from error
    if not isinstance(value, dict):
        raise VerificationError(f"Invalid {label}")
    return value


def load_plist_bytes(
    data: bytes,
    label: str,
) -> dict[str, Any]:
    try:
        value = plistlib.loads(data)
    except plistlib.InvalidFileException as error:
        raise VerificationError(f"Invalid {label}") from error
    if not isinstance(value, dict):
        raise VerificationError(f"Invalid {label}")
    return value


def require_inside(path: Path, parent: Path) -> None:
    try:
        path.resolve().relative_to(parent.resolve())
    except ValueError as error:
        raise VerificationError(
            f"Driver extension escapes application bundle: {path}"
        ) from error


def require_equal(actual: Any, expected: Any, label: str) -> None:
    if actual != expected:
        raise VerificationError(
            f"Invalid {label}: expected {expected!r}, got {actual!r}"
        )


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description=(
            "Verify AlfaMacDriver signatures, entitlements, profiles, "
            "and USB matching before system extension activation."
        )
    )
    parser.add_argument("application", type=Path)
    parser.add_argument(
        "--json",
        action="store_true",
        help="Print a machine-readable verification summary.",
    )
    parser.add_argument(
        "--local-ad-hoc",
        action="store_true",
        help=(
            "Require local ad-hoc signatures and skip provisioning "
            "profiles. For development on an explicitly configured "
            "test Mac only."
        ),
    )
    options = parser.parse_args(arguments)

    if options.local_ad_hoc:
        print(
            "WARNING: accepting a local ad-hoc DriverKit build. "
            "This mode is not suitable for distribution.",
            file=sys.stderr,
        )

    try:
        summary = verify_signed_app(
            options.application,
            local_ad_hoc=options.local_ad_hoc,
        )
    except VerificationError as error:
        print(f"Signed build verification failed: {error}", file=sys.stderr)
        return 1

    if options.json:
        print(json.dumps(asdict(summary), indent=2, sort_keys=True))
    else:
        print("Signed build verification passed.")
        print(f"Application: {summary.application}")
        print(f"Driver extension: {summary.driver_extension}")
        print(
            "Bluetooth driver extension: "
            f"{summary.bluetooth_driver_extension}"
        )
        print(f"Signature mode: {summary.signature_mode}")
        print(f"Team identifier: {summary.team_identifier}")
        print(f"Application profile: {summary.application_profile}")
        print(
            "Driver extension profile: "
            f"{summary.driver_extension_profile}"
        )
        print(
            "Bluetooth driver extension profile: "
            f"{summary.bluetooth_driver_extension_profile}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
