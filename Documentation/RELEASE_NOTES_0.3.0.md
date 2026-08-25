# AlfaMacDriver 0.3.0/34 release notes

## Summary

AlfaMacDriver 0.3.0/34 is a source release candidate focused on the native
macOS passive network-scanner experience and public-repository readiness.

The hardware-verified baseline remains 0.2.31/33. This release does not claim a
new physical-adapter qualification until the graphical refresh path completes
the documented hardware gate.

## Highlights

- Replaced the minimal installer window with a native SwiftUI network dashboard.
- Added user-initiated passive scanning across the driver-configured channel
  allowlist.
- Added SSID, BSSID, security, channel, band, RSSI, observation, beacon, and
  frame-source presentation.
- Added search and band filters, summary cards, selection, and detail
  inspection.
- Added safe presentation for hidden and non-UTF-8 SSIDs.
- Added scan-state restoration for the original channel and monitor ownership.
- Preserved DriverKit extension activation and deactivation controls.
- Preserved every recognized CLI command and the logical `wlan1` workflow.
- Added a complete macOS AppIcon asset catalog.
- Added presentation tests and updated application lifecycle contract tests.
- Added GitHub Actions, issue forms, a pull-request template, and public-tree
  verification.
- Added a gated station-mode and NetworkingDriverKit implementation plan.

## Safety behavior

Opening the application performs no firmware, radio, monitor, channel, scan, or
connection operation. The first hardware interaction requires an explicit
Refresh selection and an already initialized radio.

The scanner restores the saved channel after a scan. It disables monitor mode
only when it enabled monitor mode for that scan.

No Connect control is exposed. Password entry, authentication, association,
EAPOL, PTK/GTK installation, CCMP, IP traffic, and native network-interface
integration are not implemented.

## Verification

The following software gates passed on 2026-08-02:

```text
Swift formatting lint
Portable C, C++, Swift, Python, and integration tests
AddressSanitizer
UndefinedBehaviorSanitizer
Public-tree verification
Unsigned Release application build
Unsigned Release DriverKit extension build
arm64 and x86_64 binary inspection
Application and DEXT version matching
Embedded DEXT validation
AppIcon compilation
Xcode static analysis
CLI help smoke test from the Release application
```

## Distribution

This release candidate is intended for source publication. Do not upload the
local unsigned or ad-hoc-signed application bundle as a public binary release.

An official binary distribution still requires the appropriate Apple DriverKit
entitlements, Developer ID signing, provisioning where applicable,
notarization, and a completed hardware qualification.

Firmware, signing assets, provisioning profiles, packet captures, credentials,
and private device identifiers are not included.
