# Initial hardware preflight report

This read-only preflight was performed on:

```text
2026-07-31
macOS 26.x
Architecture arm64
Device-specific build details redacted
```

This document is a historical record of the state before the later v18-v30
hardware work. See `CURRENT_STATUS.md` for the current result.

## Adapter

The operating system detected a matching device:

```text
USB product: Wireless_Device
Vendor: MediaTek Inc.
idVendor: 3725 / 0x0E8D
idProduct: 31073 / 0x7961
USB speed: 5 Gbit/s
Configuration: 1
```

Physical Wi-Fi interface:

```text
Name: WiFi_If
Interface number: 3
Class: 255
Subclass: 255
Protocol: 255
Endpoints: 9
IODEXTMatchCount: 1
```

These values matched the extension's IOKit personality.

## Signing and extension state

An older application was present at:

```text
/Applications/AlfaMacDriver.app
```

Its application and extension signatures were:

```text
Signature: adhoc
TeamIdentifier: not set
Package signature: invalid
```

At the first inspection, extension state was:

```text
enabled: no
active: no
teamID: -
state: activated waiting for user
```

Later, the user approved the older extension in System Settings. Its state became:

```text
enabled: yes
active: yes
teamID: -
state: activated enabled
```

This development session did not issue that activation request. The older
application and extension remained ad-hoc-signed and differed from the then
current source build. AMFI logged:

```text
The file is adhoc signed but contains restricted entitlements
```

No valid signing identity was present in Keychain:

```text
0 valid identities found
```

A signed build confirmed that provisioning profiles were missing for both the
application and DriverKit extension. The existing application was therefore not
replaced during the initial inspection.

## Hardware evidence from the old build

System logs showed that the old extension opened `WiFi_If@3` and read identity
and descriptors successfully:

```text
chip: 0x00007961
revision: 0x00008a10
endpoints: 9
Start(WiFi_If) succeeded
```

It reported the required endpoints:

```text
0x04 0x05 0x06 0x07
0x08 0x09
0x84 0x85
0x86 interrupt endpoint
```

At this stage, that evidence established only chip identity and the USB endpoint
map. The old build explicitly logged:

```text
firmware packet I/O remains disabled
```

Its service object also remained `!registered` in IORegistry, and the current
diagnostic command returned:

```text
serviceNotFound
```

This exposed missing `SetName` and `RegisterService` calls at the end of
`Start`. The source was corrected, and a contract test was added to prove that
the service name matches both Swift clients and that registration occurs only
after internal initialization. The corrected build had not yet been installed
at that point.

## Firmware

Two official binaries from the following release were downloaded temporarily to
`/tmp`:

```text
linux-firmware 20260622
```

They were parsed and a complete download plan was generated without opening the
extension or sending data to the adapter. Details and checksums are in:

```text
Documentation/FIRMWARE.md
```

## Actions that had not occurred during the initial preflight

```text
No current application replacement
No current extension installation or activation
No USB user-client connection
No firmware transfer
No radio initialization
No monitor capture
No frame injection
```

Initial conclusion: hardware identity, USB interface, and endpoints were proven
by the old build. Exercising `IOUserClient` and the rest of the path required a
build of the current source with acceptable DriverKit signing, successful bundle
verification, and replacement of the old application.

## Later local-test update

After the first preflight, an explicit verifier path for local ad-hoc signing was
added without weakening the official distribution verifier. The following
release was installed:

```text
AlfaMacDriver 0.2.1 (3)
AlfaUsbDriver 0.2.1 (3)
Signature mode: local-ad-hoc
Extension state: activated enabled
```

After reconnecting the adapter, the driver service became:

```text
registered, matched, active
UsbExclusiveOwner: AlfaUsbDriver
```

For the first time, the installed application's `IOUserClient` path and real
register reads succeeded:

```json
{
  "chip_identifier": "0x00007961",
  "hardware_revision": "0x00008A10",
  "dma_dummy_control": "0xFFFF0000",
  "dma_global_configuration": "0x1010B870",
  "dma_host_configuration": "0x00007D00",
  "udma_wireless_configuration": "0x00E40000",
  "readiness": "partially configured",
  "requires_attention": false,
  "safe_for_dma_configuration": false
}
```

The bits were compared with the reference `mt792xu_dma_init()` path. `WFDMA
TX/RX enable`, busy bits, event routing, and the reinitialization request were
clear, while `UDMA RX/TX` was enabled by default. Assessment logic was changed
to allow only that narrowly defined bootstrap state while continuing to reject
active or reinitialized states. The same live guard was added inside
`Mt7921DeviceInitializer` before its first write.

The corrected release was built and installed:

```text
AlfaMacDriver 0.2.2 (4)
AlfaUsbDriver 0.2.2 (4)
Extension state: activated enabled
```

At the final check recorded in this historical report, the USB interface still
carried the `0.2.1/3` driver instance until the adapter was reconnected. No
firmware load, radio initialization, or wireless transmission had occurred by
that point.

Later releases completed those operations and substantially extended hardware
validation. The authoritative current record is:

```text
Documentation/CURRENT_STATUS.md
```
