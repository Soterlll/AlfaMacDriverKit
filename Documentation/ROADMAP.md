# Current development roadmap

## Native scanner application

- Present fresh passive-scan results in a native macOS interface.
- Decode hidden and non-UTF-8 SSIDs safely.
- Show security, channel, band, RSSI, and observation metadata.
- Support search, band filtering, summaries, and detail inspection.
- Preserve the initial channel and monitor ownership across refresh.
- Perform no hardware action automatically at application launch.

Status: software and hardware validation complete in release `0.7.0/126`.

## Station mode and native interface

The connection phase is intentionally separate from monitor and injection
work. Its architecture, minimum viable scope, security boundaries, and
acceptance gates are defined in `STATION_MODE_PLAN.md`.

Status in source release `0.7.0/126`:

- Phase 0 software contract is complete: selector `28`, shared state values,
  capability masks, strict decoding, and shutdown ownership are tested.
- Phase 1 is integrated into the main USB DEXT. The universal target creates
  four bounded NetworkingDriverKit queues and an inactive-until-secure
  Ethernet-style interface. The independent probe remains for lifecycle tests.
- Phase 2 portable management-frame builders, parsers, outbound disconnect
  frames, and a bounded management state machine are complete in software. The
  state machine covers optional probing, authentication, association, retry
  limits, cancellation, remote disconnect, beacon loss, and explicit
  disconnect. A versioned, bounded station start/status wire contract and a
  portable session now own strict target validation, transmission abstraction,
  operation counters, timeouts, cancellation, and shutdown. An internal runtime
  is instantiated in the USB DEXT with TXWI management-frame encoding and a
  bounded, independently dispatched RX handoff. It has no automatic start
  path. The exact MT7921 BSS/STA/WTBL backend, rollback-safe
  orchestrator, fresh TX-status gate, and DriverKit generation-tagged timer are
  complete in source.
- Phase 3 implements WPA2-Personal derivation, strict EAPOL processing,
  PTK/GTK firmware lifecycle, secure-port ownership, and zeroization.
- Phase 4 implements bidirectional 802.11/Ethernet conversion and MT7921
  hardware-CCMP offload metadata.
- Phase 5 connects the protected data path to the main NetworkingDriverKit
  packet queues.
- Phase 6 adds the capability-gated English connection sheet and device-only
  Keychain workflow.
- Phase 7 exposes selectors `29` through `35`, bridges bounded EAPOL frames,
  drives the WPA2 handshake from the application, installs keys through the
  DEXT, and opens the Ethernet link only after the secure-port gate succeeds.
  Protocol expansion remains deferred.

The controlled hardware gate completed for WPA2-Personal association, EAPOL,
encrypted bidirectional traffic, DHCP through `enX`, disconnect, and reconnect.
Remaining qualification includes broader access-point coverage, detach and
sleep/wake stress during active station sessions, and longer-duration runs.

## Hardware-test gate

- Obtain valid DriverKit signing and capabilities for an official distribution
  build.
- Verify application and extension entitlements after signing.
- Activate the extension manually without automatic changes to system security.
- Execute the hardware-test stages sequentially.
- Record the first failure instead of continuing commands against an unknown
  state.

Status: completed locally with the ad-hoc-signed `0.7.0/126` baseline for the
documented Wi-Fi and Bluetooth scope. Official Apple distribution signing and
notarization remain open.

## Monitor-path proof

- Load or adopt firmware on the target adapter.
- Prove MCU responses on `0x84`.
- Prove data frames and TX status on `0x85`.
- Validate Radiotap with an independent reader.
- Compare scan results with a reference device.
- Exercise bounded capture-queue overflow and device disconnect.
- Validate USB-completion timestamps.

Status: completed on hardware. Passive scan, capture, independent Radiotap
decoding, endpoint semantics, capture stress, disconnect/reconnect, and
sleep/wake have passed. Longer-duration qualification remains optional release
hardening.

## Injection proof

- Test a small authorized frame on a non-DFS channel.
- Link USB submission to a fresh hardware TX status.
- Verify stale-`Packet ID` protection and sequence matching.
- Exercise retry options and rate selection.
- Use an independent receiver when end-to-end over-the-air proof is required.

Status: authorized injection and fresh TX status are hardware-verified. One
session submitted 28 frames, with 27 ACK results, one intentional non-retried
non-ACK result, and zero submission failures. v30 again produced a fresh
`acknowledged=true` TX status after endpoint-contract cleanup.

## Tool integration

- Test Wireshark Extcap through the signed executable.
- Test a complete Kismet server session and channel changes.
- Test Scapy receive and transmit adapters.
- Open classic PCAP output in Aircrack-ng-compatible tooling.
- Document installation for each adapter after hardware validation.

Status: Wireshark Extcap and Scapy have run against the physical adapter, and the
Kismet datasource discovered `wlan1`. `tcpdump` independently validated PCAPNG,
PCAP, Radiotap, and `DLT 127`. A complete Kismet server-session qualification on
every intended host setup remains open.

## Remaining research-release hardening

- Establish a common in-flight request and shutdown gate for every user-client
  operation, not only the diagnostic runtime.
- Define ownership for concurrent capture sessions and multi-client access.
- Extend long-duration stress testing.
- Read target calibration data and validate power control.
- Complete official DriverKit signing and provisioning.
- Complete the isolated NetworkingDriverKit runtime feasibility experiment.
- Implement and validate the MT7921 BSS/STA/WTBL backend behind the existing
  rollback-safe firmware coordinator.
- Connect a DriverKit timer dispatch source to the existing bounded,
  generation-tagged phase-timer policy.
- Qualify fresh per-attempt station TX-status gating on hardware.
- Qualify the exposed station-operation contract on the isolated test Mac
  before presenting it as hardware-ready.

Completed items that were previously listed here:

- Capture timestamps now originate from USB completion time.
- Disconnect/reconnect, monitor cycles, and sleep/wake have been tested.
- Running firmware can be adopted after a DEXT upgrade.
- RX slot resubmission has bounded retries.
- Scan output is fresh per invocation and requested-channel set.
- The versioned, bounded station-operation wire contract and portable session
  transport ownership are defined and unit-tested.
- The abstract station transmitter is bound internally to TXWI and USB, and
  matching RX frames cross a bounded independently dispatched queue.
- The portable station firmware transaction, phase timer policy, and fresh
  per-attempt TX-status gate are defined and unit-tested.

---

# Historical plan record

The following sections preserve the original implementation roadmap and its
then-current wording as a historical record. Items described as untested below
may have been completed later; the current status above and
`CURRENT_STATUS.md` are authoritative.

## Phase zero

- Install the build environment.
- Document the host, operating system, and adapter.
- Identify the boundaries of Apple's public and private interfaces.

Historical status: complete.

## Phase one

- Create a USB driver target. Complete.
- Match the target adapter. Complete for interface 3.
- Read USB descriptors and endpoints. Complete in the extension; not yet tested
  on hardware at that time.
- Implement safe open/close behavior without enabling the radio. Complete in the
  extension; not yet tested on hardware at that time.

Historical status: in progress.

## Phase two

- Document and validate the critical endpoint map. Complete.
- Encode chip-register read/write requests and test byte order. Complete.
- Create a replaceable register transport and test it with a mock transport.
  Complete.
- Implement bounded retries and reject partial transfers. Complete.
- Connect the register transport to synchronous USBDriverKit requests with a
  500 ms timeout. Software complete; not hardware-tested at that time.
- Read chip ID and revision only during extension startup. Software complete;
  not hardware-tested at that time.
- Create safe ROM Patch and WM RAM parsers. Complete and tested with the real
  files.
- Create a download plan using chunks no larger than 4096 bytes. Complete and
  tested without transferring to hardware.
- Preserve full 32-bit ROM Patch encryption metadata and generate the correct
  download mode for AES, scrambling, and WM feature-set fields. Complete and
  tested.
- Create a firmware-loading state machine with correct ordering, ROM Patch
  resource release, and cancellation on failure. Complete and tested with a mock
  transport.
- Validate the complete file and download plan before reserving a resource or
  starting a transfer. Complete and tested.
- Encode MCU command packets and firmware scatter packets separately, select the
  correct transport, and reject invalid sizes and sequences. Complete and tested
  without hardware transmission.
- Port chip initialization with source and license documentation.
- Parse MCU responses and match sequence, packet type, and length boundaries.
  Complete and tested without hardware input.
- Implement a bounded response waiter that skips unrelated packets and copies
  the matching response into owned memory. Complete and tested with a mock
  source.
- Distinguish an already-loaded ROM Patch from semaphore ownership, skipping
  download and release in the already-loaded case. Complete and tested.
- Implement a real USBDriverKit source for the primary RX endpoint, with bounded
  synchronous reads and synchronized cancellation. Software complete but not
  connected to startup at that time.
- Add explicit lifetime coordination so reads are canceled before releasing the
  USB pipe and closing the interface. Software complete; source construction
  follows chip validation and no read starts automatically.
- Reject unsolicited MCU events even when the sequence number matches. Complete
  and tested.
- Interpret ROM Patch reserve/release and patch-finish results from the correct
  response field. Complete and tested without hardware transmission.
- Create an abstract MCU client that encodes commands, manages a nonzero 4-bit
  sequence, sends packets, waits for matching responses, and serializes
  operations. Complete and tested with mock source and sink.
- Unify cancellation between the command sink and response source so no response
  wait remains blocked. Software complete and tested.
- Implement USBDriverKit sinks for commands on `0x08` and firmware scatter on
  AC_BE `0x04`, with a one-second timeout, partial-transfer rejection, and
  synchronized cancellation. Software complete and not connected to `Start` at
  that time.
- Connect `FirmwareLoader` to the MCU client through an adapter that interprets
  semaphore results, generates download mode, and sends region/scatter/start in
  order. Complete and tested with a mock MCU component.
- Study the fallback event receive path before enabling it, without doubling the
  wait duration per attempt.
- Construct sink, client, adapter, and loader objects in extension state without
  starting them. Software complete; `Start` sends no command or firmware.
- Add an integration test covering the full chain from `FirmwareLoader` through
  mock packets and responses. Complete for successful ROM Patch and WM RAM.
- Add a lifecycle gate that rejects new I/O during `Stop/cancel`. Complete and
  tested with a blocked operation and a separate cancellation thread.
- Audit TXD fields against `mt76` definitions rather than testing local values
  alone. Complete; `PKT_FMT` corrected from SF to CMD.
- Establish USB input semantics from the reference DMA path: MCU responses on
  `0x84`, packet data on `0x85`. Software complete; not hardware-tested at that
  time.
- Model WFDMA, DMASHDL, UDMA, and endpoint-4 event routing with bounded waits and
  fail-stop errors. Complete and tested with a mock register transport; not
  connected to `Start` at that time.
- Implement a separate allowlisted UHW vendor transport. Complete and tested
  without hardware.
- Implement the `MT_SSUSB_EPCTL_CSR_EP_RST_OPT` step that clears endpoint reset
  options. Complete, tested, and not connected to `Start` at that time.
- Add an initialization coordinator that enforces DMA before UHW endpoint reset
  and stops on the first error. Complete and tested without hardware.
- Implement bounded WFSYS reset through UHW for partial-state recovery. Complete
  and tested without hardware.
- Connect DMA configuration and recovery in one state machine, test recovery
  failure, and prevent unsafe repetition. Complete and integration-tested
  without hardware.
- Create an optional hardware-diagnostic gate that does not run from `Start`,
  begins with read-only access, and exposes each stage before allowing writes.
- Create an atomic read-only diagnostic-report collector. Complete, tested, and
  not connected to startup at that time.
- Interpret diagnostic bits and acceptance rules before DMA testing. Complete,
  tested, and not connected to startup at that time.
- Combine collection and assessment into an atomic read-only service snapshot.
  Complete, tested, and not connected to startup at that time.
- Establish a fixed-size, versioned numeric ABI between extension and
  application. Complete and tested at 64 bytes, version 1.
- Design and test an independent dispatch handler: one selector, no inputs, and
  exactly 64 bytes of output. Complete and tested.
- Keep the diagnostic transport, service, and handler alive in extension state
  without starting I/O. Complete and tested; destruction precedes USB close.
- Implement an `IOUserClient::ExternalMethod` adapter that only converts the
  request into the tested handler, with user-client create/stop lifecycle tests.
- Add the application access entitlement only after dispatch and lifecycle
  tests succeed.
- Display the snapshot through the application after channel boundaries and
  lifecycle behavior are fixed and tested.
- Read calibration data.
- Test reception without registering a network interface.

## Phase three

- Implement channel changes and network scanning.
- Implement power, sleep, and wake management.
- Add device disconnect and reconnect tests.

## Phase four

- Study the target macOS release's private wireless integration surface.
- Register an experimental interface.
- Pass scan and association state to the operating system.

## Phase five

- Support protected connections.
- Review memory safety and firmware inputs.
- Sign and perform an experimental installation.

## Safety rule

No extension is loaded into the operating system before USB-layer tests and all
memory-boundary checks pass. The project never changes boot security
automatically.
