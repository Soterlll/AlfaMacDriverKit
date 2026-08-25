# Upstream provenance

This document records the exact upstream revisions used for the
publication-readiness audit updated on 2026-08-24.

These revisions are audit baselines. The repository's single-commit history
does not prove that they were the exact revisions originally viewed during
development.

## Local release baseline

```text
Source version: 0.7.0/126
Final public commit: record immediately before release
```

## BlueZ SBC codec

The application vendors the required source subset from:

```text
Repository: https://kernel.googlesource.com/pub/scm/bluetooth/sbc
Release: 2.2
Commit: b3deb8a5dcfb42d8c10ba1f2f1ac9bd7bf7271cc
License: LGPL-2.1-or-later
```

The vendored files retain their upstream copyright and SPDX notices. The
complete license text is stored at `ThirdParty/libsbc/COPYING.LIB`.

## WiFiKit

```text
Repository: https://github.com/RLabs-Inc/wifikit
Tag: v0.6.0
Commit: 6ab5c5b1e88333b1acc0ada7c01d75f6d5d7ff24
License: MIT
License file SHA-256: 052b41d3acdbad00c31cbf5d2eac4ffc308f22c0c935d0d92c0be797fb653f49
```

Referenced upstream files:

| Upstream path | SHA-256 |
|---|---|
| `src/bin/test_fps_mt7921.rs` | `e1eca8f59e71f31979819d229cd8d263a734228a7a61455869e62c3e4132ee7f` |
| `src/chips/mt7921au.rs` | `b418b3de5e92e7b40bf27a9e9c42e9c82743c13583e08e8a1576ed429871a741` |

WiFiKit was used as a technical reference for endpoint roles, radio setup,
firmware-command formats, receive parsing, and hardware behavior.

The focused similarity review found no exact normalized long-line matches. The
matching token blocks in `Mt7921RadioProtocol.cpp` consisted of ordered numeric
protocol or channel values rather than copied comments, messages, or
implementation text.

### Local files influenced by the reference

| Local path | SHA-256 |
|---|---|
| `Driver/Include/Mt7921UsbRxParser.hpp` | `c740eb0f61de7dd78dbf107a0b099fe2b4743f55b36d0a5b1f8d50177c100e97` |
| `Driver/Source/Mt7921UsbRxParser.cpp` | `bb02e0a4f2d7ed51db06e58e228de4c005862f8e4c047c58ffaa23744d29c12c` |
| `Driver/Include/Mt7921RadioProtocol.hpp` | `43654a675a84e59d758fe5e608ae09eb9f0b09a525c45aee87cf5aeb5e51212b` |
| `Driver/Source/Mt7921RadioProtocol.cpp` | `96c8b0065853df85541af421237b2e9f89e790e83f9cff52f379b20d6963aa6c` |
| `Driver/Include/Mt7921RadioController.hpp` | `72b28837e951464abc6c813a392ecad6d889ad98176f32f371dff2960e8542a7` |
| `Driver/Source/Mt7921RadioController.cpp` | `5f79d5c8c70a880301853431288eeb6ee1ce1d1735aa0b3cb333a3dbab833893` |
| `Driver/Include/Mt7921RadioHardware.hpp` | `3e25ccd27002eaf985ccea04c26493aaa9bf00ea2d9b0c43b512e3d527ced431` |
| `Driver/Source/Mt7921RadioHardware.cpp` | `c45a83ee8e0dfff869802a3680bc969448ac97c95f04f122d34e4638cd7ef4ec` |

## Linux `mt76`

```text
Repository: https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git
Commit: 02dc699f83d04069fdabc996fc22d47cda47a4a9
```

Linux `mt76` was used as a technical reference for public hardware and protocol
facts. No Linux source file or header is vendored in this repository.

Each upstream file is governed by its own SPDX identifier. The exact
file-level evidence at the pinned audit revision is:

| Upstream path | SPDX identifier | Header notice | SHA-256 |
|---|---|---|---|
| `drivers/net/wireless/mediatek/mt76/mt792x_usb.c` | `BSD-3-Clause-Clear` | Copyright (C) 2023 MediaTek Inc.; author Lorenzo Bianconi | `bd3b433017131e09ab9eb7352d740f18b36b8bdde095231e9a80c34a6f87dec6` |
| `drivers/net/wireless/mediatek/mt76/mt7921/usb.c` | `BSD-3-Clause-Clear` | Copyright (C) 2022 MediaTek Inc.; author Lorenzo Bianconi | `d1eec9aef71b1e306d8084406ba449ad6e9c270a925ad02307ace61aaf2c1b09` |
| `drivers/net/wireless/mediatek/mt76/mt7921/mac.c` | `BSD-3-Clause-Clear` | Copyright (C) 2020 MediaTek Inc. | `a8f6587cf4cb2c49a8a5a9e5bd82f548c97e3e6fbf7f1f93fdc95e7c737a1b37` |
| `drivers/net/wireless/mediatek/mt76/mt7921/mcu.c` | `BSD-3-Clause-Clear` | Copyright (C) 2020 MediaTek Inc. | `8dfb6b6376b8baba88e7d3bfdb9cc557b88c9eef8eb87e17a1c4c93a9a761578` |
| `drivers/net/wireless/mediatek/mt76/mt76_connac_mcu.c` | `BSD-3-Clause-Clear` | Copyright (C) 2020 MediaTek Inc. | `b6182cc98139365516467d41bcf02c781af13b3e321823ea90454f463e7af166` |
| `drivers/net/wireless/mediatek/mt76/mt76_connac_mcu.h` | `BSD-3-Clause-Clear` | Copyright (C) 2020 MediaTek Inc. | `f13ba0a4d54c63ad4f29dc71d96cdcf0450242d24eff5b30b553dc22bb526cc0` |
| `drivers/net/wireless/mediatek/mt76/mt76_connac.h` | `BSD-3-Clause-Clear` | Copyright (C) 2020 MediaTek Inc. | `b385506c51629d8fec09c08d6fe35cef1a86e3cce401dfb45f1101506e854ae8` |
| `drivers/net/wireless/mediatek/mt76/mt76_connac2_mac.h` | `BSD-3-Clause-Clear` | Copyright (C) 2022 MediaTek Inc. | `2a0a4bfe2aa5085d8976f69cbb135f0cde7b41eaa39cfbb83901ee2f30b22162` |

`mt76_connac_mac.h` is not present at the pinned revision and is not part of the
recorded reference set. The relevant header is `mt76_connac2_mac.h`.

The source-similarity audit found no local/Linux pair exceeding the review
threshold. This does not eliminate legal risk, but no substantial textual
copying was detected by the audit.

## Bluetooth implementation comparison audit

The final application-owned Bluetooth implementation was compared against the
following Linux files at commit
`02dc699f83d04069fdabc996fc22d47cda47a4a9`:

| Upstream path | SPDX identifier | SHA-256 |
|---|---|---|
| `drivers/bluetooth/btmtk.c` | `ISC` | `4bdc0a10f3362a25b74ed8ae3b1cc0cb2b54e9f82c4749920d0b02d1f9edc404` |
| `drivers/bluetooth/btmtk.h` | `ISC` | `4097c3c5b417110e9100ba96a9e4892f0a217e4df9156e3c1108f30cda6425cd` |
| `drivers/bluetooth/btusb.c` | `GPL-2.0-or-later` | `5a3e93539a26fd3fdcecd3c83edbb5090f353eee4c836fbf2a6f63ae82dc3379` |

A second comparison used BlueZ commit
`df8f0873a16ff1c6725806a44d8e36324d64e23f` and the AVDTP, HOG, ATT, crypto,
GATT-client, and SMP implementations. Across 43 local Bluetooth source files,
the focused audit found no exact normalized expressive line of 48 or more
characters and no expressive matching token block of 24 or more tokens. This
is evidence against obvious textual copying, not a legal conclusion. The
intentionally vendored SBC subset is documented separately above.

## Kismet

```text
Repository: https://github.com/kismetwireless/kismet
Tag: kismet-2025-09-R1
Commit: 7a3b5d207e6b15d7dcbb8fa916e121e51d3280e0
```

The Kismet-coupled adapter and test-only compatibility stubs are intentionally
licensed at file level as:

```text
SPDX-License-Identifier: GPL-2.0-or-later
```

The reduced headers under `Tests/KismetStubs/` model only the declarations
needed to compile integration tests. They are not copies of complete upstream
headers. Their audit mapping is:

| Local stub | Upstream audit path | Upstream SHA-256 | Local SHA-256 | Note |
|---|---|---|---|---|
| `capture_framework.h` | `capture_framework.h` | `3ae07a38455e164dc75376ba15b124f9bab38d3f00889e22115b8b16a8e81a1d` | `a72f636f63f63498a415233fd8382f87afa43fbaaebf6a67eff49f0523eb4e40` | Reduced compatibility declarations. |
| `config.h` | No same-name file at the pinned revision | N/A | `a90cca7d7107a0666bb58042dbf525bb3a5b208fb99fef7811419117bb666c06` | Local empty build shim; retained inside the GPL integration boundary. |
| `datasourcetracker.h` | `datasourcetracker.h` | `7e37e9745106e5c33ac17b7df37ab5f59acbc0e9d9733dad469adf0e755564cc` | `6e14ddaa33a27364c52febd7c0afe9974e0786eb78b3decba77bc32dc3700fb6` | Reduced compatibility declarations. |
| `globalregistry.h` | `globalregistry.h` | `140416a8f607de8ff666c2c198bf69ab519878a8a76e129634c26f9421d5fbe4` | `102bc69710f8d51d9c67dd81710669edac84b1dc2fe9dc52d7a20a780fc8dad5` | Reduced compatibility declarations. |
| `kis_datasource.h` | `kis_datasource.h` | `58a71616e578ac4b62be3d5c98462d32ade3bf83ca2e0eaf0ef62d4e54a3e1c5` | `56297e37f3fb6791fdd31d641a2608bf68b3a193d9931b34e922ce07dd0c47ac` | Reduced compatibility declarations. |
| `plugintracker.h` | `plugintracker.h` | `792966e32503a0bee575441c43d636715485268420fcbb76eeabd3b4d9973b6e` | `464ba15f4f35bf4e0367637946b5871dc5ffa8155aeb680106e0c27031cf6aab` | Reduced compatibility declarations. |
| `version.h` | `version.h` | `1427851b996901ea5f762f345f942b0bc3a088ee198025146c6d9117fe07fe91` | `4c2d97df0425f4c8a177c434df47fce8544c0b9f6ae9106d51554d50912ded5f` | Kismet version shim; `boost/predef/version.h` is an unrelated basename match. |

The focused normalized-long-line comparison of `capture_framework.h` detected
two exact required API declaration matches:

```c
typedef struct cf_params_spectrum cf_params_spectrum_t;
typedef void (*cf_callback_capture)(kis_capture_handler_t *);
```

Shorter API declarations may also necessarily correspond to Kismet interfaces.
All of these stubs remain inside the GPL-licensed Kismet integration boundary
and must not be presented or relicensed as MIT-only code.

## Linux firmware

```text
Repository: https://gitlab.com/kernel-firmware/linux-firmware.git
Tag: 20260622
Commit: b2722d241309a1872446c1d00c2e812bad055f89
```

Required local-only files:

| File | SHA-256 |
|---|---|
| `WIFI_MT7961_patch_mcu_1_2_hdr.bin` | `a276c06c2b772adb50b86639d33c82824ff4c21d617feb78caea74c040b873f6` |
| `WIFI_RAM_CODE_MT7961_1.bin` | `b94217a951518a9c14095765f367bc5dd7698f2dc033941d6f18fc2ebd6a2ab9` |
| `BT_RAM_CODE_MT7961_1_2_hdr.bin` | `7a440a0f7404c73a2f03d8cc0475ac9f7fdc931b494dce37705e7d578153dbae` |

The firmware is not covered by the root MIT license and must remain excluded
from Git commits and public source archives.

## Maintenance rule

When a protocol constant, layout, command identifier, or required API
declaration is added from an external reference:

1. Record the repository, revision, path, and file-level license.
2. Record which local file uses the information.
3. Distinguish protocol facts from copied expression.
4. Preserve upstream copyright and license notices for any direct import.
5. Rerun the source-similarity and publication checks.
