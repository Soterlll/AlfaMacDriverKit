# AlfaMacDriver 0.7.0/126 release notes

AlfaMacDriver 0.7.0/126 is the first source release candidate that combines the
hardware-validated Wi-Fi station path with the project's user-space Bluetooth
stack in one application.

## Wi-Fi

- USBDriverKit firmware, radio, scan, monitor, capture, and authorized
  injection paths remain available.
- The NetworkingDriverKit station path completed association, WPA2-Personal
  security, DHCP, and data transfer on the target adapter.
- Bonded queueing, disconnect, reconnect, and extension-replacement paths retain
  bounded state and rollback behavior.

## Bluetooth

- A separate USB DriverKit service owns the adapter's Bluetooth interface.
- Classic and Low Energy discovery, pairing, encryption, and saved bonding data
  are implemented in the application-owned stack.
- Classic HID and HID over GATT support mouse and keyboard input, including
  buttons, dragging, scrolling, key repeat, and repeated deletion.
- A2DP with the BlueZ SBC codec streams captured system audio to a connected
  headset.
- Previously bonded devices can reconnect without repeating the pairing step.
- Raw ATT payloads, device names, and device addresses are private in unified
  logging.

## Packaging and licenses

- The application bundle contains the MIT license, third-party notices, the
  LGPL text for the vendored SBC codec, and the MediaTek firmware license.
- The three pinned MediaTek firmware files remain excluded from Git source
  history and are documented with checksums.
- Kismet-coupled files remain separately licensed as GPL-2.0-or-later.

## Verification

- The complete portable test suite passes from a clean build directory.
- AddressSanitizer, UndefinedBehaviorSanitizer, ThreadSanitizer, strict Swift
  formatting, and the Xcode static analyzer complete without project findings.
- The universal unsigned Release application and both embedded DriverKit
  extensions build successfully for local verification.
- Representative mouse, keyboard, headset, Wi-Fi association, DHCP, data,
  disconnect, and reconnect behavior was exercised on the target adapter.

## Distribution limitation

This is a source release candidate. An optional downloadable Developer Preview
is a locally ad-hoc-signed research artifact for isolated test Macs. It is not
notarized, has no Apple signing team, is expected to be rejected by Gatekeeper
under normal security settings, and must not be presented as a trusted or
production release. See `Documentation/DEVELOPER_PREVIEW.md` before use.

A trusted public application binary remains blocked until it is built with the
required Apple DriverKit entitlements, signed with Developer ID, notarized,
checked by Gatekeeper, and requalified on hardware.

## Developer Preview validation

The exact locally signed 0.7.0/126 Developer Preview archive was extracted,
verified, installed, and rebound on the project test Mac on 2026-08-25. Its
SHA-256 digest is:

```text
712fbed00bdb0c73ed3e03e1182087e5c3a471bb6a5354dc7a0b54df563dec7e
```

The active Wi-Fi and Bluetooth DEXT CDHashes matched the application archive.
Automated runtime state confirmed Wi-Fi association, DHCP, and default-route
selection through the Alfa interface. The maintainer confirmed that the
previously validated Bluetooth functionality remained operational. Private
network and peripheral identifiers are intentionally omitted.
