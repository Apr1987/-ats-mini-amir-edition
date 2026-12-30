# PU2CLR SI4735 2.1.8 (controlled local copy)

This directory contains the Arduino library source from
[pu2clr/SI4735](https://github.com/pu2clr/SI4735), pinned to tag `2.1.8`
(commit `a3d64b1878e994bca550f042eb4da5a8e388fa13`).

Upstream library source files are retained with their original MIT license and
metadata. The separate SSB patch payload headers from upstream are intentionally
not copied here: upstream explicitly identifies those payloads as third-party
content outside the library. ATS Mini keeps using its existing project-owned
`patch_init.h`.

Only two narrowly scoped fixes are applied in `src/SI4735.cpp`:

1. Assign the RDS Modified Julian Date directly from the decoded bitfield,
   avoiding the upstream uninitialized read and unnecessary bitwise OR.
2. Bound `removeUnwantedChar()` to the supplied buffer, handle null/empty input,
   always reserve the final byte for NUL termination, and interpret bytes as
   unsigned so extended character bytes are not converted to spaces.

No public API, command behavior, tuning logic, or patch payload is changed.

## Building

The ATS Mini build profiles reference this local library using the Arduino CLI
`dir:` dependency syntax. This requires Arduino CLI 1.3.0 or newer. The
repository CI pins Arduino CLI 1.6.1 for reproducible profile resolution.
