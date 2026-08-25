# Firmware

The repository does not include firmware binaries. Download them locally from
the official `linux-firmware` repository. They are covered by the MediaTek
license referenced by that repository's `WHENCE` file, not by this project's
`MIT` license.

The project-verified release is:

```text
linux-firmware tag: 20260622
```

Required files:

```text
mediatek/WIFI_MT7961_patch_mcu_1_2_hdr.bin
mediatek/WIFI_RAM_CODE_MT7961_1.bin
mediatek/BT_RAM_CODE_MT7961_1_2_hdr.bin
```

Source:

```text
https://gitlab.com/kernel-firmware/linux-firmware/-/tree/20260622/mediatek
```

## Download the pinned release

Create a local directory that is ignored by version control:

```bash
mkdir -p LocalFirmware

curl -fL \
  "https://gitlab.com/kernel-firmware/linux-firmware/-/raw/20260622/mediatek/WIFI_MT7961_patch_mcu_1_2_hdr.bin" \
  -o LocalFirmware/WIFI_MT7961_patch_mcu_1_2_hdr.bin

curl -fL \
  "https://gitlab.com/kernel-firmware/linux-firmware/-/raw/20260622/mediatek/WIFI_RAM_CODE_MT7961_1.bin" \
  -o LocalFirmware/WIFI_RAM_CODE_MT7961_1.bin

curl -fL \
  "https://gitlab.com/kernel-firmware/linux-firmware/-/raw/20260622/mediatek/BT_RAM_CODE_MT7961_1_2_hdr.bin" \
  -o LocalFirmware/BT_RAM_CODE_MT7961_1_2_hdr.bin
```

Expected checksums for the pinned release:

```text
a276c06c2b772adb50b86639d33c82824ff4c21d617feb78caea74c040b873f6  WIFI_MT7961_patch_mcu_1_2_hdr.bin
b94217a951518a9c14095765f367bc5dd7698f2dc033941d6f18fc2ebd6a2ab9  WIFI_RAM_CODE_MT7961_1.bin
7a440a0f7404c73a2f03d8cc0475ac9f7fdc931b494dce37705e7d578153dbae  BT_RAM_CODE_MT7961_1_2_hdr.bin
```

Verify them locally:

```bash
shasum -a 256 \
  LocalFirmware/WIFI_MT7961_patch_mcu_1_2_hdr.bin \
  LocalFirmware/WIFI_RAM_CODE_MT7961_1.bin \
  LocalFirmware/BT_RAM_CODE_MT7961_1_2_hdr.bin
```

## Inspect the structure without hardware

The following command builds a local read-only inspection tool. It does not open
DriverKit and does not send data to the adapter:

```bash
make firmware-inspect

build/firmware_inspect patch \
  LocalFirmware/WIFI_MT7961_patch_mcu_1_2_hdr.bin

build/firmware_inspect ram \
  LocalFirmware/WIFI_RAM_CODE_MT7961_1.bin

build/firmware_inspect bluetooth \
  LocalFirmware/BT_RAM_CODE_MT7961_1_2_hdr.bin
```

Project-verified output:

```text
ROM Patch: size=92192 regions=1 download_bytes=92032 chunks=23
WM RAM:    size=792036 regions=5 download_bytes=703232 chunks=173
Bluetooth: size=533870 downloadable_sections=2 download_bytes=533376 chunks=2134
```

The pinned `WHENCE` entries mark all three files as redistributable under the
MediaTek firmware license. The source tree preserves that license at:

```text
ThirdParty/MediaTekFirmware/LICENCE.mediatek
```

The firmware files remain ignored local inputs. Local application builds bundle
them for the target MediaTek adapter and also bundle the MediaTek license.

Do not substitute a file with `1a` in its name for either file above; that file
belongs to a different hardware path. Do not update the pinned firmware release
without rerunning the structural inspection and documenting the new checksums.
