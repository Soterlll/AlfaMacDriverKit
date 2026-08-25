#!/usr/bin/env python3

import json
import plistlib
import re
import struct
import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
EXPECTED_VERSION = "0.7.0"
EXPECTED_BUILD = "126"
EXPECTED_ETHERNET_PROBE_VERSION = "0.6.0"
EXPECTED_ETHERNET_PROBE_BUILD = "41"
EXPECTED_PUBLIC_AUTHOR = "Mohallab Kanan"
EXPECTED_ICON_FILES = {
    "icon_16x16.png": (16, 16),
    "icon_16x16@2x.png": (32, 32),
    "icon_32x32.png": (32, 32),
    "icon_32x32@2x.png": (64, 64),
    "icon_128x128.png": (128, 128),
    "icon_128x128@2x.png": (256, 256),
    "icon_256x256.png": (256, 256),
    "icon_256x256@2x.png": (512, 512),
    "icon_512x512.png": (512, 512),
    "icon_512x512@2x.png": (1024, 1024),
}
EXPECTED_SCREENSHOTS = {
    Path("Documentation/Images/network-dashboard.png"): (2360, 1520),
    Path("Documentation/Images/bluetooth-dashboard.png"): (2360, 1520),
}
FORBIDDEN_SUFFIXES = {
    ".cer",
    ".csr",
    ".key",
    ".mobileprovision",
    ".p12",
    ".pcap",
    ".pcapng",
    ".pem",
    ".provisionprofile",
}
FORBIDDEN_PARTS = {"build", "DerivedData", "LocalFirmware"}
PUBLIC_DOCUMENTS = [
    Path("README.md"),
    Path("CITATION.cff"),
    Path("CODE_OF_CONDUCT.md"),
    Path("CONTRIBUTING.md"),
    Path("SECURITY.md"),
    Path("SUPPORT.md"),
    Path("THIRD_PARTY_NOTICES.md"),
    Path("Tools/Kismet/LICENSE.md"),
]


def repository_files() -> list[Path]:
    result = subprocess.run(
        [
            "git",
            "ls-files",
            "--cached",
            "--others",
            "--exclude-standard",
            "-z",
        ],
        cwd=ROOT,
        check=True,
        capture_output=True,
    )
    return [
        Path(value.decode("utf-8"))
        for value in result.stdout.split(b"\0")
        if value
    ]


def png_dimensions(path: Path) -> tuple[int, int]:
    data = path.read_bytes()
    if len(data) < 24 or data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a valid PNG header")
    return struct.unpack(">II", data[16:24])


def contains_arabic(text: str) -> bool:
    return any(
        "\u0600" <= character <= "\u06ff"
        or "\u0750" <= character <= "\u077f"
        or "\u08a0" <= character <= "\u08ff"
        for character in text
    )


def read_plist(path: Path) -> dict:
    with path.open("rb") as handle:
        return plistlib.load(handle)


def verify() -> list[str]:
    errors: list[str] = []
    files = repository_files()

    for relative_path in files:
        if any(part in FORBIDDEN_PARTS for part in relative_path.parts):
            errors.append(f"Forbidden local directory is publishable: {relative_path}")
        if relative_path.name == ".DS_Store" or relative_path.name.startswith("._"):
            errors.append(f"Forbidden macOS metadata is publishable: {relative_path}")
        if relative_path.suffix.lower() in FORBIDDEN_SUFFIXES:
            errors.append(f"Forbidden private artifact is publishable: {relative_path}")
        if re.search(r"\.v[0-9]+-before-", relative_path.name):
            errors.append(f"Forbidden local backup is publishable: {relative_path}")

        absolute_path = ROOT / relative_path
        if absolute_path.is_file():
            data = absolute_path.read_bytes()
            if re.search(rb"/Users/[A-Za-z0-9._-]+/", data):
                errors.append(f"Absolute developer path found: {relative_path}")

    publishable_files = set(files)
    documentation = [
        *PUBLIC_DOCUMENTS,
        *[
            path
            for path in sorted(Path("Documentation").glob("*.md"))
            if path in publishable_files
        ],
    ]
    for relative_path in documentation:
        absolute_path = ROOT / relative_path
        if not absolute_path.is_file():
            errors.append(f"Required public document is missing: {relative_path}")
            continue
        if contains_arabic(absolute_path.read_text(encoding="utf-8")):
            errors.append(f"Non-English script found in public document: {relative_path}")

    required_files = [
        Path("LICENSE"),
        Path("CITATION.cff"),
        Path("CODE_OF_CONDUCT.md"),
        Path("SECURITY.md"),
        Path("SUPPORT.md"),
        Path("CONTRIBUTING.md"),
        Path("THIRD_PARTY_NOTICES.md"),
        Path("Documentation/PUBLISHING.md"),
        Path("Documentation/DEVELOPER_PREVIEW.md"),
        Path("Documentation/RELEASE_NOTES_0.7.0.md"),
        Path("Documentation/STATION_MODE_PLAN.md"),
        *EXPECTED_SCREENSHOTS,
        Path("Experiments/NetworkingDriverKitProbe/RUNTIME_VALIDATION.md"),
        Path("ThirdParty/MediaTekFirmware/LICENCE.mediatek"),
        Path("ThirdParty/libsbc/COPYING.LIB"),
        Path("Tools/Kismet/COPYING.GPL-2.0.txt"),
    ]
    for relative_path in required_files:
        if not (ROOT / relative_path).is_file():
            errors.append(f"Required publication file is missing: {relative_path}")

    license_text = (ROOT / "LICENSE").read_text(encoding="utf-8")
    if f"Copyright (c) 2026 {EXPECTED_PUBLIC_AUTHOR}" not in license_text:
        errors.append("Unexpected public author in LICENSE")

    kismet_manifest = (ROOT / "Tools/Kismet/manifest.conf").read_text(
        encoding="utf-8"
    )
    if f"author={EXPECTED_PUBLIC_AUTHOR}" not in kismet_manifest:
        errors.append("Unexpected public author in Kismet manifest")

    app_info = read_plist(ROOT / "App/Info.plist")
    extension_info = read_plist(ROOT / "Extension/Info.plist")
    ethernet_probe_info = read_plist(
        ROOT / "Experiments/NetworkingDriverKitProbe/Info.plist"
    )
    ethernet_probe_host_info = read_plist(
        ROOT / "Experiments/NetworkingDriverKitProbe/Host/Info.plist"
    )
    bluetooth_driver_info = read_plist(
        ROOT / "Experiments/BluetoothDriverKitProbe/Info.plist"
    )
    for name, info in (
        ("application", app_info),
        ("extension", extension_info),
        ("Bluetooth extension", bluetooth_driver_info),
    ):
        if info.get("CFBundleShortVersionString") != EXPECTED_VERSION:
            errors.append(f"Unexpected {name} version")
        if info.get("CFBundleVersion") != EXPECTED_BUILD:
            errors.append(f"Unexpected {name} build number")
    for name, info in (
        ("experimental Ethernet extension", ethernet_probe_info),
        ("experimental Ethernet host", ethernet_probe_host_info),
    ):
        if info.get("CFBundleShortVersionString") != EXPECTED_ETHERNET_PROBE_VERSION:
            errors.append(f"Unexpected {name} version")
        if info.get("CFBundleVersion") != EXPECTED_ETHERNET_PROBE_BUILD:
            errors.append(f"Unexpected {name} build number")
    if app_info.get("CFBundleIconName") != "AppIcon":
        errors.append("Application icon name is not AppIcon")

    probe_personalities = ethernet_probe_info.get("IOKitPersonalities", {})
    probe_personality = probe_personalities.get("AlfaEthernetProbe", {})
    if probe_personality.get("IOResourceMatch") != "IOKit":
        errors.append("Experimental Ethernet extension has an unexpected resource match")
    if probe_personality.get("IOClass") != "IOUserNetworkEthernet":
        errors.append("Experimental Ethernet extension has an unexpected IOClass")

    probe_entitlements = read_plist(
        ROOT / "Experiments/NetworkingDriverKitProbe/AlfaEthernetProbe.entitlements"
    )
    if probe_entitlements.get("com.apple.developer.driverkit") is not True:
        errors.append("Experimental Ethernet extension lacks DriverKit entitlement")
    if (
        probe_entitlements.get("com.apple.developer.driverkit.family.networking")
        is not True
    ):
        errors.append("Experimental Ethernet extension lacks networking entitlement")

    host_entitlements = read_plist(
        ROOT
        / "Experiments/NetworkingDriverKitProbe/Host/AlfaEthernetProbeHost.entitlements"
    )
    if (
        host_entitlements.get("com.apple.developer.system-extension.install")
        is not True
    ):
        errors.append("Experimental Ethernet host lacks installation entitlement")

    icon_directory = ROOT / "App/Assets.xcassets/AppIcon.appiconset"
    manifest_path = icon_directory / "Contents.json"
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        manifest_files = {
            image["filename"]
            for image in manifest.get("images", [])
            if "filename" in image
        }
        if manifest_files != set(EXPECTED_ICON_FILES):
            errors.append("AppIcon manifest does not contain the required macOS images")
    except (OSError, ValueError, KeyError) as error:
        errors.append(f"AppIcon manifest is invalid: {error}")

    for filename, expected_dimensions in EXPECTED_ICON_FILES.items():
        path = icon_directory / filename
        try:
            if png_dimensions(path) != expected_dimensions:
                errors.append(f"Unexpected AppIcon dimensions: {filename}")
        except (OSError, ValueError) as error:
            errors.append(f"Invalid AppIcon file {filename}: {error}")

    for relative_path, expected_dimensions in EXPECTED_SCREENSHOTS.items():
        try:
            if png_dimensions(ROOT / relative_path) != expected_dimensions:
                errors.append(f"Unexpected screenshot dimensions: {relative_path}")
        except (OSError, ValueError) as error:
            errors.append(f"Invalid screenshot {relative_path}: {error}")

    readme = (ROOT / "README.md").read_text(encoding="utf-8")
    if f"`{EXPECTED_VERSION}` (`{EXPECTED_BUILD}`)" not in readme:
        errors.append("README release candidate does not match the bundle version")
    for relative_path in EXPECTED_SCREENSHOTS:
        if relative_path.as_posix() not in readme:
            errors.append(f"README does not reference screenshot: {relative_path}")

    sensitive_log_checks = {
        Path("App/BluetoothHOGP.swift"): (
            r"requestBytes, privacy: \.public",
            r"Self\.hex\((?:request|response)\), privacy: \.public",
        ),
        Path("App/BluetoothModel.swift"): (
            r"target\.(?:displayName|address), privacy: \.public",
        ),
    }
    for relative_path, patterns in sensitive_log_checks.items():
        source = (ROOT / relative_path).read_text(encoding="utf-8")
        for pattern in patterns:
            if re.search(pattern, source):
                errors.append(f"Sensitive Bluetooth data is public in logs: {relative_path}")

    return errors


def main() -> int:
    errors = verify()
    if errors:
        for error in errors:
            print(f"error: {error}")
        return 1
    print("Public-tree verification passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
