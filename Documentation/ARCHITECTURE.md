# Current architecture

The current source provides a logical monitor-tool interface, a gated
Ethernet-style network provider, and an application-owned Bluetooth stack. It
does not provide an AirPort/CoreWLAN Wi-Fi interface or register the adapter as
the macOS system Bluetooth controller:

```text
USB interface 3
    |
    v
AlfaUsbDriver Driver Extension
    |
    +---- firmware and MCU graph
    +---- radio controller
    +---- dual-endpoint RX engine
    +---- raw TX data sink
    +---- read-only station capability control
    +---- station firmware, security, and data-plane graph
    +---- inactive-until-secure NetworkingDriverKit enX provider
    |
    v
AlfaDiagnosticUserClient
    |
    v
Signed AlfaMacDriver executable
    |
    +---- SwiftUI network and Bluetooth pages
    +---- DriverKit extension lifecycle controls
    +---- read-only development diagnostics
    +---- managed Wi-Fi and Bluetooth connection state
    |
    v
CLI mode, logical wlan1, and external adapters
```

Bluetooth uses a separate USB interface and DEXT:

```text
USB interface 0
    |
    v
AlfaBluetoothDriver Driver Extension
    |
    +---- firmware staging and controller initialization
    +---- bounded HCI command and event transport
    +---- bounded ACL input and output transport
    |
    v
AlfaMacDriver application
    |
    +---- discovery and saved bonding state
    +---- Classic and Low Energy pairing
    +---- Classic HID and HID over GATT
    +---- AVDTP and A2DP/SBC audio
```

## Extension lifecycle

`Start` performs the following sequence:

1. Open USB interface 3.
2. Validate every required endpoint.
3. Read the chip identifier and hardware revision.
4. Create the asynchronous receive engine.
5. Allocate four receive slots on command-response endpoint `0x84`.
6. Allocate four receive slots on packet-data endpoint `0x85`.
7. Create the firmware, radio, capture, injection, and station graphs.
8. Create the NetworkingDriverKit packet pool and four bounded queues.
9. Register the Ethernet-style interface with inactive link state.
10. Create the read-only diagnostic path.
11. Wait for a request from a signed user process; firmware is not loaded
   automatically.

`Stop` begins the diagnostic and station-control shutdown gates, cancels
outstanding work before releasing pipes and memory, destroys the graphs in
reverse construction order, and then closes the USB interface. Extending the
same common request-lifetime discipline to every user-client operation remains
a separate lifecycle-hardening task.

## Firmware path

```text
FirmwareClient
    |
    v
Mt7921FirmwareControl
    |
    v
Mt7921FirmwareStagingService
    |
    v
Mt7921DeviceInitializer
    |
    +---- DMA and WFSYS configuration
    +---- MCU power control
    +---- ROM patch loader
    +---- WM RAM loader
```

No firmware byte reaches the hardware until the complete file has been parsed
and every region, size, overlap, and transfer boundary has been validated.

A DEXT upgrade can leave firmware running while the new extension's in-memory
state is empty. The explicit `firmware-adopt` operation accepts that state only
when the chip identity is valid, N9 is ready, DMA is configured, and a real MCU
capability response is received.

## Receive path

```text
0x84 MCU responses ----+
                       |
                       v
                Mt7921MonitorPipeline
                       ^
                       |
0x85 frames/status ----+
```

The shared parser classifies each packet as one of:

```text
MCU event
802.11 frame
TX status
auxiliary packet
```

MCU events are delivered to the command queue. Frames are converted to
Radiotap and inserted into the bounded capture queue and passive-scan database.
TX status is stored by `Packet ID` together with a global sequence number so a
stale result cannot satisfy a later submission.

USB completion timestamps are carried through capture wire format v2 and
converted to Unix microseconds for PCAPNG and PCAP output. The decoder remains
backward-compatible with capture wire format v1.

Receive slots use bounded resubmission retries: up to three attempts with short
backoff delays. Cancellation and disconnection stop retries immediately.

## Injection path

```text
Raw 802.11 frame
    |
    v
Strict option validation
    |
    v
Channel and monitor authorization
    |
    v
MT7921 TXWI encoder
    |
    v
0x04..0x07 AC queue
    |
    v
Per-PID TX status from 0x85
```

User space cannot select arbitrary USB endpoints or hardware registers. It can
invoke only the operations defined by the versioned ABI. Injection additionally
requires an explicit authorization flag, monitor mode, a matching current
channel, and inclusion of that channel in the initialization-time injection
allowlist.

## User space and tool layer

The signed application carries the DriverKit user-client access entitlement.
The same executable operates in two modes:

```text
No recognized command  -> SwiftUI network scanner and extension manager
Recognized CLI command -> alfa-wlan command mode
```

`--help` and `-h` are recognized CLI aliases and do not open the graphical
application.

Wireshark, Kismet, and Scapy integrations invoke this executable directly or
through:

```text
ALFA_WLAN_BIN
```

The scan command takes a baseline snapshot before dwelling and reports only
freshly observed entries that match the requested channels. It does not return
stale cumulative scan records from an earlier invocation.

The graphical scanner uses the same versioned user-client operations. It does
not perform hardware I/O at launch. A user-initiated refresh preserves the
initial radio state, scans only channels in the driver-configured allowlist,
restores the original channel, and relinquishes monitor mode only if the
scanner acquired it.

Presentation models are independent of the DriverKit transport. This boundary
keeps SSID decoding, security labels, sorting, filtering, and summaries
testable without a physical adapter.

## Station-foundation boundary

Selector `28` exposes a read-only, fixed-size station-capability snapshot:

```text
Mt7921StationControl
    |
    v
Mt7921StationCapabilitySnapshot v1 (40 bytes)
    |
    v
AlfaDiagnosticUserClient
    |
    +---- StationClient
    +---- station-capabilities CLI command
```

The capability masks distinguish implemented monitor/scanner behavior from
planned active scan, station management, WPA2, CCMP, Ethernet data plane, and
native-interface work. Managed-connection readiness remains false.

Portable management-frame code builds Probe Request, open-authentication, and
association requests plus outbound disassociation and deauthentication frames.
It parses authentication, association, reassociation, deauthentication, and
disassociation responses. It validates addresses, subtypes, fragments, status
codes, Association IDs, information elements, and the supported WPA2-Personal
CCMP RSN profile.

A portable state machine owns the management sequence:

```text
idle
  |
  +---- optional probing ---- bounded retry
  |
  v
authenticating ------------ bounded retry
  |
  v
associating --------------- bounded retry
  |
  v
associated
  |
  +---- explicit disconnect ---- bounded retry ---- idle
  +---- remote disconnect ------------------------- recovery required
  +---- beacon loss ------------------------------- recovery required
```

Malformed matching responses are rejected without advancing state. Access-point
status failures enter a terminal failed state. Cancellation returns to idle,
and there is no automatic unbounded reconnect. The associated phase maps to
`performingWPA2Handshake`; the internal security coordinator may advance only
after validated EAPOL processing and successful firmware key installation.

The next portable boundary wraps this sequence:

```text
Station start request v1 (maximum 598 bytes)
    |
    v
Strict target and WPA2-Personal CCMP validation
    |
    v
StationManagementSession
    |
    +---- cancellation and shutdown ownership
    +---- bounded timeout and transmit counters
    +---- transport-failure transition
    |
    v
StationManagementFrameTransmitter (abstract)
```

The matching status response is a fixed 64-byte value with explicit state,
phase, outcome, failure, frame kind, addresses, channel, counters, and reserved
zero bytes. Passwords, PMKs, PTKs, GTKs, and other key material are not part of
either message. The integration owner must serialize all session calls.

Phase 2B connects the internal transport boundary:

```text
StationManagementRuntime
    |
    v
Mt7921StationManagementTransmitter
    |
    +---- strict frame-kind and 2.4 GHz checks
    +---- 1 Mbps CCK management TXWI
    +---- current and regulatory channel enforcement
    |
    v
DriverKitDataPacketSink -> USB AC_BE endpoint

MT7921 RX frame
    |
    +---- valid FCS and relevant management subtype
    |
    v
bounded 32-frame station queue
    |
    v
dedicated serial StationManagementQueue
    |
    v
channel/BSSID filter -> StationManagementRuntime
```

The RX completion queue only copies eligible frames and schedules the station
queue. It never performs a synchronous station transmission. Runtime calls use
a non-blocking operation gate; competing RX work is counted and dropped rather
than spinning on the DriverKit queue. Shutdown closes the runtime gate and
cancels the station queue before freeing its receiver.

The runtime is instantiated in the USB DEXT but is not exposed through the user
client. No operation starts automatically, so the connected transport cannot
transmit in the current release.

Phase 2C adds portable coordination boundaries:

```text
StationFirmwareCoordinator
    |
    +---- prepare BSS
    +---- prepare broadcast and AP peers
    +---- activate Association ID
    +---- reverse-order bounded cleanup
    |
    v
Mt7921StationFirmwareBackend
    |
    +---- unified BSS update
    +---- STA_REC with nested WTBL
    +---- association activation
    +---- key add/delete and secure-port state

StationPhaseTimer
    |
    +---- phase-specific bounded deadline
    +---- operation sequence and generation token
    +---- cancellation and shutdown

TXWI submit
    |
    +---- Packet ID
    +---- pre-submit per-PID status sequence
    |
    v
fresh matching TX status -> StationManagementRuntime
```

The firmware coordinator keeps successful steps as explicit owned resources.
Cleanup always runs in reverse order and preserves any remaining ownership as
`recoveryRequired`, allowing a later cleanup attempt. The timer uses monotonic
milliseconds and a DriverKit dispatch source carries the generation token, so
an old callback cannot time out a newer phase.

The transmitter snapshots the existing per-PID status sequence before USB
submission. A tracked completion must match the Packet ID and have a strictly
newer sequence. The RX engine coalesces status notifications and schedules them
on the same serial station queue; the USB completion queue never retries or
transmits synchronously. Failed fresh completions enter the existing bounded
retry path. An exact AP response remains valid protocol evidence and can
advance the management state even when its asynchronous TX status is still
pending.

The firmware backend now emits verified unified BSS updates and STA_REC updates
with nested WTBL and capability TLVs, using layouts pinned to the recorded
official Linux source revision. The orchestrator owns prepare, association
activation, and reverse cleanup. A DriverKit monotonic timer carries the
generation token, so stale callbacks cannot affect a newer operation. Hardware
qualification remains a separate gate.

The protected path is split at a deliberate cryptographic boundary:

```text
Swift host
    |
    +---- Keychain password retrieval
    +---- CommonCrypto PBKDF2 and AES primitive
    +---- CryptoKit HMAC-SHA1
    +---- strict EAPOL replay/MIC/key-data validation
    |
    v
transient PTK/GTK installation
    |
    v
MT7921 firmware CCMP offload
    |
    v
Mt7921StationDataPath
    |
    +---- Ethernet II <-> LLC/SNAP <-> infrastructure 802.11
    +---- peer WCID, QoS TID, sequence, address, and protection checks
```

Passwords never enter the DEXT. Transient key commands are zeroized after
submission. Before the secure-port transition, the data path accepts only
EAPOL. Normal system packets and active link reporting remain blocked.

## Native-interface boundary

The project currently does not claim:

```text
hardware-qualified enX link and IP traffic
CoreWLAN or AirPort provider
hardware-qualified association and EAPOL exchange
managed Wi-Fi internet connectivity
Access-point mode
```

The main USB DEXT implements this source boundary:

```text
AlfaUsbDriver : IOUserNetworkEthernet
    |
    +---- IOUserNetworkEthernet provider
    +---- mapped packet-buffer pool
    +---- bounded TX submission and completion queues
    +---- bounded RX submission and completion queues
    +---- serialized TX data-available callback
    +---- Ethernet -> 802.11 -> MT7921 USB TX
    +---- MT7921 USB RX -> 802.11 -> Ethernet
    +---- inactive-until-secure link state
    |
    v
macOS enX and system TCP/IP stack
```

The main target builds universally for DriverKit `arm64` and `x86_64`. The
independent `AlfaEthernetProbe` remains as a lifecycle and queue experiment.
The new main DEXT was not installed or activated during the source pass, and
its protected link gate cannot open because public station transaction
selectors remain disabled. Runtime `enX`, DHCP, encrypted bidirectional
traffic, disconnect, detach, sleep, and wake are controlled acceptance tests.
See `STATION_MODE_PLAN.md` for the exact release boundary.

---

# Original historical design

## Goal

Create a driver that makes the Alfa adapter appear as an operating-system-managed
wireless interface independently of a particular user-space tool.

## Layers

```text
USB transport
    ↓
MT7921AU firmware and MCU protocol
    ↓
802.11 radio operations
    ↓
macOS Wi-Fi integration
    ↓
BSD network interface and CoreWLAN
```

### USB layer

Responsible for matching the adapter identity, opening interfaces, and managing
endpoints plus synchronous and asynchronous requests.

### Chip layer

Responsible for firmware loading, calibration access, radio initialization, and
transmit/receive channel management.

It also contains an isolated read-only diagnostic path:

```text
RegisterTransport
    ↓
Mt7921HardwareDiagnostics
    ↓
Mt7921HardwareReportAssessor
    ↓
Mt7921DiagnosticService snapshot
    ↓
Mt7921DiagnosticWireSnapshot v1 (64 bytes)
    ↓
Mt7921DiagnosticRequestHandler (selector 0 only)
    ↓
AlfaDiagnosticUserClient (type 0, selector 0)
    ↓
DiagnosticSnapshotDecoder (Swift, strict v1 validation)
    ↓
DiagnosticClient / IOKitDiagnosticTransport (not UI-enabled)
    ↓
DiagnosticSnapshotPresenter / disabled diagnostics panel
```

The diagnostic panel is controlled by the compile-time
`DIAGNOSTICS_UI_ENABLED` gate. The default is `false`; enabling it does not
implicitly add an application entitlement.

The path publishes a complete snapshot only after all six register reads
succeed. The application has no direct access to `RegisterTransport`, and the
diagnostic service is not called automatically from `Start`.

The wire contract has a fixed numeric representation and contains no pointers
or types with unstable binary layout. Reserved fields must be zero. The
extension exposes only a narrow `IOUserClient` channel.

The request handler is independent of DriverKit. It validates the request shape
before reading hardware and publishes output only after collection and encoding
succeed. The DriverKit adapter converts `IOUserClientMethodArguments` into that
request without duplicating the security policy.

`DiagnosticGraph` keeps its long-lived layers in extension ivars in this order:

```text
DriverKitUsbControlTransfer
    ↓
Mt7921RegisterTransport
    ↓
Mt7921DiagnosticRuntime
```

The objects are constructed without I/O and destroyed in reverse order before
closing `IOUSBHostInterface`. During shutdown, the runtime rejects new requests
and the driver waits for active diagnostic requests to complete before deleting
the graph.

### Wireless-protocol layer

Responsible for scanning, association, authentication, connection states,
power, sleep, and wake behavior.

### System layer

Responsible for presenting an interface understood by macOS and its network
configuration services. This is the most difficult layer because it depends on
system integration interfaces that are not available as a stable public
third-party Wi-Fi API.

## Design principle

The chip layer must not depend on details of the operating-system interface.
That separation permits standalone chip testing and future support for
additional chip families.

The lightweight chip-probe component is located at:

```text
Driver/Include/Mt7921AuDriver.hpp
```

Runtime channel control and authorized transmission use the dedicated radio
controller and injection service rather than an unused generic driver interface.
