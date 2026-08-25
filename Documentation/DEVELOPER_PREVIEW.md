# Developer Preview installation

AlfaMacDriver 0.7.0/126 may be provided as a locally ad-hoc-signed Developer
Preview for driver developers, researchers, and authorized laboratory testing.
It is not an Apple-notarized release and is not suitable for a primary or
production Mac.

> [!CAUTION]
> The preview requires reduced macOS security settings, temporarily disabled
> System Integrity Protection, and system-extension developer mode. These
> changes materially weaken macOS security. Do not continue unless the test Mac
> is isolated, backed up, and contains no sensitive data or accounts.

## Scope and limitations

- Target hardware: MediaTek MT7921AU / MT7961 USB, VID `0x0E8D`, PID `0x7961`.
- The archive is locally ad-hoc signed and is expected to be rejected by
  Gatekeeper under normal macOS security settings.
- The app and DriverKit extensions have no Apple signing team or provisioning
  profiles.
- Compatibility is limited to the documented test environment and is not
  promised for other adapters, peripherals, or macOS releases.
- The preview is independent and is not endorsed, notarized, or qualified by
  Apple, ALFA, MediaTek, the Bluetooth SIG, or the Wi-Fi Alliance.

The absence of a purchase price does not remove license, qualification,
trademark, radio-regulatory, privacy, or authorization obligations. The
maintainer must review those obligations for the exact distribution scenario.

## Verify the download

Download both the application archive and its adjacent checksum file. From the
download directory, run:

```bash
shasum -a 256 -c AlfaMacDriver-0.7.0-126-developer-preview.zip.sha256
```

Do not open the archive if the checksum fails.

The validated 0.7.0/126 Developer Preview archive has this SHA-256 digest:

```text
712fbed00bdb0c73ed3e03e1182087e5c3a471bb6a5354dc7a0b54df563dec7e
```

## Prepare an isolated test Mac

Follow the complete security preparation in the project README before
extracting or installing the app. In summary, the dedicated test Mac requires:

1. A current backup and no sensitive local data.
2. Reduced Security selected in macOS Recovery.
3. System Integrity Protection disabled temporarily.
4. System-extension developer mode enabled after restarting macOS.

The relevant command is:

```bash
sudo systemextensionsctl developer on
```

## Extract and inspect

Extract the archive without launching the application. In Terminal, enter the
directory containing the extracted app and inspect its signatures:

```bash
codesign --verify --deep --strict --verbose=2 AlfaMacDriver.app
codesign -dvvv AlfaMacDriver.app
```

An ad-hoc preview reports `Signature=adhoc` and has no TeamIdentifier. This is
expected for this preview and is not equivalent to Apple trust or notarization.

Because the archive is not notarized, macOS may quarantine it after download.
Do not bypass that protection on a primary Mac. On the isolated test Mac only,
remove quarantine from the verified application:

```bash
xattr -dr com.apple.quarantine AlfaMacDriver.app
```

## Install and activate

Preserve an existing working installation before copying the preview:

```bash
sudo mv /Applications/AlfaMacDriver.app \
  /Applications/AlfaMacDriver.previous.app
sudo ditto AlfaMacDriver.app /Applications/AlfaMacDriver.app
```

If no earlier application exists, omit the first command. Launch the copied
application from `/Applications`, request system-extension installation, and
approve the request in System Settings when macOS asks. Reconnect the USB
adapter only when the application directs you to do so.

The preview may still fail on a machine whose security, operating-system,
hardware, or system-extension state differs from the validated environment.

## Restore security after testing

Disable developer mode:

```bash
sudo systemextensionsctl developer off
```

Then restart into macOS Recovery, re-enable System Integrity Protection, and
restore Full Security. After restarting, verify:

```bash
csrutil status
```

Do not leave a general-purpose Mac in the reduced-security test configuration.

## License material

The application bundle includes the project MIT license, third-party notices,
the LGPL-2.1-or-later text for the SBC codec, and the separate MediaTek firmware
license. The matching source tree contains the application source, the exact
vendored SBC source, and build instructions needed for modification and
relinking. Kismet integration binaries are not part of the application archive.

See `THIRD_PARTY_NOTICES.md` and
`Documentation/LEGAL_AND_PROVENANCE_AUDIT.md` before redistribution.

## Validated artifact record

The exact archive identified above was extracted, verified, installed, and
rebound on the project test Mac on 2026-08-25. The active Wi-Fi and Bluetooth
DriverKit CDHashes matched the extracted application:

```text
Wi-Fi DEXT: d7b1fce4f3bb71e5be22213aa01538fb3984fa66
Bluetooth DEXT: ac780a2eb864b462c2a23d0b72015c9149c7d076
```

Automated runtime state confirmed Wi-Fi association, DHCP, and the Alfa
interface as the default route. The maintainer confirmed that the previously
validated Bluetooth functionality remained operational. No SSID, BSSID, local
address, controller address, or peripheral identity is retained in this public
record.
