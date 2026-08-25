# AlfaMacDriver 0.6.0/41 release notes

## Summary

AlfaMacDriver 0.6.0/41 exposes the first bounded managed-station transaction
from the SwiftUI application to the USB DriverKit extension. It advances the
source implementation from a capability-gated station architecture to a
complete experimental WPA2-Personal connection workflow.

The local hardware run activated this release family, uploaded firmware,
published `en13`, discovered real WPA2 networks, completed authentication and
association, and reached WPA2 message 3. MIC validation did not complete, so
this release does not yet claim key installation, DHCP, or internet
connectivity.

## Added

- Versioned selectors for connect, status, disconnect, EAPOL receive/transmit,
  temporal-key installation, and secure-port activation.
- Exact selection of a scanned BSSID using retained association metadata:
  rates, RSN information, DTIM period, and QoS capability.
- A bounded EAPOL queue between the station data path and the application.
- Strict key-request validation, temporary key copies, and explicit
  zeroization.
- A Swift managed-connection service that derives the PMK, validates the WPA2
  four-way handshake, installs PTK/GTK material, transmits protected message 4,
  and opens the network link only after success.
- Live connection progress, cancellation, error reporting, and disconnect
  controls in the English SwiftUI interface.
- Portable C++ wire-contract tests and expanded Swift station-client tests.

## Safety boundaries

- Passwords remain in the application and may be stored only in the
  device-scoped Keychain at the user's request.
- The extension receives no password or PMK.
- Only 2.4 GHz WPA2-Personal with CCMP/AES is accepted.
- Every request is versioned and size-bounded.
- Failure and shutdown close the Ethernet link, remove keys, cancel the data
  path, clear queued EAPOL frames, and restore radio ownership.

## Remaining qualification

The hardware gate was executed with explicit approval on the isolated test Mac.
The remaining gate must resolve message-3 MIC validation and then prove key
installation, encrypted bidirectional traffic, DHCP through the published
`enX` interface, disconnect/reconnect, detach, sleep/wake, and sustained use.
