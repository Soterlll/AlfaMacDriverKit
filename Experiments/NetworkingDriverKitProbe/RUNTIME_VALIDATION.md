# AlfaEthernetProbe runtime validation

## Purpose

This procedure validates the isolated NetworkingDriverKit Phase 1 boundary. It
does not install the Alfa USB driver, associate with Wi-Fi, or carry production
traffic.

The acceptance gate is:

```text
AlfaEthernetProbe activates
An enX interface appears with MAC 02:41:4c:46:41:35
The IOUserNetworkEthernet service appears in IORegistry
TX submission reaches TX completion
Valid TX Ethernet frames are copied into RX completion
Disable, stop, sleep, wake, and deactivation remain bounded
No interface remains after deactivation
```

## Safety rules

- Use an isolated development Mac.
- Do not distribute an ad-hoc-signed build.
- Do not change boot-security settings automatically.
- Do not activate the probe while another build with the same bundle identifier
  is pending replacement.
- Keep the probe separate from `AlfaMacDriver.app`.
- Deactivate the probe immediately if interface publication or queue shutdown
  behaves unexpectedly.

The host application never submits an activation request at launch. The user
must select `Activate Probe`.

## Build

Build the isolated host and embedded DEXT:

```sh
xcodebuild \
  -project AlfaMacDriver.xcodeproj \
  -scheme AlfaEthernetProbeHost \
  -configuration Debug \
  -destination 'platform=macOS,arch=arm64,name=My Mac' \
  -derivedDataPath build/DerivedData-ethernet-probe-host \
  CODE_SIGNING_ALLOWED=NO \
  CODE_SIGNING_REQUIRED=NO \
  build
```

Official runtime testing requires matching Apple-issued signing assets and the
following DEXT entitlements:

```text
com.apple.developer.driverkit
com.apple.developer.driverkit.family.networking
```

The host requires:

```text
com.apple.developer.system-extension.install
```

A local ad-hoc build is limited to an isolated Mac whose security configuration
already permits DriverKit development. Signing the DEXT must occur before
signing its containing application.

## Pre-activation check

Confirm that no earlier probe is active:

```sh
python3 Tools/verify_ethernet_probe_runtime.py --expect-absent
```

Inspect the signatures and entitlements before activation:

```sh
codesign --verify --deep --strict --verbose=2 \
  build/DerivedData-ethernet-probe-host/Build/Products/Debug/AlfaEthernetProbeHost.app
```

## Activation

Open the isolated host:

```sh
open \
  build/DerivedData-ethernet-probe-host/Build/Products/Debug/AlfaEthernetProbeHost.app
```

Select `Activate Probe` and complete any approval requested by macOS. Do not
activate the probe from the main AlfaMacDriver application.

## Publication verification

Run the read-only acceptance probe:

```sh
python3 Tools/verify_ethernet_probe_runtime.py --expect-active
```

The command succeeds only when the extension is enabled and active, the
IORegistry service is present, and the interface with the probe MAC address is
visible.

Record the allocated interface name:

```text
enX
```

## Queue and lifecycle qualification

Use an independent packet reader on the allocated interface. Confirm one
bounded test frame traverses both TX and RX before attempting stress traffic.
Record the packet bytes, direction, and timestamps without including unrelated
network payloads.

Then qualify these transitions in order:

1. Interface down and up.
2. Host application close while the DEXT remains active.
3. System sleep and wake.
4. DEXT deactivation.
5. Host application removal.

Stop at the first failure. Do not continue against an unknown queue or link
state.

## Deactivation

Open the isolated host and select `Deactivate Probe`. After macOS completes the
request, run:

```sh
python3 Tools/verify_ethernet_probe_runtime.py --expect-absent
```

Phase 1 runtime acceptance is complete only after both the active and absent
checks pass and bidirectional packet movement plus lifecycle transitions are
recorded.
