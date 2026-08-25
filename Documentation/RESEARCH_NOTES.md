# Confirmed research findings

Review date:

```text
2026-07-30
```

Test environment (device-specific details redacted):

```text
Apple silicon test Mac
macOS 26.x
Xcode 26.x
arm64
```

Target adapter:

```text
MediaTek MT7921AU
VID 0x0E8D
PID 0x7961
```

Wireless components present on the system:

```text
IO80211Family 1200.13.1
AppleBCMWLANCore
AppleBCMWLANBusInterfacePCIe
```

Components available in the development SDK:

```text
DriverKit
USBDriverKit
NetworkingDriverKit
IO80211 private linking stub
```

Not publicly available:

```text
Public IO80211 headers
Public third-party Wi-Fi DriverKit family
Documented CoreWLAN driver provider interface
```

Important distinction: operating the adapter through a user-space-facing
monitor/injection path proves that the hardware protocol can be implemented. It
does not prove that the adapter can be registered as a native macOS Wi-Fi
interface without separate investigation of the operating system's private
wireless integration layer.

## Confirmed USB and DMA path

The project implementation was compared with these `mt76` reference files:

```text
drivers/net/wireless/mediatek/mt76/mt7921/usb.c
drivers/net/wireless/mediatek/mt76/mt792x_usb.c
drivers/net/wireless/mediatek/mt76/mt76_connac_mcu.c
drivers/net/wireless/mediatek/mt76/mt76_connac.h
drivers/net/wireless/mediatek/mt76/mt76_connac2_mac.h
```

Confirmed values:

```text
MCU command OUT:        0x08
Firmware scatter OUT:   0x04
MCU response IN:        0x84
Packet data IN:         0x85
TXD packet format:      MT_TX_TYPE_CMD = 2
MCU sequence:           1..15, skipping zero
```

Before firmware loading, the reference path configures WFDMA and UDMA, then
enables RX-event routing to endpoint 4 through
`MT_WFDMA_HOST_CONFIG_USB_RXEVT_EP4_EN`. The project firmware loader must not be
called before that operation is represented and its ordering is covered by a
mock-register test.

The normal-register sequence is represented by `Mt7921DmaInitializer` and is
tested without hardware. A separate transport was added for the later UHW
operation instead of routing it through `Mt7921RegisterTransport`.

Confirmed UHW transport values:

```text
Read request:        0x01
Read request type:   0xDE = USB_DIR_IN | USB_TYPE_VENDOR | 0x1E
Write request:       0x02
Write request type:  0x5E = USB_DIR_OUT | USB_TYPE_VENDOR | 0x1E
Allowed register:    0x74011890
Cleared bits:        9:4 and 22:20
```

`Mt7921UsbDmaConfigurator` composes the components in reference order in a
testable layer. In the historical state recorded here it was not called by
`Start`. A DMA failure stops progression and prevents retry in the same object.
A UHW failure after successful DMA preserves the DMA-complete state and allows
only the endpoint step to be retried.

The `RX_DMA_BUSY` wait uses `IODelay(10)` between register reads. This
10-microsecond polling delay is separate from USB request retry backoff.

## WFSYS recovery path

`Mt7921WfsysResetController` models the following MT7921 order independently of
runtime activation:

```text
Clear endpoint reset options
Set bit 0 at 0x70002600
Wait 10 microseconds
Clear bit 0 at 0x70002600
Write 0 to 0x74000A24
Poll bit 22 at 0x74000A20
```

The wait is bounded to two reads with 100 ms between them. The UHW transport
rejects every address except the four registers used by endpoint configuration
and WFSYS recovery.

Recovery is represented by an explicit state machine:

```text
idle -> dmaConfigured -> complete
  |            |
  +------------+-> recoveryRequired -> recover() -> idle
                                      |
                                      +-> failed
```

Initialization failure does not invoke reset automatically. The caller must
invoke `recover()` explicitly. A recovery failure prevents another attempt in
the same object.

UHW permissions were audited per operation:

```text
0x74011890  read/write  endpoint reset options
0x70002600  read/write  WFSYS reset control
0x74000A20  read only   WFSYS status
0x74000A24  write only  WFSYS status select
```

The reset path saves the original control value before assertion. Any failure
after assertion triggers an attempt to deassert using the original value. A
failure of that cleanup attempt is reported as unrecoverable.

`Mt7921HardwareDiagnostics` performs exactly six normal-register reads into a
temporary report and copies the report to the caller only after all reads
succeed.

The USB PID must not be equated with the chip-ID register value. The official
Linux driver registers USB device `0x7961`, then reads `MT_HW_CHIPID` and
`MT_HW_REV` separately to derive the ASIC revision. Diagnostic validation
therefore accepts chip-ID forms `0x7921` and `0x7961`, consistent with the
`Mt7921AuDriver::start()` gate.

`Mt7921HardwareReportAssessor` classifies the report without performing I/O. It
uses these bits:

```text
WFDMA global bit 0:   TX enable
WFDMA global bit 1:   TX busy
WFDMA global bit 2:   RX enable
WFDMA global bit 3:   RX busy
Host config bit 6:    RX event endpoint 4 route
UDMA config bit 22:   RX enable
UDMA config bit 23:   TX enable
Dummy control bit 1:  reinitialization requested
```

The resulting states are:

```text
invalid               identity or register validation failed
active                a busy bit is set
configured            all required enablement signals are present
partiallyConfigured   partial enablement or reinitialization requested
quiescent             no enablement signals are present
```

A real hardware snapshot showed the adapter booting with
`UDMA_WLCFG_0 = 0x00E40000`: UDMA RX/TX and RX aggregation enabled, while WFDMA
enable/busy, event routing, and reinitialization signals remained clear. This
matches the entry state of the reference `mt792xu_dma_init()` path.
`safeForDmaConfiguration` therefore accepts both a fully quiescent state and
that precisely defined bootstrap state. The gate stays closed for WFDMA
enable/busy, event routing, or a reinitialization request.
`Mt7921DeviceInitializer` collects a fresh live snapshot and enforces the gate
before its first hardware write.

Later hardware work confirmed that a post-initialization diagnostic snapshot is
expected to classify as `configured`, with values such as:

```text
dma_global_configuration: 0x1030BA75
dma_host_configuration:   0x00007D40
udma_wireless_configuration: 0x00F40000
```

That configured state is not eligible for a fresh DMA initialization. A DEXT
upgrade with firmware still running uses the separate `firmware-adopt` contract.

## Diagnostic contract between extension and application

`Mt7921DiagnosticWireSnapshot` has an explicit version and size, six registers,
a numeric state, numeric flags, and 24 zeroed reserved bytes. Its total size is
64 bytes. It contains no operation or selector that allows the application to
choose a register and represents no write operation.

The diagnostic `IOUserClient` channel requires one selector, zero scalar inputs,
zero structure input, zero scalar output, and exactly 64 bytes of structure
output. Access entitlement was added only after these boundaries and lifecycle
rules were tested.

`Mt7921DiagnosticRequestHandler` implements the validation independently of
DriverKit. A rejected request never invokes `DiagnosticSnapshotProvider`, and a
provider failure does not modify caller output. The `ExternalMethod` adapter
must invoke this handler directly and reject descriptors or output forms other
than the small synchronous structure.

## Endpoint semantic contract added in v30

The v30 review found that `AlfaUsbDriver.cpp` and
`DriverKitMcuResponseSource.cpp` already used the reference meanings, while
local names in `DriverKitRxEngine.cpp` were reversed. Because both inputs fed a
shared packet parser, earlier hardware behavior still worked; however, the
reversal was unsafe for future endpoint-specific logic.

Release `0.2.28/30` introduced `DriverKitUsbEndpoints.hpp` as the single source
of truth:

```text
kCommandResponseInEndpoint = 0x84
kPacketDataInEndpoint      = 0x85
```

A contract test now requires the driver, MCU response source, and RX engine to
share that mapping. Hardware verification then proved MCU events through the
command-response path, 100 decoded monitor packets through the data path, and a
fresh acknowledged TX status through endpoint `0x85`.
