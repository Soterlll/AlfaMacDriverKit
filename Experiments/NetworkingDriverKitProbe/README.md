# NetworkingDriverKit experiment

This directory contains the isolated NetworkingDriverKit work for the planned
Ethernet-style macOS interface. It has no target dependency from the main
application and is not embedded in the application bundle.

## Components

`NetworkingApiProbe.cpp` is a compile-only check for the required public SDK
surface:

- `IOUserNetworkEthernet`
- shared virtual packet-buffer pool
- bounded TX/RX submission and completion queues
- Ethernet-interface registration
- link-state reporting

`AlfaEthernetProbe.iig` and `AlfaEthernetProbe.cpp` implement a separate
experimental DEXT target. The provider:

- creates a virtual packet-buffer pool;
- creates bounded TX/RX submission and completion queues;
- installs a serialized TX data-available action;
- copies valid Ethernet frames from TX packets into RX packets through the
  tested portable frame-copy boundary;
- completes or deallocates every dequeued packet;
- registers an Ethernet interface with a locally administered MAC address;
- reports an active synthetic link only while the interface and all four queues
  are enabled;
- suspends traffic and reports an inactive link during sleep and stop;
- disables and releases its queues during stop;
- uses the standard `IOUserResources` runtime match required by the public
  NetworkingDriverKit sample.

`SyntheticEthernetCore.hpp` and `SyntheticEthernetCore.cpp` contain a portable
lifecycle and bounded-loopback model. The model validates Ethernet frame sizes,
rejects traffic outside the enabled state, applies a fixed queue capacity, and
records deterministic acceptance and rejection counters. Its frame-copy helper
is used directly by the DriverKit TX-to-RX path.

`Host` contains an isolated macOS laboratory application. It embeds only
`AlfaEthernetProbe`, has no dependency from the main AlfaMacDriver application,
and submits no system-extension request at launch. Activation and deactivation
require an explicit button press.

`Tools/verify_ethernet_probe_runtime.py` performs read-only inspection of
`systemextensionsctl`, `ifconfig`, and IORegistry output.

## Portable verification

Run the API and portable behavior checks:

```sh
make networking-feasibility
make test
make sanitize
```

Build the independent DEXT without signing:

```sh
xcodebuild \
  -project AlfaMacDriver.xcodeproj \
  -scheme AlfaEthernetProbe \
  -configuration Release \
  -destination 'generic/platform=DriverKit' \
  -derivedDataPath build/DerivedData-ethernet-probe \
  ARCHS='arm64 x86_64' \
  ONLY_ACTIVE_ARCH=NO \
  CODE_SIGNING_ALLOWED=NO \
  CODE_SIGNING_REQUIRED=NO \
  build
```

Build the isolated runtime host without signing:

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

Run static analysis:

```sh
xcodebuild \
  -project AlfaMacDriver.xcodeproj \
  -scheme AlfaEthernetProbe \
  -configuration Release \
  -destination 'generic/platform=DriverKit' \
  -derivedDataPath build/DerivedData-ethernet-probe-analyze \
  ARCHS='arm64 x86_64' \
  ONLY_ACTIVE_ARCH=NO \
  CODE_SIGNING_ALLOWED=NO \
  CODE_SIGNING_REQUIRED=NO \
  analyze
```

## Runtime verification

The runtime procedure and acceptance checklist are documented in
`RUNTIME_VALIDATION.md`. After a separately authorized activation, the
read-only verifier is:

```sh
python3 Tools/verify_ethernet_probe_runtime.py --expect-active
```

After deactivation:

```sh
python3 Tools/verify_ethernet_probe_runtime.py --expect-absent
```

## Safety and acceptance boundary

The current source and unsigned products prove that an independent DEXT and
isolated host can compile and link against the public NetworkingDriverKit and
SystemExtensions APIs. The DriverKit product is universal for `arm64` and
`x86_64`. Portable tests cover bounded loopback, frame copying, queue limits,
sleep/wake lifecycle, and stop behavior.

The DEXT packet callbacks now connect the tested portable copy boundary to four
DriverKit packet queues. A local ad-hoc signature and both required networking
entitlements have been verified without activation. The DEXT has not been
installed, activated, or matched in this source iteration. No `enX` interface
or runtime packet transfer is claimed until the runtime checklist passes.

Runtime validation requires appropriate Apple-granted entitlements and a
separately signed experimental build on an isolated test Mac. The experiment
must remain separate from the USB driver until interface publication, packet
exchange, queue shutdown, detach, sleep, and wake behavior are all validated.
