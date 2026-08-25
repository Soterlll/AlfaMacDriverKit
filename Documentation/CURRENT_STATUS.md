# Current technical status

Review date: 2026-08-25

```text
AlfaMacDriver 0.7.0 (126)
AlfaUsbDriver 0.7.0 (126)
AlfaBluetoothDriver 0.7.0 (126)
Target: MediaTek MT7921AU / MT7961 USB adapter
Public distribution signing and notarization: not completed
```

## Current result

The application and both embedded DriverKit extensions build successfully in
the universal unsigned Release configuration. The complete portable test suite
passes from a clean build directory. AddressSanitizer, UndefinedBehaviorSanitizer,
ThreadSanitizer, the Xcode static analyzer, and strict Swift formatting also
complete without findings in the project code.

The local ad-hoc build was exercised on the target adapter. The validated scope
includes:

- DriverKit activation and USB interface ownership.
- Wi-Fi firmware initialization and radio setup.
- Network discovery, WPA2-Personal association, DHCP, and data transfer.
- Disconnect and reconnect behavior.
- Bluetooth firmware initialization and Classic/Low Energy discovery.
- Bluetooth pairing, bonding, and reconnect without repeating pairing.
- Classic HID and HID over GATT mouse and keyboard input.
- Mouse movement, buttons, dragging, scrolling, keyboard repeat, and repeated
  deletion.
- A2DP/SBC audio streaming to a connected headset.

These results apply to the tested adapter and representative peripherals. They
do not imply compatibility with every Bluetooth profile, peripheral, access
point, regulatory domain, or MT7921-based product.

The exact 0.7.0/126 Developer Preview archive was subsequently extracted,
installed, and rebound on 2026-08-25. The active Wi-Fi and Bluetooth DEXT
hashes matched the archive. Automated state confirmed association, DHCP, and
the Alfa interface as the default route; the maintainer confirmed that the
previously validated Bluetooth functionality remained operational. The archive
digest and installation limitations are recorded in
`Documentation/DEVELOPER_PREVIEW.md`.

## Architecture boundary

The Wi-Fi interface is delivered through a USBDriverKit service and an
Ethernet-style NetworkingDriverKit data path. It is not registered as an Apple
AirPort/CoreWLAN interface.

Bluetooth uses a separate USB DriverKit service and an application-owned HCI,
L2CAP, SDP, SMP, HID, HOGP, AVDTP, and A2DP stack. Mouse and keyboard events are
forwarded through macOS accessibility APIs. Audio is captured by the
application and encoded as SBC. The adapter is not registered as the macOS
system Bluetooth controller.

## Safety and privacy

- Firmware and hardware operations remain explicit user actions.
- Firmware parsers, transfer plans, queues, and protocol messages are bounded.
- Wi-Fi credentials and Bluetooth bonding material use Keychain storage.
- Packet captures, firmware binaries, signing assets, build products, and local
  diagnostic records are excluded from the public source tree.
- Bluetooth device names, addresses, and raw ATT payloads are private in
  unified logging.
- Raw frame injection requires explicit authorization and remains restricted by
  the configured country and channel policy.

## Licensing boundary

- Core project files use the root MIT license unless a file declares another
  SPDX license.
- The vendored BlueZ SBC subset is LGPL-2.1-or-later.
- Kismet-coupled files are GPL-2.0-or-later.
- MediaTek firmware uses the separate redistributable firmware license.

See `THIRD_PARTY_NOTICES.md` and
`Documentation/LEGAL_AND_PROVENANCE_AUDIT.md` for the complete publication
record.

## Distribution boundary

The working application is locally ad-hoc signed. It may be shared only as the
clearly labeled Developer Preview described in
`Documentation/DEVELOPER_PREVIEW.md`, with its checksum, matching source, and
isolated-test warning. It is not trusted or Apple-notarized.

An ordinary end-user distribution still requires:

1. Apple-granted DriverKit entitlements and matching provisioning profiles.
2. Developer ID signing with Hardened Runtime and a secure timestamp.
3. Apple notarization and ticket stapling.
4. Gatekeeper and signature verification on a clean Mac.
5. A final hardware regression pass using the exact distributed archive.

Until those gates pass, publish only the source release and the explicitly
labeled Developer Preview. Do not describe the preview as a production or
trusted binary release.
