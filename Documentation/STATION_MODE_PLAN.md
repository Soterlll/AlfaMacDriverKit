# Station mode and native network-interface plan

## Purpose

This document defines the gated path from the passive scanner to a managed
Wi-Fi connection that can carry normal macOS application traffic.

Release `0.6.0/41` introduced the complete experimental software transaction.
Release `0.7.0/126` retains that architecture and completed hardware validation
through WPA2-Personal association, secure-port activation, DHCP, and data
transfer on the target adapter.

## Implementation status

The following work is complete and verified in source:

- Phase 0: versioned capability contract and explicit shutdown ownership.
- Phase 1: four NetworkingDriverKit queues, packet pool, link lifecycle, and
  dual-architecture compile validation.
- Phase 2: management frames, bounded state machine, runtime, TX-status gate,
  exact MT7921 BSS/STA/WTBL firmware backend, orchestration, and DriverKit
  monotonic timer.
- Phase 3: WPA2-Personal PMK/PTK derivation, strict EAPOL processing, replay
  and MIC validation, GTK unwrap, firmware key installation, secure-port
  transition, cleanup, and key zeroization.
- Phase 4: bidirectional 802.11/Ethernet conversion with LLC/SNAP, QoS,
  protected-frame checks, peer WCID, and hardware CCMP offload metadata.
- Phase 5: the main USB DEXT derives from `IOUserNetworkEthernet`; its packet
  queues connect to the protected station data path and report an inactive link
  until the security gate opens.
- Phase 6 application work: an English connection sheet, scoped support
  messaging, secure password field, device-only Keychain storage, capability
  gating, live association/handshake progress, cancellation, and disconnect.
- Phase 7 control transaction: scan-database target resolution, bounded EAPOL
  bridging, app-owned four-way handshake, DEXT-owned PTK/GTK installation,
  protected message 4 transmission, secure link activation, and rollback.

The remaining acceptance work is runtime qualification, not another
architectural phase: activate the versioned station transaction only on the
isolated test Mac, verify association and EAPOL on hardware, confirm
bidirectional encrypted traffic, obtain DHCP through `enX`, and run detach,
reconnect, sleep/wake, malformed-frame, and long-duration tests.

## Minimum viable scope

The first complete station-mode milestone is intentionally narrow:

```text
2.4 GHz
WPA2-Personal
CCMP/AES
One selected BSSID
No roaming
No WPA3
No WPA-Enterprise
No DFS
No access-point mode
```

Open-network association may be used as an isolated protocol milestone, but it
is not a substitute for the WPA2-Personal acceptance gate.

## Target architecture

```text
AlfaMacDriver SwiftUI application
    |
    +---- network selection
    +---- connection state
    +---- password retrieval from Keychain
    |
    v
Versioned station-control IOUserClient
    |
    v
AlfaUsbDriver station state machine
    |
    +---- active scan and BSSID selection
    +---- authentication and association
    +---- EAPOL four-way handshake
    +---- PTK/GTK installation
    +---- CCMP protected data path
    +---- disconnect and recovery
    |
    v
802.11 data frames
    |
    v
802.11 LLC/SNAP <-> Ethernet conversion
    |
    v
NetworkingDriverKit Ethernet provider
    |
    v
macOS enX interface and system TCP/IP stack
```

macOS is expected to see an Ethernet-style `enX` interface, not an AirPort or
CoreWLAN-managed interface. AlfaMacDriver remains responsible for SSID
selection, credentials, association state, and radio recovery. macOS provides
DHCP, DNS, IPv4, IPv6, TCP, UDP, and normal application networking after the
data plane is attached.

## Phase 0: preserve current contracts

Before station work begins:

- Keep the existing monitor, capture, injection, and diagnostic selectors
  stable.
- Add a capability query before adding station selectors.
- Version every new request and response.
- Define one connection-state enum shared by the UI presentation and wire
  contract.
- Add cancellation and shutdown ownership for every new request.
- Keep credentials out of command-line arguments, logs, diagnostics, captures,
  crash messages, and persistent driver memory.

Acceptance gate:

```text
Existing portable tests pass unchanged
Current IOUserClient selectors remain compatible
No automatic connection attempt at application launch
```

Status: complete and hardware-validated in source release candidate
`0.7.0/126`.

## Phase 1: NetworkingDriverKit feasibility proof

Create a separate experimental target or branch that proves the supported
system boundary before implementing the full station protocol:

- Instantiate an `IOUserNetworkEthernet`-based provider.
- Publish an `enX` interface on the target macOS release.
- Establish bounded RX and TX queues.
- Verify interface appearance in `ifconfig` and System Settings.
- Use a deterministic loopback or synthetic packet source.
- Verify stop, detach, sleep, wake, and queue cancellation.

This proof must not depend on real Wi-Fi association. Its purpose is to retire
the largest macOS integration risk early.

Acceptance gate:

```text
Interface appears and disappears cleanly
Synthetic bidirectional Ethernet traffic is confirmed
No leaked queues or blocked shutdown
No private Apple Wi-Fi framework is required
```

Status: complete in source. The independent probe remains available, and the
main USB DEXT now owns the same four queue types and protected data-path bridge.
Unsigned universal builds and contract tests pass. Runtime acceptance remains
open until `enX`, bidirectional traffic, stop, detach, sleep, and wake are
observed on the isolated test Mac.

## Phase 2: station management state machine

Implement and test the management-frame path:

- Active scan and Probe Request transmission when required.
- BSSID and channel selection.
- Open-system authentication request and response.
- Association request construction.
- Association and reassociation response validation.
- Deauthentication and disassociation handling.
- Beacon-loss detection.
- Explicit disconnect and bounded reconnect policy.

All frame encoders and parsers must live in portable code with fixture-based
tests before DriverKit integration.

Acceptance gate:

```text
Authentication succeeds against an isolated access point
Association succeeds and returns a valid Association ID
Disconnect returns the radio to a known state
Malformed management frames are rejected
```

Status: portable construction, parsing, outbound disconnect construction, and
the bounded management state machine are implemented and tested. Phase 2A also
defines a versioned start-request/status wire format and a portable session
that owns cancellation, shutdown, timeout counters, transition results, and an
abstract transmitter. The request is bounded to 598 bytes, contains no
password or key material, and currently accepts only the 2.4 GHz
WPA2-Personal CCMP MVP profile. Phase 2B adds a non-blocking serialized runtime,
an MT7921 management transmitter using 1 Mbps CCK and TXWI, strict current and
allowed-channel enforcement, matching Probe Response handoff, and a bounded
RX queue on a separate DriverKit dispatch queue. Shutdown rejects new work and
waits for the station queue before releasing the runtime. The state machine
never advances beyond association readiness; it maps that boundary to the
pending WPA2-handshake state and cannot report a completed protected
connection. Phase 2C adds rollback-safe firmware programming, bounded
generation-tagged deadlines, and fresh per-attempt TX-status coordination.
Phase 2D adds the exact MT7921 unified BSS/STA_REC/nested-WTBL encoder and the
DriverKit monotonic timer. The internal orchestration is complete; user-client
execution and the hardware acceptance gate remain open.

## Phase 3: WPA2-Personal security

Implement the protected connection path:

- Retrieve the password from macOS Keychain in the host application.
- Derive the PMK without exposing the password to logs or diagnostics.
- Parse and validate EAPOL-Key frames.
- Complete the four-way handshake.
- Derive PTK components and install temporal keys.
- Receive and rotate GTK material.
- Implement CCMP packet-number tracking, encryption, decryption, MIC checking,
  and replay rejection, unless validated firmware offload replaces a specific
  operation.
- Zeroize transient key material when disconnecting or stopping.

Cryptographic primitives must use a reviewed system cryptography provider where
available. Locally invented cryptographic implementations are not acceptable.

Status: complete in source. `CommonCrypto` and `CryptoKit` supply the
cryptographic primitives. Known-answer, synthetic full-handshake, replay, MIC,
key-wrap, key-lifecycle, cleanup, and zeroization tests pass. Firmware hardware
execution remains part of the controlled acceptance run.

Acceptance gate:

```text
Four-way handshake succeeds
PTK and GTK installation is confirmed
Protected unicast and multicast frames pass
Replay, invalid MIC, and stale-key tests fail closed
Credentials and keys do not appear in logs or captures
```

## Phase 4: 802.11 and Ethernet data plane

Add the bidirectional data transformation:

- Parse data, QoS data, control, and required management frames.
- Remove and construct 802.11 headers safely.
- Convert LLC/SNAP payloads to Ethernet II frames.
- Convert Ethernet TX packets to protected 802.11 frames.
- Apply correct address mapping for infrastructure station mode.
- Bound aggregation, fragmentation, queue depth, and packet lifetime.
- Track data-plane counters without exposing payloads.

Acceptance gate:

```text
ARP request and response confirmed
DHCP lease obtained
Bidirectional ICMP confirmed
DNS resolution confirmed
Small TCP and HTTPS transfer confirmed
Malformed frames do not escape parser bounds
```

User-space ARP, DHCP, and ICMP probes may be used before the network interface is
attached. They are protocol validation tools, not the final system design.

Status: complete in source with firmware CCMP offload. Portable and MT7921
data-path tests pass. ARP, DHCP, ICMP, DNS, and HTTPS remain hardware acceptance
tests because no station operation was started during this source pass.

## Phase 5: attach macOS networking

Connect the proven Wi-Fi data plane to the proven
NetworkingDriverKit interface:

- Feed decrypted Ethernet frames into the system RX queue.
- Convert system TX packets into the station data path.
- Propagate link state without claiming association prematurely.
- Define MTU, multicast, checksum, queue, and backpressure behavior.
- Verify DHCP and DNS through the normal macOS stack.
- Verify that standard applications can use the interface.

Acceptance gate:

```text
enX reports link only after protected data readiness
macOS obtains an address through its normal DHCP client
Safari or curl completes an HTTPS request
Disconnect removes link state promptly
Reconnect does not leak stale keys or packets
```

Status: complete in source. The main DEXT derives from
`IOUserNetworkEthernet`, connects system TX to the MT7921 station path, connects
validated RX to the system completion queue, and holds link inactive until the
secure-port gate opens. Runtime `enX`, DHCP, and application traffic remain
acceptance tests.

## Phase 6: hardening and expansion

After the minimum viable connection is stable:

- Add 5 GHz non-DFS operation.
- Add IPv6 qualification through the system stack.
- Add WPA2 transition-network handling.
- Add WPA3-SAE only after a separate cryptographic and protocol review.
- Add roaming only after single-BSSID recovery is reliable.
- Add enterprise authentication only with an explicit EAP architecture.
- Extend regulatory, calibration, power, sleep, wake, and long-duration tests.

Status: the MVP safety architecture and application gating are complete.
Expansion items intentionally remain future work after the single-BSSID
hardware milestone.

## Application behavior

The UI must represent actual driver state:

```text
idle
scanning
selecting network
authenticating
associating
performing WPA2 handshake
connected
disconnecting
failed
recovery required
```

A Connect control may present the supported scope and credential form, but it
must remain capability-gated. It must not submit an operation while the driver
reports managed connection unavailable. Partial hardware milestones belong in
development CLI commands and laboratory diagnostics.

Passwords must be entered through a secure field, stored only in Keychain when
the user requests persistence, and never accepted as a visible CLI argument.

## Release boundary

Station mode is complete only when all of the following are true:

- The connection is protected with WPA2-Personal and CCMP.
- Bidirectional data is confirmed over the physical adapter.
- The macOS system stack obtains and uses network configuration.
- Disconnect, adapter removal, extension stop, sleep, and wake are bounded.
- Credentials and transient keys are handled according to the security rules.
- Portable, integration, sanitizer, and hardware tests pass.
- Documentation clearly distinguishes the Ethernet-style `enX` interface from
  native AirPort/CoreWLAN integration.
