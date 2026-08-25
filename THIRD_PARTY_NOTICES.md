# Third-party notices

This file records external sources used as references or integration targets.
It does not replace the license text shipped by those projects.

## WiFiKit

Pinned publication-audit reference:

```text
Repository: https://github.com/RLabs-Inc/wifikit
Tag: v0.6.0
Commit: 6ab5c5b1e88333b1acc0ada7c01d75f6d5d7ff24
Referenced paths:
  src/bin/test_fps_mt7921.rs
  src/chips/mt7921au.rs
```

WiFiKit's endpoint map and hardware behavior were used as references while
building an independent implementation in these areas:

```text
Driver/Include/Mt7921UsbRxParser.hpp
Driver/Source/Mt7921UsbRxParser.cpp
Driver/Include/Mt7921RadioProtocol.hpp
Driver/Source/Mt7921RadioProtocol.cpp
Driver/Include/Mt7921RadioController.hpp
Driver/Source/Mt7921RadioController.cpp
Driver/Include/Mt7921RadioHardware.hpp
Driver/Source/Mt7921RadioHardware.cpp
```

The referenced information included radio-setup ordering, firmware-command
formats, endpoint roles, and raw-receive register configuration. The project
implementation is written independently in a different language and structure.
This notice preserves attribution and the upstream MIT license notice.

Original license notice:

```text
MIT License

Copyright (c) 2025-2026 RLabs Inc.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Linux `mt76`

The Linux kernel `mt76` driver was used as a technical reference for MT7921
protocol facts, including RX/TX descriptor layouts, register addresses,
endpoint roles, and MCU command identifiers.

Pinned publication-audit reference:

```text
Repository: https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git
Commit: 02dc699f83d04069fdabc996fc22d47cda47a4a9
Directory: drivers/net/wireless/mediatek/mt76
```

Relevant reference files include:

```text
drivers/net/wireless/mediatek/mt76/mt792x_usb.c
drivers/net/wireless/mediatek/mt76/mt7921/usb.c
drivers/net/wireless/mediatek/mt76/mt7921/mac.c
drivers/net/wireless/mediatek/mt76/mt7921/mcu.c
drivers/net/wireless/mediatek/mt76/mt76_connac_mcu.c
drivers/net/wireless/mediatek/mt76/mt76_connac_mcu.h
drivers/net/wireless/mediatek/mt76/mt76_connac.h
drivers/net/wireless/mediatek/mt76/mt76_connac2_mac.h
```

Each referenced Linux file is governed by its own SPDX identifier at the
pinned revision. The exact file-level license evidence and hashes are recorded
in `Documentation/UPSTREAM_PROVENANCE.md`. This repository does not vendor
Linux source files or headers. The implementation records protocol facts in a
separate architecture and API. Any future literal or structurally substantial
code import must retain the original copyright and compatible file-level
license instead of being placed automatically under the core MIT license.

## Kismet

The following directory integrates with Kismet's capture framework:

```text
Tools/Kismet
```

Pinned publication-audit reference:

```text
Repository: https://github.com/kismetwireless/kismet
Tag: kismet-2025-09-R1
Commit: 7a3b5d207e6b15d7dcbb8fa916e121e51d3280e0
Referenced path: capture_framework.h
```

Files directly coupled to Kismet's framework are marked:

```text
SPDX-License-Identifier: GPL-2.0-or-later
```

The GPL version 2 license text is included at:

```text
Tools/Kismet/COPYING.GPL-2.0.txt
```

This includes:

```text
Tools/Kismet/kismet_cap_alfawlan.c
Tools/Kismet/alfawlan_plugin.cc
Tools/Kismet/datasource_alfawlan.h
Tests/KismetStubs/*.h
```

The independent PCAPNG stream helper remains MIT-licensed:

```text
Tools/Kismet/AlfaPcapngStream.c
Tools/Kismet/AlfaPcapngStream.h
```

The repository does not vendor Kismet source or libraries. A user supplies a
configured Kismet source tree when building the adapter. A distributed binary
linked with Kismet must comply with the applicable GPL terms and include the
corresponding source and notices as required.

## BlueZ SBC codec

The application vendors the SBC codec source from the BlueZ SBC project:

```text
Repository: https://kernel.googlesource.com/pub/scm/bluetooth/sbc
Release: 2.2
Commit: b3deb8a5dcfb42d8c10ba1f2f1ac9bd7bf7271cc
License: LGPL-2.1-or-later
```

The vendored files retain their upstream copyright and SPDX notices under:

```text
ThirdParty/libsbc
```

The complete license text is included at:

```text
ThirdParty/libsbc/COPYING.LIB
```

The application compiles the required SBC source subset into its executable.
Source and binary distributions must preserve the notices, provide the
applicable source, and satisfy the modification and relinking requirements of
the LGPL. The application bundle includes the LGPL text.

## Linux firmware and MediaTek

The project uses these firmware files at runtime:

```text
WIFI_MT7961_patch_mcu_1_2_hdr.bin
WIFI_RAM_CODE_MT7961_1.bin
BT_RAM_CODE_MT7961_1_2_hdr.bin
```

Pinned source release:

```text
Repository: https://gitlab.com/kernel-firmware/linux-firmware.git
Tag: 20260622
Commit: b2722d241309a1872446c1d00c2e812bad055f89
Directory: mediatek
```

The pinned `WHENCE` entries identify all three files as redistributable under
MediaTek's firmware license. The exact license text is preserved at:

```text
ThirdParty/MediaTekFirmware/LICENCE.mediatek
```

The firmware is not covered by this project's MIT license. Public source
archives must exclude `LocalFirmware/`. A binary release that includes the
firmware must also include the MediaTek license; the application resource phase
does this automatically for local builds.

## Wireshark, Scapy, and Aircrack-ng

The project supplies adapters and standard capture formats for these tools but
does not vendor their source code or libraries. Their names are used only to
describe compatibility. Users remain responsible for the licenses of software
they install separately.

## Names and trademarks

ALFA, MediaTek, Apple, macOS, Bluetooth, Wi-Fi, and other product names are the
property of their respective owners. This independent project is not endorsed
by or affiliated with those owners.
