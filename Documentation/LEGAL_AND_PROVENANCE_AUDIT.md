# Legal, licensing, and provenance review

Review date: 2026-08-24

## Scope and limitation

This is a technical publication-readiness review, not legal advice or a
guarantee against third-party claims. A conclusive copyright, patent,
trademark, export-control, or regulatory opinion requires qualified counsel in
the relevant jurisdiction.

## License boundaries

```text
Core project                            MIT
BlueZ SBC source subset                LGPL-2.1-or-later
Kismet-coupled adapter and test stubs  GPL-2.0-or-later
Independent Kismet PCAPNG helper       MIT
MediaTek firmware                      Separate redistributable license
```

The root MIT license applies only where a file does not carry a different
file-level license or belong to a separately documented third-party component.
The repository and any binary release must not be described as MIT-only.

## BlueZ SBC codec

The application uses an unmodified source subset from BlueZ SBC release 2.2,
commit `b3deb8a5dcfb42d8c10ba1f2f1ac9bd7bf7271cc`. Upstream files retain their
copyright notices and `LGPL-2.1-or-later` identifiers. The complete LGPL text is
included at `ThirdParty/libsbc/COPYING.LIB` and copied into the application
bundle.

The codec is compiled into the application executable. A binary release must
therefore preserve notices, provide the applicable source, and provide the
material and instructions needed to modify the library and relink the work as
required by the LGPL. This requirement needs a final release-package review;
source availability alone must not be assumed to resolve every binary
distribution obligation.

## Kismet integration

Files coupled to Kismet APIs are explicitly marked `GPL-2.0-or-later`, and the
complete GPL version 2 text is included. They are not linked into the main
application. Any separately distributed Kismet-linked binary must follow the
GPL source and notice requirements and must not be labeled MIT-only.

## MediaTek firmware

The application uses these files from `linux-firmware` tag `20260622`, commit
`b2722d241309a1872446c1d00c2e812bad055f89`:

```text
mediatek/WIFI_MT7961_patch_mcu_1_2_hdr.bin
mediatek/WIFI_RAM_CODE_MT7961_1.bin
mediatek/BT_RAM_CODE_MT7961_1_2_hdr.bin
```

The pinned `WHENCE` entries mark all three files as redistributable under the
MediaTek firmware license. The exact license text is preserved at
`ThirdParty/MediaTekFirmware/LICENCE.mediatek` and copied into application
bundles that contain the firmware. Firmware stays excluded from Git source
history and source archives.

## Reference implementations

WiFiKit and Linux `mt76` were used as technical references for public hardware
facts, endpoint roles, command layouts, and protocol behavior. Their pinned
revisions and reviewed paths are recorded in `UPSTREAM_PROVENANCE.md`. The
project does not vendor their source files or copyright headers.

The Bluetooth implementation uses public Bluetooth protocol behavior and the
Linux MediaTek Bluetooth driver as technical references. Vendored BlueZ code is
confined to `ThirdParty/libsbc`. Protocol constants and wire formats are facts;
substantial copied implementation, comments, or structure would require a
separate license analysis and preserved attribution.

## Privacy and repository hygiene

The publication audit found no secret reported by Gitleaks in the publishable
source directories or intended public Git history.

Generated build products, old application archives, diagnostic logs, private
screenshots, local firmware, packet captures, signing files, and machine-local
diagnosis records are excluded from the public file set.

The public branch begins from a reviewed source snapshot and excludes local
development history and workspace-only material. Publication must use that
verified branch rather than an unrelated development worktree.

The bundle namespace and root copyright notice contain the maintainer's chosen
project identity. Changing the namespace would change DEXT identity,
entitlements, Keychain access, TCC permissions, activation, and tests; it is not
a safe privacy-only edit. A pseudonymous public namespace requires a separate
migration and new Apple identifiers.

## Visual assets

The current application icon set is derived from one project-specific
`1024x1024` PNG. On 2026-08-25, the maintainer confirmed that the artwork was
generated specifically for this project with a generative image tool. No tool
or model name has been recorded, so this review does not make a provider-specific
terms claim. The maintainer distributes the icon with the project under the
root MIT license to the extent that the maintainer holds rights in the output.

The icon files contain no embedded author, copyright, account, or absolute-path
metadata. Repository screenshots were captured from the project application
and reviewed for device names, addresses, network identifiers, and desktop
content before inclusion.

## Names and trademarks

The project is independent and is not endorsed by ALFA, MediaTek, Apple, the
Bluetooth SIG, or the Wi-Fi Alliance. Compatibility names are descriptive only.
The public README and notices must retain this non-affiliation statement.

Bluetooth SIG states that products incorporating Bluetooth technology must
complete its qualification process before marketing or distribution, and that
use of Bluetooth trademarks is tied to membership and qualification. Before a
binary is marketed as a Bluetooth-enabled product, the maintainer must obtain a
product-specific qualification and trademark assessment. This technical review
does not determine whether a source-code repository alone is a qualifying
product.

## Distribution gates

### Source release

A source release may be published only after the public-tree verifier, complete
tests, license checks, privacy scan, and clean-clone build pass. The archive
must exclude local firmware, build output, signing material, captures, and
diagnostic records.

### Binary release

An ad-hoc Developer Preview is an untrusted research artifact, not an official
binary release. If it is made downloadable, it must be labeled accordingly,
restricted to the documented isolated test workflow, accompanied by the exact
matching source and license material, and must not claim Apple notarization,
Bluetooth qualification, or ordinary-user compatibility. These warnings do not
waive third-party licenses, qualification rules, trademarks, or applicable law.

An official binary release additionally requires:

1. Apple-granted DriverKit entitlements and matching provisioning profiles.
2. Developer ID signing, Hardened Runtime, secure timestamping, notarization,
   and ticket stapling.
3. Signature and Gatekeeper validation on the exact archive.
4. LGPL-compliant SBC source and relinking material.
5. Bundled MIT, third-party, LGPL, and MediaTek license notices.
6. Bluetooth SIG qualification and trademark review when applicable.
7. Final hardware qualification of the exact distributed archive.

## Conclusion

The current license boundaries, visual-asset declaration, and obvious privacy
risks are recorded for the open-source publication workflow. This review does
not provide legal clearance. The source release remains lower risk than a
binary release; the binary must remain blocked until all signing,
license-packaging, and hardware gates pass.
