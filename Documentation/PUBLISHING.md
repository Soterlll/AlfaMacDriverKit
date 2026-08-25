# Open-source publishing checklist

The current source is suitable for publication as a hardware-tested research
preview. It is not a production-quality native macOS Wi-Fi driver. A locally
ad-hoc-signed bundle may be published only as the explicitly labeled Developer
Preview documented in `Documentation/DEVELOPER_PREVIEW.md`; it must never be
presented as trusted, notarized, or suitable for a primary Mac.

> [!IMPORTANT]
> Publish only the reviewed public branch. It begins from a verified source
> snapshot and excludes local history, workspace instructions, diagnostics,
> firmware, credentials, and build products.

## Files that must remain private or local

Do not commit or include these in a public archive:

```text
build/
DerivedData/
LocalFirmware/
._* and .DS_Store
*.v*-before-* local backup copies
*.provisionprofile and *.mobileprovision
*.p12, *.cer, *.csr, *.key, and *.pem
*.pcap and *.pcapng private captures
Signing identities and account exports
Network credentials
Device serial numbers and hardware UUIDs
Absolute user-home paths
Workspace-only instructions and diagnostic history
```

Verify ignore rules:

```bash
git check-ignore -v \
  build \
  LocalFirmware \
  .DS_Store
```

Review the license and policy files:

```text
LICENSE
CITATION.cff
CODE_OF_CONDUCT.md
THIRD_PARTY_NOTICES.md
Documentation/LEGAL_AND_PROVENANCE_AUDIT.md
SECURITY.md
SUPPORT.md
CONTRIBUTING.md
Tools/Kismet/LICENSE.md
ThirdParty/libsbc/COPYING.LIB
ThirdParty/MediaTekFirmware/LICENCE.mediatek
```

The public author identity is intentionally:

```text
Mohallab Kanan
```

The application icon was generated specifically for the project with a
generative image tool. Its declaration and redistribution scope are recorded
in `Documentation/LEGAL_AND_PROVENANCE_AUDIT.md`.

## Release gates

Run the software checks on macOS:

```bash
make test
make sanitize
make thread-sanitize
make verify-public-tree

xcrun swift-format lint --strict --recursive --parallel App Tests Tools

xcodebuild -quiet \
  -project AlfaMacDriver.xcodeproj \
  -scheme AlfaMacDriver \
  -configuration Debug \
  -derivedDataPath /tmp/AlfaMacDriver-PublishAnalyze \
  CODE_SIGNING_ALLOWED=NO \
  CODE_SIGNING_REQUIRED=NO \
  ONLY_ACTIVE_ARCH=YES \
  clean analyze

xcodebuild \
  -project AlfaMacDriver.xcodeproj \
  -scheme AlfaUsbDriver \
  -configuration Release \
  -destination 'platform=macOS,arch=arm64,variant=DriverKit,name=My Mac' \
  -derivedDataPath /tmp/AlfaMacDriver-PublishCheck \
  CODE_SIGNING_ALLOWED=NO \
  CODE_SIGNING_REQUIRED=NO \
  clean build

xcodebuild \
  -project AlfaMacDriver.xcodeproj \
  -scheme AlfaMacDriver \
  -configuration Release \
  -destination 'platform=macOS,arch=arm64,name=My Mac' \
  -derivedDataPath /tmp/AlfaMacDriver-PublishCheck \
  CODE_SIGNING_ALLOWED=NO \
  CODE_SIGNING_REQUIRED=NO \
  build
```

Then inspect the Git index and patch quality:

```bash
git status --short
git diff --check

git ls-files | rg \
  '(^|/)(build|DerivedData|LocalFirmware)/|(^|/)\._|(^|/)\.DS_Store$|\.v[0-9]+-before-|\.(p12|cer|csr|key|pem|provisionprofile|mobileprovision|pcap|pcapng)$'
```

The `rg` command must produce no output for a public commit.

Confirm that the GPL license text is present and Kismet-coupled files carry the GPL identifier:

```bash
test -s Tools/Kismet/COPYING.GPL-2.0.txt
test -s ThirdParty/libsbc/COPYING.LIB
test -s ThirdParty/MediaTekFirmware/LICENCE.mediatek
```

Confirm that Kismet-coupled files carry the GPL identifier:

```bash
for file in \
  Tools/Kismet/kismet_cap_alfawlan.c \
  Tools/Kismet/alfawlan_plugin.cc \
  Tools/Kismet/datasource_alfawlan.h \
  Tests/KismetStubs/*.h; do
  grep -q 'SPDX-License-Identifier: GPL-2.0-or-later' "$file" || {
    echo "Missing GPL SPDX marker: $file" >&2
    exit 1
  }
done
```

Confirm that public documentation and notices are English-only:

```bash
python3 - <<'PY'
from pathlib import Path

paths = [
    Path("README.md"),
    Path("CONTRIBUTING.md"),
    Path("SECURITY.md"),
    Path("THIRD_PARTY_NOTICES.md"),
    Path("Tools/Kismet/LICENSE.md"),
    *sorted(Path("Documentation").rglob("*.md")),
]

failed = False
for path in paths:
    for number, line in enumerate(
        path.read_text(encoding="utf-8").splitlines(), 1
    ):
        if any(
            "\u0600" <= c <= "\u06ff"
            or "\u0750" <= c <= "\u077f"
            or "\u08a0" <= c <= "\u08ff"
            for c in line
        ):
            failed = True
            print(f"{path}:{number}:{line}")

raise SystemExit(1 if failed else 0)
PY
```

Scan public text for common privacy leaks. Review every match rather than
blindly deleting technical examples:

```bash
rg -n \
  '/Users/|Hardware UUID|Serial Number|IOPlatformUUID|MacBookPro[0-9]|[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}' \
  README.md CONTRIBUTING.md SECURITY.md THIRD_PARTY_NOTICES.md Documentation
```

## Create a public source archive

### Preferred: committed Git tree

After creating and reviewing the new public root commit, use `git archive`. It
includes only tracked files and therefore excludes ignored local firmware,
build products, captures, and local backups. Run this command only from the
reviewed public branch:

```bash
git archive \
  --format=tar.gz \
  --prefix=AlfaMacDriver-0.7.0-source/ \
  --output=../AlfaMacDriver-0.7.0-public-source.tar.gz \
  HEAD

shasum -a 256 ../AlfaMacDriver-0.7.0-public-source.tar.gz
```

List the archive before upload and confirm that no firmware or local metadata is
present:

```bash
tar -tzf AlfaMacDriver-0.7.0-public-source.tar.gz | rg \
  'LocalFirmware|(^|/)\._|(^|/)\.DS_Store$|\.v[0-9]+-before-|\.(pcap|pcapng|p12|provisionprofile)$' \
  && { echo 'Unexpected private/local files found' >&2; exit 1; } \
  || true
```

## Suggested research-release description

The release description should state clearly:

```text
Research preview; current source release candidate 0.7.0/126
Wi-Fi association, WPA2-Personal, DHCP, and data validated on MT7921AU/MT7961
User-space Bluetooth pairing, bonding, HID, HOGP, and A2DP/SBC validated
Release application and both embedded DEXTs build for arm64 and x86_64
Application launch performs no automatic firmware or connection action
Logical wlan1 and Ethernet-style data path, not an AirPort/CoreWLAN interface
Application-owned Bluetooth stack, not the macOS system Bluetooth controller
DFS and 6 GHz injection disabled
Authorized laboratory use only
Firmware excluded from source archives and separately licensed in binary builds
Official DriverKit distribution signing and notarization not yet provided
```

Do not publish an application package as a trusted or ordinary end-user release
unless the official distribution path and hardware-test plan are complete. The
separately labeled Developer Preview is allowed only under its documented
restrictions. A Kismet-linked binary has separate `GPL-2.0-or-later`
obligations and must not be described as MIT-only.

A local ad-hoc build must be checked before activation or Developer Preview
packaging:

```bash
make verify-local-adhoc-app SIGNED_APP=/path/to/AlfaMacDriver.app
```

Passing this local verifier does not make the archive trusted, notarized, or
suitable for ordinary users. A maintainer-approved Developer Preview must also
follow `Documentation/DEVELOPER_PREVIEW.md`, retain every warning, provide the
matching source, and remain clearly separate from an official binary release.

Any trusted distributed bundle must pass:

```bash
make verify-signed-app SIGNED_APP=/path/to/AlfaMacDriver.app
```

## Trusted public binary gate

A trusted or ordinary end-user application archive must not be attached to a
GitHub release until all of the following are true:

1. Apple has granted the exact DriverKit entitlement set used by both DEXTs.
2. The app and DEXTs use matching Developer ID identities and provisioning.
3. Hardened Runtime, secure timestamping, notarization, and ticket stapling pass.
4. `codesign --verify --deep --strict`, `spctl`, and the signed-app verifier pass
   on the exact archive.
5. The app bundle contains `LICENSE`, `THIRD_PARTY_NOTICES.md`, `COPYING.LIB`,
   and `LICENCE.mediatek`.
6. The release provides the source and build material needed to satisfy the
   LGPL modification and relinking requirements for the compiled SBC codec.
7. Bluetooth SIG qualification and trademark requirements have been reviewed
   for the exact distribution scenario.

These gates do not reclassify the separately labeled Developer Preview as a
trusted release. That preview remains subject to its prominent risk disclosure,
checksum verification, matching source publication, and isolated-lab scope.
8. The exact notarized archive completes the hardware regression checklist on a
   clean Mac.

If any gate is unavailable, publish the source archive without a binary.
