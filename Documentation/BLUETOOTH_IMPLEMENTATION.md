# MT7921AU Bluetooth implementation

## Hardware layout

The ALFA AWUS036AXML exposes one USB composite device with four independent
interfaces:

- Interface 0: `BT_ACL_If`, class `0xe0`, subclass `0x01`, protocol `0x01`,
  three endpoints.
- Interface 1: `BT_SCO_If`, class `0xe0`, subclass `0x01`, protocol `0x01`,
  two endpoints.
- Interface 2: `BT_ISO_If`, class `0xe0`, subclass `0x01`, protocol `0x01`,
  two endpoints.
- Interface 3: `WiFi_If`, vendor-specific class, owned by `AlfaUsbDriver`.

Bluetooth must use a separate driver service matched only to interface 0. The
interface validator rejects interfaces 1, 2, and 3 and requires exactly one
interrupt IN endpoint, one bulk IN endpoint, and one bulk OUT endpoint.

## Implemented core

The repository now contains hardware-independent, sanitizer-tested components
for:

- HCI command encoding and command event parsing.
- MediaTek WMT command and event encoding.
- MT7961 Bluetooth firmware parsing with bounds and overlap validation.
- Firmware metadata creation and 250-byte download chunk planning.
- Firmware download state management, including progress retry limits.
- MT7921 register and UHW USB control requests.
- MT7921 identity validation, firmware loading, endpoint reset configuration,
  and Bluetooth function enable sequencing.
- A DriverKit USB control bridge that compiles for both `arm64` and `x86_64`.
- An isolated `AlfaBluetoothDriver` target matched only to USB interface 0.
- An isolated `AlfaBluetoothProbeHost` application with manual activation,
  firmware initialization, HCI validation, and LE discovery controls.
- A dedicated Bluetooth page in the main application with a live nearby-device
  list, selection, signal strength, name, address, and connectability state.
- A bounded HCI event FIFO and controller-wide interrupt-endpoint owner so
  synchronous commands do not discard unrelated events.
- Explicit `Set Event Mask` and `LE Set Event Mask` initialization before
  controller identity queries.
- Application-owned Classic and Low Energy connection, pairing, bonding, HID,
  HOGP, AVDTP, and A2DP/SBC paths.

The current MT7961 firmware is checksum-verified and bundled in both the main
application and the isolated validation host:

```text
file: BT_RAM_CODE_MT7961_1_2_hdr.bin
size: 533870 bytes
sha256: 7a440a0f7404c73a2f03d8cc0475ac9f7fdc931b494dce37705e7d578153dbae
downloadable sections: 2
download bytes: 533376
download chunks: 2134
```

The Bluetooth personality remains a separate DEXT matched only to USB interface
0, but it is now embedded in the main application alongside the Wi-Fi DEXT. Its
`Start` path validates the endpoint layout and identity without loading
firmware. Firmware initialization remains an explicit user-client operation.

Physical MT7921AU validation completed successfully. Firmware initialization,
HCI setup, discovery, Classic and Low Energy connection paths, pairing,
bonding, reconnect, mouse, keyboard, and A2DP/SBC audio were exercised on the
real adapter without recording device-specific addresses in this public
document. A separate selector aborts pending event reads when discovery stops,
preventing an idle scan from trapping its worker task.

## macOS integration boundary

USBDriverKit can provide transport access to interface 0, but Apple's public
DriverKit documentation explicitly excludes USB devices that communicate over
Bluetooth or Wi-Fi. A DriverKit service alone therefore cannot be assumed to
register this controller as macOS system Bluetooth.

Two integration paths remain:

1. A user-space HCI stack over the separate USB transport. This is testable and
   does not require private Bluetooth controller APIs, but it does not provide
   native system-wide Bluetooth integration.
2. Native macOS Bluetooth controller integration. This requires a separate
   feasibility gate for legacy kernel or non-public controller APIs, signing
   entitlements, and Apple Silicon Reduced Security. It must not be promised or
   enabled until those requirements are proven.

References:

- Apple DriverKit USB limitation:
  <https://developer.apple.com/documentation/DriverKit/creating-a-driver-using-the-driverkit-sdk>
- Apple kernel extension security requirements:
  <https://support.apple.com/guide/security/kernel-extensions-in-macos-sec8e454101b/web>
- Linux MediaTek Bluetooth reference implementation:
  <https://github.com/torvalds/linux/blob/master/drivers/bluetooth/btmtk.c>

## Current limits

1. The project does not register the adapter as the macOS system Bluetooth
   controller.
2. SCO and ISO transport are not implemented; headset output uses the
   application-owned A2DP path.
3. Compatibility is limited to implemented Classic HID, HOGP, and A2DP/SBC
   behavior and must be tested per peripheral.
4. Native system-wide integration remains outside the product claim unless a
   supported public macOS controller API becomes available.
