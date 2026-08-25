# AlfaMacDriver 0.4.0/35 release notes

## Summary

AlfaMacDriver 0.4.0/35 is a source release candidate that establishes the
versioned foundation for future managed station mode while preserving the
scanner, monitor, capture, injection, and diagnostic contracts.

The hardware-verified baseline remains 0.2.31/33. This release does not claim
authentication, association, WPA2 handshake completion, protected data,
internet connectivity, or a native macOS network interface.

## Station-control foundation

- Added selector `28` as a versioned, fixed-size station-capability query.
- Added matching C++ and Swift connection-state values.
- Added explicit implemented and planned capability masks.
- Added shutdown ownership to the station-control object.
- Added the `station-capabilities` CLI command with text and JSON output.
- Kept the managed-connection readiness value false until the full protected
  data path and native interface are available.
- Kept the graphical Connect control absent.

## Portable management frames

- Added Probe Request construction.
- Added open-system authentication request construction and response parsing.
- Added association-request construction.
- Added association and reassociation response parsing.
- Added deauthentication and disassociation parsing.
- Added outbound disassociation and deauthentication construction.
- Added strict address, subtype, fragment, information-element, status, and
  Association ID validation.
- Added WPA2-Personal CCMP RSN validation before an RSN information element can
  be included in an association request.
- Added a bounded portable management state machine for optional probing,
  authentication, association, retries, cancellation, explicit disconnect,
  remote disconnect, beacon loss, and recovery-required outcomes.
- Added a versioned, bounded station start-request/status wire format with
  strict 2.4 GHz WPA2-Personal CCMP validation and no credential fields.
- Added a portable management session that owns transition sequencing,
  transmitter failure, timeout accounting, cancellation, and shutdown through
  an abstract frame-transmitter boundary.
- Kept association as the final management-layer result. The state machine maps
  that phase to the pending WPA2-handshake state and cannot declare a completed
  protected connection.

Phase 2B also adds an internal MT7921 TXWI transmitter and instantiated station
runtime. Relevant RX management frames cross a bounded 32-frame queue on a
dedicated serial DriverKit queue. The runtime is not exposed through the user
client and no operation starts automatically.

Phase 2C adds a rollback-safe abstract firmware transaction for BSS, peer, and
association ownership; a bounded generation-tagged phase-timer policy; and
fresh per-attempt TX-status receipts. A receipt binds the Packet ID to the
per-PID sequence observed before submission, and the runtime rejects missing or
stale completions. Failed fresh completions use the existing bounded retry
path. The DEXT supplies its current RX status source internally.
Status notifications are coalesced and handled on the serial station queue,
never synchronously on the USB completion queue.

The exact MT7921 BSS/STA/WTBL command encoder, DriverKit timer dispatch source,
user-client start operation, and hardware station execution remain open. No
partial firmware command layout is emitted.

## NetworkingDriverKit feasibility

- Added an isolated compile probe for `IOUserNetworkEthernet`.
- Added an independent experimental `AlfaEthernetProbe` DEXT target.
- Added a virtual packet pool and four bounded submission/completion queues.
- Added a serialized TX callback, explicit TX completion, and validated
  synthetic TX-to-RX frame copying.
- Added controlled Ethernet-interface link state with a locally administered
  MAC address.
- Added an isolated laboratory host with manual activation and deactivation.
- Kept the target outside the main application dependency and embed phases.
- Added a portable lifecycle, frame-copy boundary, and bounded synthetic
  Ethernet loopback model.
- Added a read-only runtime verifier for extension, IORegistry, and interface
  state.
- Verified universal unsigned builds and static analysis for DriverKit `arm64`
  and `x86_64`.

The tested portable copy boundary is wired to the DriverKit packet callbacks.
A local ad-hoc signature and expected host/DEXT entitlements have been verified
without activation. The experimental target has not been installed, activated,
or observed as an `enX` interface. Runtime Phase 1 still requires controlled
interface publication, executed bidirectional packet exchange, and shutdown,
detach, sleep, and wake testing.

## Verification

The following software gates pass locally:

```text
C and C++ warnings as errors
Swift warnings as errors
Portable and integration tests
Station wire-contract tests
Station management-frame tests
Bounded station-management state-machine tests
Station-management session and station-operation wire tests
MT7921 station-management transmitter and serialized runtime tests
Station firmware rollback, phase timer, and fresh TX-status gate tests
Synthetic Ethernet lifecycle and bounded-loopback tests
NetworkingDriverKit target-isolation contract tests
NetworkingDriverKit host-isolation and manual-activation contract tests
NetworkingDriverKit runtime-verifier parser tests
AddressSanitizer
UndefinedBehaviorSanitizer
ThreadSanitizer for the serialized station runtime
NetworkingDriverKit dual-architecture compile probe
Universal unsigned experimental Ethernet DEXT build
Unsigned application and DEXT build
Xcode static analysis
```

## Distribution boundary

Do not distribute the local unsigned or ad-hoc application as a public binary.
Official distribution still requires Apple-granted DriverKit entitlements,
Developer ID signing, provisioning where applicable, notarization, and
completed hardware qualification.

Firmware, credentials, signing assets, provisioning profiles, packet captures,
and private device identifiers are not included.
