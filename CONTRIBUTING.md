# Contributing to AlfaMacDriver

This project handles firmware, wireless hardware, and privileged system
interfaces. Changes should be small, reviewable, and accompanied by tests that
do not require physical hardware whenever possible.

## Before opening a pull request

Run:

```bash
make test
make sanitize
make thread-sanitize
make verify-public-tree
make networking-feasibility
```

Build the application and extension without signing:

```bash
xcodebuild \
  -project AlfaMacDriver.xcodeproj \
  -scheme AlfaMacDriver \
  -configuration Debug \
  -derivedDataPath build/DerivedData \
  CODE_SIGNING_ALLOWED=NO \
  build
```

Build the isolated experimental Ethernet DEXT without signing:

```bash
xcodebuild \
  -project AlfaMacDriver.xcodeproj \
  -scheme AlfaEthernetProbe \
  -configuration Debug \
  -destination 'generic/platform=DriverKit' \
  -derivedDataPath build/DerivedData-ethernet-probe \
  CODE_SIGNING_ALLOWED=NO \
  CODE_SIGNING_REQUIRED=NO \
  build
```

## Change rules

- Do not add firmware binaries, signing assets, or developer-account files.
- Do not expand the supported-device list without documented descriptors and
  tests.
- Do not enable injection on DFS or `6 GHz` channels without complete technical
  and regulatory handling.
- Preserve versioned `IOUserClient` ABI compatibility.
- Keep testable protocol logic separate from the DriverKit layer.
- Keep network presentation logic independent of physical hardware.
- Do not perform firmware initialization, radio reconfiguration, association,
  monitor-mode, or injection operations automatically when the graphical
  application launches. Initial discovery must remain cancelable and preserve
  the current driver state.
- Do not expose station-mode controls until their complete state transition is
  implemented and tested.
- Keep the experimental NetworkingDriverKit target independent from the main
  application until runtime interface, queue, and lifecycle qualification is
  complete.
- Do not sign, install, activate, or broaden the match personality of an
  experimental DEXT as part of a routine source change.
- Write source comments and public documentation in English.
- Record the source of every new hardware constant in the documentation or
  third-party notices.
- Mark files that are derived from or tightly coupled to a third-party API with
  the appropriate SPDX license identifier.
- Do not submit generated AppleDouble files, local backups, packet captures,
  device identifiers, or absolute user-home paths.

## Hardware reports

A useful report should include:

```text
macOS major/minor version
Xcode major/minor version
Architecture
Adapter VID/PID
Driver/application build configuration
Country code and tested channel
Command used
Relevant driver log
Capture statistics
Whether a TX status was received
```

Do not publish a serial number, hardware UUID, account name, absolute home path,
private MAC address, signing key, provisioning profile, or private network data.
Use a generic machine description such as `Apple silicon test Mac` unless an
exact model is essential to reproduce a defect.

Report sensitive defects according to:

```text
SECURITY.md
```

All project participation is governed by
[CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md). General support boundaries and issue
preparation are documented in [SUPPORT.md](SUPPORT.md).
