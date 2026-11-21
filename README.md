# tundra-libtoa

Library of toa (*Tundra Oriented Art*), the pixel art format of Tundra OS. Its
design is in ADR-040 of [Tundra-OS](https://github.com/CarlosDZ/Tundra-OS).

## Usage

```c
#include <tundra/toa.h>
```

Link with `-ltundra-toa`.

| Function | What it does |
|----------|--------------|
| `ttoa_version` | Version of the library |

## Build and install

```
make
make check
make install
```

Installs `libtundra-toa.so.0`, the `libtundra-toa.so` link and
`<tundra/toa.h>`. `make check` runs the unit tests with ASan and UBSan, a
program linked to the shared library and the list of exported symbols
(`tests/abi/symbols`).

The soname changes when a released function or struct does.

## License

GPL-3.0-or-later.
