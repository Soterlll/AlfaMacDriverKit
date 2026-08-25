# Bluetooth SBC codec

This directory contains the unmodified upstream files required to build the SBC
codec path used by AlfaMacDriver. It is a source subset, not the complete BlueZ
SBC repository.

- Upstream: https://kernel.googlesource.com/pub/scm/bluetooth/sbc
- Revision: `b3deb8a5dcfb42d8c10ba1f2f1ac9bd7bf7271cc`
- Upstream release: `2.2`
- License: `LGPL-2.1-or-later`

The library is kept in a separate directory so its license and provenance stay
distinct from the MIT-licensed project code. See `COPYING.LIB` for the complete
license text.

The application compiles the unmodified generic high-precision path from:

```text
sbc.c
sbc_primitives.c
```

The adjacent `sbc*.h` files are the unmodified headers included by those two
translation units. Optional architecture-specific implementation files that
are not compiled by the macOS targets are not vendored. Every retained upstream
source, header, and the `COPYING.LIB` file was compared byte-for-byte with the
pinned revision.
