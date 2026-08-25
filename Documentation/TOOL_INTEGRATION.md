# Capture-tool integration

The examples assume that the application is installed and signed, the extension
is active, and firmware and radio initialization have completed.

Set the signed executable path:

```bash
export ALFA_WLAN_BIN="/Applications/AlfaMacDriver.app/Contents/MacOS/AlfaMacDriver"
```

Confirm the logical interface name:

```bash
"$ALFA_WLAN_BIN" interface
```

Expected output:

```text
wlan1
```

Remember that `wlan1` is a project protocol name. It is not a BSD interface and
will not appear in `ifconfig` or CoreWLAN.

## Wireshark Extcap

Find Wireshark's `Personal Extcap path` in the Folders dialog, or use the
following command when `tshark` is installed:

```bash
tshark -G folders
```

Copy the following file into that directory and make it executable:

```text
Tools/alfa_wlan_extcap.py
```

Test discovery directly:

```bash
Tools/alfa_wlan_extcap.py --extcap-interfaces
Tools/alfa_wlan_extcap.py \
  --extcap-dlts \
  --extcap-interface wlan1
```

Expected declarations include:

```text
interface {value=wlan1}
dlt {number=127}
```

After restarting Wireshark, the capture source appears as:

```text
Alfa MT7921AU Monitor (wlan1)
```

The adapter checks radio state at capture start. If it enables monitor mode, it
will disable it during shutdown. If monitor mode was already active, the adapter
does not claim ownership and leaves it active.

The hardware-tested Extcap path produced a real PCAPNG stream that an independent
`tcpdump` process parsed as Radiotap/802.11.

## Kismet

Building requires a Kismet source tree that has completed its configuration and
build preparation because the adapter links against Kismet's capture framework:

```bash
make kismet-adapter \
  KISMET_SOURCE_DIR=/path/to/configured/kismet
```

Install into user directories:

```bash
make -C Tools/Kismet userinstall \
  KIS_SRC_DIR=/path/to/configured/kismet
```

Ensure this directory is in `PATH`:

```text
$HOME/.local/bin
```

Test datasource listing:

```bash
kismet_cap_alfawlan --list
```

Datasource syntax:

```text
alfawlan:wlan1
```

Example with an initial channel:

```text
alfawlan:wlan1:name=AlfaMT7921,channel=5:36
```

The adapter reads the channel allowlist from the initialized radio and uses
Kismet's channel-switch mechanism. It disables monitor mode on exit only when it
was the component that enabled it.

The datasource executable has discovered logical `wlan1` on the hardware-tested
setup. A complete Kismet server-session qualification remains a separate host
integration test.

## Scapy

Install Scapy in a virtual environment and add the project directory to Python's
import path.

Receive only:

```python
from Tools.alfa_scapy import open_socket

socket = open_socket(channel="5:36")
packet = socket.recv()
packet.show()
socket.close()
```

The Scapy adapter follows the same ownership policy: it disables monitor mode on
close only when it enabled monitor mode itself.

Injection while waiting for hardware TX status:

```python
from Tools.alfa_scapy import open_socket

socket = open_socket(
    channel="2:6",
    tx_mode="cck",
    tx_rate=0,
    packet_id=1,
    wait_status_ms=500,
    authorized=True,
)
```

Do not set:

```text
authorized=True
```

outside an explicitly authorized laboratory. The adapter removes the Radiotap
header before passing the raw 802.11 frame into the injection path.

Real Scapy receive and authorized injection have passed on the target adapter.

## Aircrack-ng-compatible capture

Write a classic PCAP file:

```bash
"$ALFA_WLAN_BIN" capture \
  --output capture.pcap \
  --format pcap
```

The file uses:

```text
PCAP version 2.4
little endian
snaplen 65535
DLT 127 Radiotap
```

It can be passed to Aircrack-ng-family tools that accept IEEE 802.11 frames with
Radiotap. `tcpdump` has independently validated the classic PCAP header and link
type produced by the project.

## Custom tools

The simplest integration for a new tool is to consume a PCAPNG stream from
standard output:

```bash
"$ALFA_WLAN_BIN" capture --stdout
```

Query configured channels and injection authorization as JSON:

```bash
"$ALFA_WLAN_BIN" channels --json
```

Query radio and capture state before taking ownership of monitor mode:

```bash
"$ALFA_WLAN_BIN" status
```

Do not depend on `wlan1` appearing in `ifconfig`; it is the logical protocol name
shared by these adapters and AlfaMacDriver.
