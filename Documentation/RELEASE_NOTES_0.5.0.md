# AlfaMacDriver 0.5.0/36 release notes

## Summary

AlfaMacDriver 0.5.0/36 completes the planned managed-station software
architecture while keeping hardware execution gated. The hardware-verified
baseline remains 0.2.31/33, and no DEXT was installed, activated, or replaced
during this source pass.

This release does not claim a successful hardware association, WPA2 exchange,
DHCP lease, internet connection, or runtime `enX` qualification.

## MT7921 station runtime

- Added exact unified BSS, STA_REC, nested WTBL, association-state, key, and
  secure-port command encoding.
- Added rollback-safe BSS and peer ownership with reverse cleanup.
- Added association activation only after a valid Association Response.
- Added a DriverKit monotonic timer with generation-tagged stale-event
  rejection.
- Bound management retries to fresh per-PID TX status.

## WPA2-Personal

- Added PBKDF2 PMK derivation through CommonCrypto.
- Added PTK derivation and HMAC validation through system cryptographic
  providers.
- Added strict EAPOL-Key parsing, replay protection, MIC validation, RFC 3394
  key unwrap, GTK extraction, and message 2/message 4 generation.
- Added pairwise/group firmware key lifecycle and secure-port transition.
- Added fail-closed cleanup and explicit key-buffer zeroization.
- Added device-only Keychain credential storage.

## Protected data path

- Added bidirectional infrastructure 802.11 and Ethernet II conversion.
- Added LLC/SNAP construction and parsing, QoS TID selection, sequence
  ownership, address validation, and malformed-frame rejection.
- Added MT7921 peer-WCID TXWI selection and the protected-frame hardware-offload
  flag.
- Added RX decryption, cipher-error, and integrity-error metadata.
- Kept normal traffic blocked until the secure port is open; only EAPOL is
  accepted before that transition.

## NetworkingDriverKit

- Changed the main USB DEXT provider to `IOUserNetworkEthernet`.
- Added a mapped packet pool and bounded TX/RX submission/completion queues.
- Connected system TX packets to the protected station path.
- Connected validated station RX frames to the system RX completion queue.
- Held link state inactive until both the macOS interface and protected station
  port are ready.
- Retained the isolated Ethernet probe for independent lifecycle testing.

## Application

- Added an English connection sheet with a secure password field.
- Limited the visible MVP scope to 2.4 GHz WPA2-Personal CCMP.
- Added device-only Keychain retrieval, save, and forget paths.
- Kept Connect capability-gated. The installed baseline reports managed
  connection unavailable, so the application does not submit a station
  operation.
- Added no automatic firmware, radio, scan, association, or key operation at
  application launch.

## Verification

The following gates pass:

```text
make test
C and C++ warnings as errors
Swift warnings as errors
WPA2 known-answer and synthetic four-way-handshake tests
Station firmware, orchestration, security, and data-path tests
Driver-service and NetworkingDriverKit contract tests
Unsigned universal application build
Unsigned universal main DEXT build
Embedded DEXT validation
```

Sanitizer, static-analysis, Release-build, public-tree, and patch-quality
results are recorded in `Documentation/CURRENT_STATUS.md`.

## Remaining acceptance gate

The next action is a controlled hardware qualification run on the isolated test
Mac. It must expose the versioned station transaction, verify association and
EAPOL, confirm encrypted unicast and multicast traffic, obtain DHCP through
`enX`, and test disconnect, reconnect, adapter removal, extension stop,
sleep/wake, malformed input, and duration. Managed-connection capability must
remain false until those checks pass.
