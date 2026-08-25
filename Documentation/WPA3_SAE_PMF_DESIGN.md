# WPA3-Personal, SAE, and PMF design

## Status

This document defines the implementation and acceptance boundary for adding
WPA3-Personal to the managed station path. It does not mark WPA3 as
implemented. Runtime changes must start only after the current WPA2-Personal
connection, disconnect, and reconnect transaction passes on hardware.

## Security baseline

The first WPA3 milestone is intentionally bounded:

```text
2.4 GHz
WPA3-Personal
SAE groups 19, 20, and 21
SAE Hash-to-Element and Hunting-and-Pecking interoperability
CCMP-128
PMF required
BIP-CMAC-128
One selected BSSID
No roaming
No FT-SAE
No SAE-PK
No WPA3-Enterprise
```

WPA2/WPA3 transition BSSes may be selected with SAE only when their advertised
RSN capabilities allow a complete PMF-protected SAE connection. They must not
silently fall back to PSK after an SAE failure.

## Source and cryptography policy

SAE arithmetic and protocol validation will use the reviewed implementation
from `hostap/wpa_supplicant 2.11`, distributed under its BSD license. The
project will carry the exact upstream license and source provenance. The SAE
bridge will expose only bounded create, commit, confirm, PMK-copy, and destroy
operations to Swift.

OpenSSL 3 supplies the elliptic-curve and big-number provider used by the
upstream SAE implementation. A reproducible build must either link a pinned
static OpenSSL build or build the pinned source as part of a documented
dependency step. It must not depend on an undeclared Homebrew path in a
published build.

Passwords, SAE random values, masks, KCK, PMK, and temporary point material
must never enter command-line arguments, logs, captures, diagnostics, or the
driver process. The application owns the password and SAE context. All bridge
buffers must be bounded and explicitly cleared before release.

Primary references:

- <https://w1.fi/releases/wpa_supplicant-2.11.tar.gz>
- <https://w1.fi/wpa_supplicant/>
- <https://github.com/torvalds/linux/tree/master/drivers/net/wireless/mediatek/mt76>

## Protocol ownership

```text
Swift application
    |
    +---- credential and SAE context
    +---- SAE Commit/Confirm validation
    +---- PMK and four-way handshake
    +---- GTK and IGTK KDE validation
    |
    v
Versioned station user-client protocol
    |
    +---- bounded SAE authentication-frame bridge
    +---- explicit SAE acceptance gate
    +---- PTK, GTK, and IGTK installation
    +---- secure-port transition
    |
    v
DriverKit station owner
    |
    +---- authentication/association state machine
    +---- protected robust-management policy
    +---- MT7921 CCMP and BIP key programming
    +---- link and cleanup lifecycle
```

The driver must never infer SAE success from a transmitted frame. Association
may begin only after the application validates the peer Confirm and explicitly
completes the SAE authentication transaction.

## Scan metadata

The passive-scan database must retain enough information to make a fail-closed
selection:

- Complete RSN element.
- RSN Capabilities, including MFPC and MFPR.
- Group Management Cipher Suite.
- RSN Extension element and SAE H2E capability.
- SAE and PSK AKM presence for transition BSSes.

`associationMetadataComplete` must be profile-aware. A WPA3 target is not
connectable unless the RSN data advertises SAE, CCMP-128, PMF capability, and a
supported group-management cipher.

## Versioned user-client changes

The existing WPA2 selectors and wire layouts remain valid. WPA3 adds a new
station protocol version and dedicated bounded operations for:

1. Reading the next matching SAE Authentication frame.
2. Transmitting a validated SAE Authentication frame.
3. Completing SAE authentication after peer Confirm validation.
4. Installing PTK, GTK, and IGTK atomically for a PMF session.

Every request includes a version and declared size. Authentication frames are
limited to the selected station address, BSSID, channel, algorithm, sequence,
and supported status values. The driver rejects reflected addresses,
unexpected transaction numbers, stale frames, unprotected post-association
robust-management frames, and all requests outside the owning connection.

## SAE transaction

The application transaction is:

```text
Select a PMF-capable SAE BSS
    -> create and zero-initialize SAE context
    -> derive password element
    -> send Commit
    -> validate peer Commit
    -> process shared secret and derive KCK/PMK/PMKID
    -> send Confirm
    -> validate peer Confirm
    -> explicitly complete SAE authentication in the driver
    -> associate using SAE RSN and PMF capabilities
    -> execute the four-way handshake with the SAE PMK
```

Anti-clogging tokens, supported-group rejection, retransmitted Commit and
Confirm frames, reflection checks, counter limits, and transaction timeouts
must follow the upstream SAE state machine. Unsupported groups and malformed
elements fail without continuing to association.

## Four-way handshake changes

The existing WPA2 EAPOL engine must become AKM-aware without weakening its
replay and MIC checks. For SAE with CCMP-128 it must:

- Use the SAE-derived PMK instead of PBKDF2.
- Validate that Message 3 contains an RSN element matching the negotiated SAE
  and PMF profile.
- Parse and validate GTK and IGTK KDEs.
- Validate the IGTK key identifier and IPN.
- Transmit Message 4 before installing any key or opening the secure port.
- Install PTK, GTK, and IGTK before declaring the port secure.

The connection order is:

```text
Send Message 4
    -> install PTK
    -> install GTK
    -> install IGTK
    -> enable protected robust-management handling
    -> open secure port
    -> publish link active
    -> declare connected
```

Any failure rolls back in reverse order and clears all host and driver key
material.

## MT7921 PMF programming

The upstream `mt76` implementation confirms that MT7921 exposes
`MCU_CIPHER_BIP_CMAC_128`. Its `STA_REC_KEY_V2` update batches the active
CCMP key with the BIP key for firmware programming. AlfaMacDriver must encode
the same bounded firmware contract and test exact bytes before enabling the
capability.

The security coordinator must track pairwise, group, and integrity-group keys
independently. A PMF session cannot reach `portSecured` unless all three are
installed. Cleanup removes the integrity-group key before GTK and PTK, then
removes peer and BSS resources.

## Protected management frames

After PMF negotiation:

- Unicast robust-management TX uses the pairwise CCMP key and the peer WCID.
- Group-addressed robust-management RX requires a valid BIP MMIE and monotonic
  IPN.
- Unprotected deauthentication and disassociation frames cannot tear down the
  connection directly.
- Protected remote teardown follows the single connection-owner cleanup path.
- Explicit local disconnect is protected and completes bounded cleanup even if
  its TX acknowledgement is not received.

The RX parser must preserve enough firmware security metadata to distinguish
validated protected frames from integrity failures. Integrity failures are
counted without exposing payloads or key material.

## Capability gate

The application may expose WPA3 Connect only when the driver reports all of:

```text
station-management
wpa3-personal
sae
ccmp
pmf
bip-cmac-128
ethernet-data-plane
native-network-interface
```

Source presence, scan classification, or partial SAE support must not set these
implemented bits.

## Required tests

### Cryptographic and SAE tests

- Upstream group-19 Commit, KCK, PMK, and PMKID known-answer vector.
- Upstream H2E PT/PWE known-answer vectors for enabled groups.
- Two-peer Commit/Confirm interoperability fixture.
- Wrong password, reflected Commit, invalid scalar, invalid point, invalid
  Confirm, stale Confirm, unsupported group, anti-clogging token, and timeout.
- Explicit secret-buffer zeroization on success, failure, cancellation, and
  destruction.

### Wire and state-machine tests

- Exact version and size encoding for every new operation.
- Address, BSSID, channel, algorithm, transaction-number, and length rejection.
- SAE authentication cannot skip peer Confirm validation.
- Association cannot begin before explicit SAE completion.
- Retransmission is bounded and stale frames cannot advance state.
- WPA2 version-1 requests remain byte-for-byte compatible.

### RSN and PMF tests

- SAE-only and WPA2/WPA3 transition RSN parsing.
- MFPC/MFPR and group-management-cipher validation.
- RSNXE H2E parsing.
- GTK and IGTK KDE parsing with replay, key-index, IPN, and length rejection.
- Exact MT7921 `STA_REC_KEY_V2` CCMP plus BIP-CMAC-128 command bytes.
- Secure-port rejection when IGTK is missing.
- Protected and unprotected robust-management teardown behavior.

### Lifecycle tests

- Explicit disconnect, protected remote disconnect, cancellation, shutdown,
  adapter detach, and reconnect clear SAE and all installed keys exactly once.
- Failure at every selector boundary rolls back in reverse order.
- WPA2 and WPA3 sessions cannot reuse each other's PMK, replay counter, packet
  number, IPN, or queued frames.
- AddressSanitizer, UndefinedBehaviorSanitizer, and ThreadSanitizer checks pass.

### Hardware acceptance

```text
SAE Commit and Confirm accepted without retransmission loop
Association negotiates PMF required
Message 4 accepted without repeated Message 3
PTK, GTK, and IGTK installed
Secure port and enX link active
DHCP lease acquired
Gateway, DNS, and HTTPS reachability succeed
Unprotected deauthentication does not tear down the link
Protected disconnect returns the driver and UI to idle
Immediate reconnect succeeds without stale keys or recovery-required state
```

Packet captures and logs must demonstrate each transition without containing
the password, PMK, PTK, GTK, IGTK, KCK, or SAE random material.

## Publication gate

WPA3 remains documented as planned until every source test and the controlled
hardware acceptance run passes. Publication preparation must include the
upstream BSD license, OpenSSL license and source/version provenance,
reproducible dependency instructions, and an accurate statement of unverified
hardware scope.
