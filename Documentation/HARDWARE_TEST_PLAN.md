# Hardware test plan

## Verified result on 2026-08-25

The current local ad-hoc release `0.7.0/126` passed the following checks on the
target adapter:

```text
Wi-Fi and Bluetooth extensions 0.7.0/126 activated and enabled
Running firmware adopted after DEXT upgrade
Firmware state initialized and phase complete
Radio initialized as logical wlan1
Real passive scan with fresh-result filtering
WPA2-Personal association, DHCP, default route, and data transfer
Wi-Fi disconnect, reconnect, and saved-network connection
Monitor capture on 2.4 GHz and 5 GHz channels
Radiotap PCAPNG and PCAP parsed by tcpdump
USB-completion timestamps validated for 100 captured packets
Authorized raw injection with a fresh acknowledged TX status
MCU events received through endpoint 0x84
Monitor frames and TX status received through endpoint 0x85
No malformed RX transfers in the endpoint-contract verification
USB disconnect/reconnect and reinitialization
Repeated monitor enable/disable cycles
5,000-packet capture stress run
Two sleep/wake cycles
Wireshark Extcap PCAPNG stream
Scapy receive and authorized injection
Kismet wlan1 discovery
Bluetooth Classic and Low Energy discovery
Bluetooth pairing, encrypted bonding, and saved-device reconnect
Classic HID and HOGP mouse and keyboard input
Mouse movement, buttons, dragging, scrolling, and keyboard repeat
A2DP/SBC system-audio streaming to a connected headset
```

The project does not change boot-security settings automatically and does not
transmit unless the operator makes an explicit authorized decision.

## Requirements

- A test Mac that can be rebooted and recovered.
- A current backup.
- An adapter that exactly matches the supported identifiers.
- For distribution testing: an Apple developer team with the required
  DriverKit capabilities and valid signing assets.
- For local testing only: an isolated Mac whose security configuration was
  changed manually beforehand and an ad-hoc build that passes the local
  verifier.
- An access point and wireless laboratory that you are explicitly authorized to
  test.
- A non-DFS channel allowed by the selected country code.

Never store the following in the repository:

```text
Signing certificates
Provisioning profiles
Firmware binaries
Private packet captures
Network credentials
```

DriverKit capabilities are requested through Apple's official system-extension
program:

```text
https://developer.apple.com/system-extensions/
```

A paid developer account alone does not guarantee that Apple will issue a
provisioning profile containing the required DriverKit and USB transport
capabilities. The capabilities must be granted to the team and included in the
extension provisioning profile.

## Stage 1: signing and activation

### Official distribution path

1. Add the developer account to Xcode.
2. Select a team that has DriverKit approval for both targets.
3. Create or download provisioning profiles for the application and extension.
4. Build the application and DEXT with valid signing.
5. Inspect both targets with `codesign`.
6. Launch the application and request activation manually.
7. Approve the system extension in System Settings when requested.
8. Confirm that the extension is activated and enabled.
9. Do not load firmware if identity or endpoint validation fails.

After configuring the account and profiles in Xcode, build into a separate
directory:

```bash
xcodebuild \
  -project AlfaMacDriver.xcodeproj \
  -scheme AlfaMacDriver \
  -configuration Debug \
  -derivedDataPath build/SignedHardware \
  build
```

Verify the bundle before copying it to `/Applications`:

```bash
APP="build/SignedHardware/Build/Products/Debug/AlfaMacDriver.app"

make verify-signed-app SIGNED_APP="$APP"
```

The verifier performs read-only checks and stops on an ad-hoc signature,
mismatched teams, a non-Apple signing authority, missing or expired profiles,
missing entitlements, or a USB identity that does not match the supported
adapter.

Additional diagnostics:

```bash
codesign --verify --deep --strict --verbose=2 "$APP"
codesign -d --verbose=4 "$APP"
codesign -d --entitlements :- "$APP"

DEXT="$(find "$APP/Contents/Library/SystemExtensions" -maxdepth 1 -name '*.dext' -print -quit)"
test -n "$DEXT"

codesign --verify --strict --verbose=2 "$DEXT"
codesign -d --verbose=4 "$DEXT"
codesign -d --entitlements :- "$DEXT"
```

The official distribution result must not contain:

```text
Signature=adhoc
TeamIdentifier=not set
```

The signed entitlements must contain the values declared in:

```text
App/AlfaMacDriver.entitlements
Extension/AlfaUsbDriver.entitlements
```

Verifier implementation:

```text
Tools/verify_signed_app.py
```

### Local test path

Do not run an unsigned `CODE_SIGNING_ALLOWED=NO` product directly against the
hardware. That output is only an intermediate software build. On an isolated
test Mac, both the application and DEXT may be signed ad hoc after the build.
This is not a valid distribution path and the resulting bundle must not be
published.

The locally signed bundle must pass:

```bash
APP="/path/to/AlfaMacDriver.app"

make verify-local-adhoc-app SIGNED_APP="$APP"
```

The project does not modify Startup Security or SIP automatically.

Success criteria:

```text
Extension active
Expected application and DEXT versions active
USB interface 3 matched
Chip identifier accepted
All required endpoints found
No repeated crash or reconnect loop
```

## Stage 2: read-only diagnostics

Run a read-only diagnostic snapshot and record all values. No firmware transfer
or radio-configuration write should occur in this stage:

```bash
"$ALFA_WLAN_BIN" diagnostics --json
```

Before a fresh firmware load, the snapshot must prove chip identity and valid
register reads, report no attention condition, and open the DMA safety gate:

```text
chip_identifier: 0x00007921 or 0x00007961
requires_attention: false
safe_for_dma_configuration: true
flags: chip-valid, revision-valid, registers-valid, dma-config-safe
```

Only these pre-initialization states are accepted:

```text
quiescent
partially configured with bootstrap UDMA RX/TX only
```

For the second state, `WFDMA TX/RX enable`, busy bits, event routing, and the
reinitialization request must all be clear. The driver repeats the live check
inside initialization before the first write.

Stop criteria:

```text
Unexpected chip identifier
Invalid, active, or unexpectedly configured readiness
Partially configured state that is not bootstrap UDMA-only
Missing dma-config-safe flag before a fresh firmware load
Partial USB transfer
Timeout storm
DMA state classified invalid
Driver restart or device disconnect
```

When firmware is already running after a DEXT upgrade, do not apply the fresh
DMA gate mechanically. Use the explicit adoption operation and require its
independent checks:

```bash
"$ALFA_WLAN_BIN" firmware-adopt
```

Adoption succeeds only after valid chip identity, N9-ready state, configured
DMA, and a real MCU capability response.

## Stage 3: firmware initialization or adoption

### Fresh load

1. Use the two pinned files that match the target chip.
2. Run the load command once.
3. Observe every phase and record the first error.
4. Stop immediately on an unrecoverable state.

Success criteria:

```text
Firmware state initialized
Firmware phase complete
MCU responses continue on endpoint 0x84
No malformed response counters
No recoveryRequired radio state
```

### DEXT-upgrade adoption

1. Keep the adapter connected and firmware running.
2. Activate the newer DEXT.
3. Run `firmware-adopt` once.
4. Query status rather than repeating adoption after success.

A repeated adoption request can return `operation_in_progress` when the firmware
state is already initialized. Confirm the actual state with:

```bash
"$ALFA_WLAN_BIN" status
```

## Stage 4: monitor mode, capture, and scan

1. Initialize a country code and a small allowlist.
2. Begin on one non-DFS channel.
3. Enable monitor mode.
4. Capture a bounded packet count.
5. Validate the file with an independent reader.
6. Extend the scan to additional channels gradually.
7. Confirm that a targeted scan returns only newly observed entries from the
   requested channels.

Record:

```text
frames
scan observations
malformed transfers
incomplete transfers
Radiotap failures
dropped capture packets
last I/O error
capture timestamps
```

Interpretation requirements:

- Growing RX counters with `rx_malformed_transfers=0` demonstrate an active data
  path even if a historical nonfatal last-I/O code remains visible.
- Capture-queue drops indicate that the bounded queue filled; they are not by
  themselves USB corruption.
- Monitor off/on can cancel outstanding slots and increase incomplete-transfer
  accounting by the number of canceled requests.
- Capture timestamps should be monotonic and should reflect USB completion time,
  not merely the time at which user space dequeued each frame.

## Stage 5: authorized injection

Do not begin until monitor reception is stable.

1. Use an authorized non-DFS laboratory channel.
2. Add that channel explicitly to the initialization injection allowlist.
3. Start with a small harmless frame.
4. Use a fresh `Packet ID`.
5. Request a fresh TX status.
6. Record ACK, state, rate, and airtime.
7. Use an independent receiver when end-to-end over-the-air proof is required.

USB submission alone is insufficient. Record:

```text
submission sequence
TX status sequence
acknowledged
state
reported attempts
final rate
airtime
independent receiver observation, when available
```

Do not treat a reported attempts value of zero as a definitive retry count. The
observed ACK state, fresh sequence match, and airtime are stronger fields in the
current implementation.

## Stage 6: stability

Run the following sequentially before considering concurrent stress:

- Repeated channel switching.
- Repeated monitor enable/disable.
- A bounded capture stress run, including a slow or absent consumer.
- Disconnect during active receive.
- Reconnect and reinitialization.
- Sleep and wake.
- One integration adapter at a time during initial qualification.
- A DEXT upgrade followed by running-firmware adoption.

The v23 hardware pass completed channel switching, monitor cycles, a 5,000-frame
capture, disconnect/reconnect, and two sleep/wake cycles. Future release
qualification should extend duration and add controlled multi-client ownership
tests.

Do not run multiple concurrent capture clients until a session-ownership policy
and common user-client lifecycle gate are documented and tested.
