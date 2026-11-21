# tundra-libtoa

Library of toa (*Tundra Oriented Art*), the pixel art format of Tundra OS. Its
design is in ADR-040 of [Tundra-OS](https://github.com/CarlosDZ/Tundra-OS).

A drawing is a palette, 8x8 tiles stored once and a map of those tiles; its
animations change cells of the map and palette entries. The library reads a
`.toa` in place, without allocating or copying: after `ttoa_open` has checked
it, every index in it is in range.

## Usage

```c
#include <tundra/toa.h>

struct ttoa t;

/* buf: the whole file, aligned to 8 bytes (mmap, malloc) */
if (ttoa_open(buf, len, &t) < 0)
	fprintf(stderr, "%s\n", t.err);
```

Link with `-ltundra-toa`.

| Function | What it does |
|----------|--------------|
| `ttoa_open` | Checks a whole `.toa` and points a `struct ttoa` into it; `0`, or `-1` with `err` |
| `ttoa_size` | Bytes of the `.toa` of a `struct ttoa` |
| `ttoa_write` | Writes a `struct ttoa`, its sections in arrays of the caller, and checks the result as `ttoa_open` does |
| `ttoa_tile`, `ttoa_pixel` | Inline: a tile, and the palette entry of one of its pixels |
| `ttoa_version` | Version of the library |

## The .toa format

Version 1, little-endian. A header of 24 bytes and then the sections, always in
this order, each padded with zeros to a multiple of 8 bytes. Their sizes follow
from the header, and the file is exactly as long as they add up to.

| Section | Contents | Bytes |
|---------|----------|-------|
| Header | `"TOA"`, format, bpp and animations (`u8`); width, height, tiles, frames and names length (`u16`); cell changes and palette changes (`u32`) | 24 |
| Palette | `struct ttoa_color` | 8 × 2^bpp |
| Tiles | From tile 1: 8 rows of `bpp` bytes, the leftmost pixel in the high bits | 8 × bpp × tiles |
| Map | A cell per tile of the drawing, row by row (`u16`) | 2 × cols × rows |
| Animations | `struct ttoa_anim` | 8 × animations |
| Frames | `struct ttoa_frame` | 16 × frames |
| Cell changes | `struct ttoa_cellchg` | 4 × cell changes |
| Palette changes | `struct ttoa_palchg` | 12 × palette changes |
| Names | NUL-terminated, one after another | names length |

| Rule | |
|------|-|
| Bits per pixel | 1, 2, 4 or 8; the palette has 2^bpp entries |
| Palette | Each entry a fixed color, a terminal color (`color0` to `color15` of the theme) or a named color of the theme, with its alpha. Entry 0 is transparent: it fills the edges of a drawing that does not measure multiples of 8, it is never painted and no frame changes it |
| Cell | Bits 0 to 13, the tile (1 to 16383); bit 14, flipped horizontally; bit 15, vertically. 0 is an empty cell |
| Frames | Each one holds what changes from the previous one; the first, from the map. An animation that loops has one more step: from its last frame back to its first, with a duration of 0 |
| Order | Animations, their frames and the frames' changes come one right after the other and cover their sections whole |
| Limits | 1 to 2048 pixels a side; 16383 tiles; 255 animations; 65535 frames; 1 to 65535 ms a frame; names of 1 to 31 bytes of `[A-Za-z0-9_.-]`, each animation with its own |

## Build and install

```
make
make check
make install
```

Installs `libtundra-toa.so.0`, the `libtundra-toa.so` link and
`<tundra/toa.h>`. `make check` runs the unit tests with ASan and UBSan, a
program linked to the shared library and the list of exported symbols
(`tests/abi/symbols`). The unit tests also cut the file at every length and
flip every bit of it: each one is opened or refused without reading outside the
buffer.

The soname changes when a released function or struct does.

## License

GPL-3.0-or-later.
