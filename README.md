# tundra-libtoa

Library of toa (*Tundra Oriented Art*), the pixel art format of Tundra OS. Its
design is in ADR-040 of [Tundra-OS](https://github.com/CarlosDZ/Tundra-OS).

A drawing is a palette, 8x8 tiles stored once and a map of those tiles; its
animations change cells of the map and palette entries. The library reads a
`.toa` in place, without allocating or copying: after `ttoa_open` has checked
it, every index in it is in range. It also compiles `.toas` sources, written by
hand, into `.toa` files; the `toa` command does it from the terminal. And it
reads, writes and builds into `.toa` the `.toap` files, the work files of the
editor Tessel, with their layers.

## Requirements

- tundra-libconf, which reads the `.toas`.
- wuffs, to build: its PNG decoder, compiled in, reads the pictures a `.toas`
  takes from PNG files.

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
| `ttoa_compile` | Compiles a `.toas` into a `.toa`, allocated; `0`, or `-1` with an error that names the line. A function of the caller reads the PNGs it names |
| `ttoa_step` | Applies a frame to a map and a palette of the caller, copies of `map` and `palette` at the start of an animation |
| `ttoa_paint` | Paints a map into a palette entry per pixel, `width` by `height` |
| `ttoa_tile`, `ttoa_pixel` | Inline: a tile, and the palette entry of one of its pixels |
| `ttoap_open`, `ttoap_size`, `ttoap_write` | The same for a `.toap` and its `struct ttoap` |
| `ttoap_build` | Builds a `.toap` that `ttoap_open` checked into a `.toa`, allocated; `0`, or `-1` with an error |
| `ttoap_map`, `ttoap_tile` | Inline: the map of a layer in a frame, `NULL` if the layer is empty there, and a tile |
| `ttoa_version` | Version of the library |

## The toa command

```
toa build pinguino.toas            # writes pinguino.toa next to it
toa build pinguino.toas -o x.toa
toa build pinguino.toap            # a .toap too: writes pinguino.toa
toa info pinguino.toa              # size, tiles, palette, animations
toa show pinguino.toa walk         # in frost, 8 columns by 4 rows
toa show foto.png 40 20            # a PNG or a JPEG too
toa --version
```

`toa show` draws a `.toa`, a PNG or a JPEG in tundra-frost, playing the
animation named, in the columns and rows given from the line of the cursor (8
by 4 for a drawing, 40 by 20 for an image), and leaves the cursor under it. It
decodes nothing: it tells the kind by the first bytes, and frost does the rest.
Out of frost it says so and exits with 1.

The PNGs of a source are found from its folder. The output is written whole or
not at all. Exits with 0; 2 for a source or a `.toa` that is not valid, or wrong
arguments; 1 for a file that cannot be read or written.

## The .toa format

Version 2, little-endian. A header of 24 bytes and then the sections, always in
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
| Palette | Each entry a fixed color, a terminal color (`color0` to `color15` of the theme) or a named color of the theme, with its alpha; those of the theme keep an RGB to be painted with when the theme lacks them. Entry 0 is transparent: it fills the edges of a drawing that does not measure multiples of 8, it is never painted and no frame changes it |
| Cell | Bits 0 to 13, the tile (1 to 16383); bit 14, flipped horizontally; bit 15, vertically. 0 is an empty cell |
| Frames | Each one holds what changes from the previous one; the first, from the map. An animation that loops has one more step: from its last frame back to its first, with a duration of 0 |
| Order | Animations, their frames and the frames' changes come one right after the other and cover their sections whole |
| Limits | 1 to 2048 pixels a side; 16383 tiles; 255 animations; 65535 frames; 1 to 65535 ms a frame; names of 1 to 31 bytes of `[A-Za-z0-9_.-]`, each animation with its own |

## The .toas source

The grammar of tundra-libconf (ADR-033 of Tundra-OS):

```
size = 16 16

palette {
	. = clear
	k = 101820
	a = accent ff9900
	t = color4 128 00ff00
}

base {
	row = .....kkkkkk.....
	# … one row per line, 16 in all
}

anim {
	name = walk
}

frame {
	ms = 120
	png = penguin.png
	at = 16 0
}

anim {
	name = blink
	loop = yes
}

frame {
	ms = 200
	set = a color1 bf616a
}
```

| Part | |
|------|-|
| `size` | Width and height in pixels |
| `palette` | A character per color: `clear` (entry 0), an RGB in 6 hex digits, `color0` to `color15`, or a named color of the theme; then an alpha of 0 to 255, 255 if none; then, for a color of the theme, the RGB it is painted with when the theme lacks it, and in a PNG. A word made only of hex digits is an RGB |
| `base`, `frame` | A whole picture: one `row` per line of pixels; a zone of a PNG as big as the drawing, `png` and `at` (its top left corner, `0 0` if none); or nothing, to repeat the previous picture (for the base, all clear). A `frame` has its `ms`, and `set` changes a color in that frame only, written as in the palette |
| PNG pixels | Alpha 0 is clear. Any other pixel takes the entry of its RGB, whatever its alpha: a fixed color by its own RGB, a color of the theme by the one written after it. An RGB out of the palette, or of two entries, is an error |
| `anim` | `name`, and `loop = yes` to repeat; without it, the last frame stays. Its frames are the `frame` blocks after it, up to the next `anim` |

The compiler picks the bits per pixel from the number of colors, stores each
distinct tile once, flipped ones included, and keeps in each frame only what
changes. Rows are up to 255 pixels, of `[A-Za-z0-9_.-]`, with up to 512 lines
with a value and 128 blocks per file: the limits of tundra-libconf.

## The .toap format

Version 1, little-endian, laid out as the `.toa`: a header of 48 bytes and then
the sections, always in this order, each padded with zeros to a multiple of 8
bytes. The file is exactly as long as they add up to.

| Section | Contents | Bytes |
|---------|----------|-------|
| Header | `"TOAP"`, format (`u8`) and a zero byte; colors, width, height, layers, animations, frames, ramps, references and names length (`u16`); palette changes, maps, tiles, ramp entries and text length (`u32`); 4 zero bytes | 48 |
| Palette | `struct ttoa_color` | 8 × colors |
| Layers | `struct ttoap_layer`: a name in the text and its flags | 8 × layers |
| Animations | `struct ttoa_anim` | 8 × animations |
| Frames | `struct ttoap_frame`: duration and palette changes | 8 × frames |
| Palette changes | `struct ttoa_palchg` | 12 × palette changes |
| Cels | For each frame, the map of each layer (`u32`, from 1; 0 if the layer is empty there) | 4 × frames × layers |
| Maps | A cell per tile of the drawing, row by row (`u32`) | 4 × cols × rows × maps |
| Tiles | From tile 1: a palette entry per pixel, row by row | 64 × tiles |
| Ramps | `struct ttoap_ramp`: a name in the text and its entries | 12 × ramps |
| Ramp entries | Palette entries (`u8`) | ramp entries |
| References | Paths of reference images, in the text (`u32`) | 4 × references |
| Names | As in the `.toa`: animations and colors of the theme | names length |
| Text | NUL-terminated UTF-8, one after another | text length |

| Rule | |
|------|-|
| Palette | 1 to 256 colors, as those of the `.toa`; entry 0 transparent |
| Cell | Bits 0 to 29, the tile; bit 30, flipped horizontally; bit 31, vertically. 0 is an empty cell |
| Layers | The first one is on top. Flags: 1, hidden; 2, locked |
| Frames | Frame 0 is the base, without duration or palette changes. Each animation takes its frames right after those of the previous one. The palette changes of a frame apply to the palette of the base, as `set` in a `.toas`, each entry once |
| Maps | A map may serve several cels |
| Text | Each 1 to 4095 bytes of UTF-8 without control characters; names of layers and ramps up to 63 |
| Limits | 1 to 2048 pixels a side; 1 to 256 layers; 255 animations; 65535 frames, the base included; 256 ramps of 1 to 256 entries; 256 references |

Built into a `.toa`, each pixel of a frame takes the first color that is not
transparent from the top layer down, hidden layers left out. The frames are then
compiled as those of a `.toas`: a `.toap` and a `.toas` of the same pictures
give the same `.toa`. Ramps, references and layer names stay in the `.toap`.

## Build and install

```
make
make check
make install
```

Installs `toa`, `libtundra-toa.so.0`, the `libtundra-toa.so` link and
`<tundra/toa.h>`. `make check` runs the unit tests with ASan and UBSan, a
program linked to the shared library and the list of exported symbols
(`tests/abi/symbols`). The unit tests also cut a `.toa` and a `.toap` at every
length and flip every bit of them, and change every byte of a `.toas` and of a
PNG: each one is opened, compiled or refused without reading outside its buffer.
`make fuzz` runs the reader and the builder of `.toap` under libFuzzer, built
with clang, for a minute (`FUZZ_TIME`), from a `.toap` of `tests/fuzz/seed.toas`. A shell
script runs the command.

A built checkout of tundra-libconf next to this one, `../tundra-libconf`, is
used instead of the installed library. wuffs is included as `<wuffs-v0.4.c>`.

The soname changes when a released function or struct does.

## License

GPL-3.0-or-later.
