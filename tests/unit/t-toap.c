#include "compile.c"
#include "png.c"
#include "test.h"
#include "toa.c"
#include "toap.c"

#include <stdlib.h>

static const struct ttoa_color palette[4] = {
    {0},
    {TTOA_FIXED, 255, 0x12, 0x34, 0x56, 0, 0},
    {TTOA_NAMED, 255, 0x88, 0xc0, 0xd0, 0, 0},
    {TTOA_TERMINAL, 128, 0x5e, 0x81, 0xac, 0, 4},
};
static const char names[] = "accent\0walk\0blink";
static const char text[] = "L\xc3\xadnea\0Fondo\0Piel\0refs/gato.png";
static const struct ttoap_layer layers[2] = {{0, 0}, {7, TTOAP_HIDDEN}};
static const struct ttoa_anim anims[2] = {
    {7, TTOA_LOOP, 1, 2},
    {12, 0, 3, 1},
};
static const struct ttoap_frame frames[4] = {
    {0, 0, 0},
    {100, 1, 0},
    {150, 0, 1},
    {200, 1, 1},
};
static const struct ttoa_palchg palchg[2] = {
    {1, 0, {TTOA_FIXED, 255, 0xff, 0, 0, 0, 0}},
    {2, 0, {TTOA_NAMED, 128, 0xff, 0x99, 0, 0, 0}},
};
static const uint32_t cels[8] = {1, 2, 3, 2, 1, 0, 3, 2};
static const uint32_t maps[12] = {
    1, 2 | TTOAP_CELL_HFLIP, 0, 3 | TTOAP_CELL_VFLIP, 0, 0, 0, 1, 2, 0, 0, 0,
};
static uint8_t tiles[3][64];
static const struct ttoap_ramp ramps[1] = {{13, 0, 3}};
static const uint8_t ramp_entries[3] = {1, 2, 3};
static const uint32_t refs[1] = {18};

static struct ttoap sample(void) {
	struct ttoap p = {
	    .width = 10,
	    .height = 9,
	    .npal = 4,
	    .nlayers = 2,
	    .nanims = 2,
	    .nframes = 4,
	    .nramps = 1,
	    .nrefs = 1,
	    .npalchg = 2,
	    .nmaps = 3,
	    .ntiles = 3,
	    .nramp_entries = 3,
	    .names_len = sizeof(names),
	    .text_len = sizeof(text),
	    .palette = palette,
	    .layers = layers,
	    .anims = anims,
	    .frames = frames,
	    .palchg = palchg,
	    .cels = cels,
	    .maps = maps,
	    .tiles = tiles[0],
	    .ramps = ramps,
	    .ramp_entries = ramp_entries,
	    .refs = refs,
	    .names = names,
	    .text = text,
	};
	return p;
}

static uint8_t *good, *bad;
static size_t good_len;
static struct ttoap s;

static size_t at(const void *field) {
	return (size_t)((const uint8_t *)field - good);
}

static int refused_n(size_t off, uint32_t v, int n, const char *want) {
	struct ttoap t;

	memcpy(bad, good, good_len);
	for (int i = 0; i < n; i++)
		bad[off + (size_t)i] = (uint8_t)(v >> (8 * i));
	if (ttoap_open(bad, good_len, &t) == 0 || !strstr(t.err, want) ||
	    t.palette) {
		printf("#   got '%s', want '%s'\n", t.err, want);
		return 0;
	}
	return 1;
}

static int refused(size_t off, uint8_t v, const char *want) {
	return refused_n(off, v, 1, want);
}

static int refused_bytes(size_t off, const char *bytes, const char *want) {
	struct ttoap t;

	memcpy(bad, good, good_len);
	memcpy(bad + off, bytes, strlen(bytes));
	return ttoap_open(bad, good_len, &t) < 0 && strstr(t.err, want);
}

static int written(struct ttoap *p, const char *want) {
	size_t n = ttoap_size(p);
	uint8_t *buf = n ? aligned_alloc(8, toa_pad8(n)) : NULL;
	int r = buf ? ttoap_write(p, buf, n) : -1;

	free(buf);
	if (!want)
		return r == 0;
	if (r == 0 || !strstr(p->err, want)) {
		printf("#   got '%s', want '%s'\n", r == 0 ? "" : p->err, want);
		return 0;
	}
	return 1;
}

static void reader(void) {
	CHECK(refused(0, 'X', "not a toap file"), "the magic is checked");
	CHECK(refused(4, 2, "format 2 not supported"), "an unknown format");
	CHECK(refused(5, 1, "reserved fields not zero") &&
	          refused(44, 1, "reserved fields not zero"),
	      "reserved fields of the header");
	CHECK(refused_n(8, 0, 2, "size out of 1 to 2048") &&
	          refused_n(10, 2049, 2, "size out of 1 to 2048"),
	      "a size of 0 or over 2048");
	CHECK(refused_n(6, 0, 2, "palette not 1 to 256") &&
	          refused_n(6, 257, 2, "palette not 1 to 256"),
	      "a palette of 0 or over 256 colors");
	CHECK(refused_n(12, 0, 2, "layers not 1 to 256") &&
	          refused_n(12, 257, 2, "layers not 1 to 256"),
	      "0 or over 256 layers");
	CHECK(refused_n(14, 256, 2, "more than 255 animations"),
	      "over 255 animations");
	CHECK(refused_n(16, 0, 2, "frames not 1 to 65535"),
	      "a drawing needs a base");
	CHECK(refused_n(18, 257, 2, "more than 256 ramps") &&
	          refused_n(20, 257, 2, "more than 256 references"),
	      "over 256 ramps or references");
	CHECK(refused_n(32, 0x40000000, 4, "more than 1073741823 tiles"),
	      "more tiles than a cell holds");
	CHECK(refused_n(28, 4, 4, "528 bytes, 544 expected"),
	      "the length follows from the header");

	struct ttoap t;
	CHECK(ttoap_open(good, good_len - 8, &t) < 0 &&
	          !strcmp(t.err, "520 bytes, 528 expected"),
	      "a file cut short");
	CHECK(ttoap_open(good, 47, &t) < 0 && !strcmp(t.err, "file too short"),
	      "a file shorter than the header");
	memcpy(bad + 8, good, good_len);
	CHECK(ttoap_open(bad + 1, good_len, &t) < 0 &&
	          !strcmp(t.err, "buffer not aligned to 8 bytes"),
	      "a buffer not aligned");
	CHECK(refused(at(s.ramps) + 12, 1, "padding not zero"), "padding is zero");

	CHECK(refused(at(s.names) + 17, 'x', "names not NUL-terminated") &&
	          refused(at(s.names), ' ', "name at 0: invalid character"),
	      "names follow the rules of the .toa");
	CHECK(refused(at(s.text) + 31, 'x', "text not NUL-terminated"),
	      "text ends with NUL");
	CHECK(refused(at(s.text), 0, "text at 0: not 1 to 4095 bytes"),
	      "no empty text");
	CHECK(refused(at(s.text) + 1, 0xff, "text at 0: not printable UTF-8") &&
	          refused(at(s.text) + 2, 'n', "text at 0: not printable UTF-8"),
	      "invalid or cut UTF-8");
	CHECK(refused(at(s.text) + 8, 0x01, "text at 7: not printable UTF-8") &&
	          refused_bytes(at(s.text) + 1, "\xc2\x85", "not printable") &&
	          refused(at(s.text) + 8, 0x7f, "not printable"),
	      "control characters");
	CHECK(refused_bytes(at(s.text) + 1, "\xc0\x80", "not printable") &&
	          refused_bytes(at(s.text) + 1, "\xed\xa0\x80", "not printable") &&
	          refused_bytes(at(s.text) + 1, "\xf4\x90\x80", "not printable"),
	      "overlong UTF-8, surrogates and past U+10FFFF");

	CHECK(refused(at(s.palette) + 1, 1, "palette entry 0 not transparent"),
	      "palette entry 0 is transparent");
	CHECK(refused(at(s.palette) + 8 + 5, 1, "palette entry 1: invalid color") &&
	          refused(at(s.palette) + 16 + 6, 1,
	                  "palette entry 2: invalid color") &&
	          refused(at(s.palette) + 24 + 6, 16,
	                  "palette entry 3: invalid color"),
	      "palette colors as in the .toa");

	CHECK(refused(at(s.layers), 1, "layer 0: invalid name") &&
	          refused(at(s.layers) + 8, 32, "layer 1: invalid name"),
	      "a layer name is a text of the file");
	CHECK(refused(at(s.layers) + 12, 4, "layer 1: unknown flags"),
	      "unknown layer flags");

	CHECK(refused(at(s.anims), 1, "animation 0: invalid name") &&
	          refused(at(s.anims) + 8, 7, "animation 1: repeated name"),
	      "animation names");
	CHECK(refused(at(s.anims) + 2, 2, "animation 0: unknown flags"),
	      "unknown animation flags");
	CHECK(refused(at(s.anims) + 4, 2, "animation 0: frames out of place") &&
	          refused(at(s.anims) + 6, 0, "animation 0: frames out of place") &&
	          refused(at(s.anims) + 6, 1, "animation 1: frames out of place") &&
	          refused(at(s.anims) + 14, 2, "animation 1: frames out of place"),
	      "animations take the frames after the base, in order");

	CHECK(refused(at(s.frames), 5, "frame 0: invalid duration") &&
	          refused(at(s.frames) + 8, 0, "frame 1: invalid duration"),
	      "the base has no duration, the frames have one");
	CHECK(refused(at(s.frames) + 2, 1, "the base changes palette entries"),
	      "the base changes no colors");
	CHECK(refused(at(s.frames) + 12, 1, "frame 1: changes out of place") &&
	          refused(at(s.frames) + 26, 2, "frame 3: changes out of place"),
	      "palette changes in order");
	CHECK(refused(at(s.frames) + 26, 0, "changes outside the frames"),
	      "every palette change in a frame");
	CHECK(
	    refused(at(s.palchg), 0, "palette change 0: invalid") &&
	        refused(at(s.palchg), 4, "palette change 0: invalid") &&
	        refused(at(s.palchg) + 2, 1, "palette change 0: invalid") &&
	        refused(at(s.palchg) + 12 + 4 + 5, 1, "palette change 1: invalid"),
	    "a palette change names an entry and a valid color");

	CHECK(refused(at(s.cels) + 20, 4, "cel 5: no such map"),
	      "a cel names a map of the file");
	CHECK(refused(at(s.maps), 4, "map cell 0: invalid value") &&
	          refused(at(s.maps) + 11, 0x40, "map cell 2: invalid value"),
	      "a map cell names a tile, and an empty one has no flips");
	CHECK(refused(at(s.tiles) + 128 + 5, 4, "tile 3: pixel out of the palette"),
	      "tile pixels are palette entries");

	CHECK(refused(at(s.ramps), 1, "ramp 0: invalid name"), "ramp names");
	CHECK(refused(at(s.ramps) + 4, 1, "ramp 0: entries out of place") &&
	          refused(at(s.ramps) + 8, 0, "ramp 0: entries out of place") &&
	          refused(at(s.ramps) + 8, 4, "ramp 0: entries out of place") &&
	          refused(at(s.ramps) + 8, 2, "ramp entries outside the ramps"),
	      "ramps take their entries in order");
	CHECK(refused(at(s.ramp_entries), 0, "ramp entry 0: not a palette color") &&
	          refused(at(s.ramp_entries) + 2, 4,
	                  "ramp entry 2: not a palette color"),
	      "a ramp holds colors of the palette");
	CHECK(refused(at(s.refs), 1, "reference 0: invalid path"),
	      "a reference is a text of the file");
}

static unsigned walk(const struct ttoap *t) {
	unsigned sum = 0;

	for (int f = 0; f < t->nframes; f++)
		for (int l = 0; l < t->nlayers; l++) {
			const uint32_t *m = ttoap_map(t, f, l);

			for (int c = 0; m && c < t->cols * t->rows; c++)
				if (m[c] & TTOAP_CELL_TILE)
					for (int i = 0; i < 64; i++)
						sum += ttoap_tile(t, m[c] & TTOAP_CELL_TILE)[i];
		}
	return sum;
}

static void bounds(void) {
	int cut = 0, opened = 0, refused = 0;
	struct ttoap t;

	for (size_t n = 0; n < good_len; n++) {
		uint8_t *b = malloc(n ? n : 1);

		memcpy(b, good, n);
		cut += ttoap_open(b, n, &t) == -1;
		free(b);
	}
	CHECK(cut == (int)good_len, "every cut of the file is refused");
	for (size_t i = 0; i < good_len * 8; i++) {
		uint8_t *b = malloc(good_len);

		memcpy(b, good, good_len);
		b[i / 8] ^= (uint8_t)(1u << i % 8);
		if (ttoap_open(b, good_len, &t) == 0) {
			void *toa = NULL;
			size_t toa_len;
			char e[TTOA_ERR_MAX];

			opened++;
			walk(&t);
			if (ttoap_build(&t, &toa, &toa_len, e) == 0) {
				struct ttoa o;

				if (ttoa_open(toa, toa_len, &o) < 0)
					refused = -1000000;
				free(toa);
			}
		} else {
			refused++;
		}
		free(b);
	}
	CHECK(refused > 0 && opened > 0 && opened + refused == (int)good_len * 8,
	      "a bit flipped anywhere is opened or refused inside the buffer, and "
	      "what opens builds a valid .toa");
}

static void writer(void) {
	struct ttoap p = sample();
	uint8_t *buf = aligned_alloc(8, 528);

	CHECK(ttoap_write(&p, buf, 520) < 0 &&
	          !strcmp(p.err, "buffer of 520 bytes, 528 needed"),
	      "a buffer too small");
	CHECK(ttoap_write(&p, buf + 4, 528) < 0 &&
	          !strcmp(p.err, "buffer not aligned to 8 bytes"),
	      "a buffer not aligned");
	p.refs = NULL;
	CHECK(ttoap_write(&p, buf, 528) < 0 && !strcmp(p.err, "section 10 missing"),
	      "a section missing");
	p = sample();
	p.width = 0;
	CHECK(ttoap_size(&p) == 0 && ttoap_write(&p, buf, 528) < 0 &&
	          !strcmp(p.err, "size out of 1 to 2048"),
	      "a size out of the limits");
	free(buf);

	static const char label63[] =
	    "123456789012345678901234567890123456789012345678901234567890123";
	static const char label64[] =
	    "1234567890123456789012345678901234567890123456789012345678901234";
	static const struct ttoap_layer one[1] = {{0, TTOAP_LOCKED}};
	static const uint32_t no_cel[1] = {0};
	p = (struct ttoap){
	    .width = 1,
	    .height = 1,
	    .npal = 1,
	    .nlayers = 1,
	    .nframes = 1,
	    .text_len = sizeof(label63),
	    .palette = palette,
	    .layers = one,
	    .frames = frames,
	    .cels = no_cel,
	    .text = label63,
	};
	CHECK(ttoap_size(&p) == 144 && written(&p, NULL),
	      "an empty drawing, with a layer name of 63 bytes");
	p.text_len = sizeof(label64);
	p.text = label64;
	CHECK(written(&p, "layer 0: invalid name"), "a layer name of 64 bytes");
	static const char penguin[] = "refs/\xf0\x9f\x90\xa7.png";
	static const uint32_t ref0[1] = {0};
	p.text_len = sizeof(penguin);
	p.text = penguin;
	p.nrefs = 1;
	p.refs = ref0;
	CHECK(written(&p, NULL), "a path with a 4-byte character");

	static const struct ttoap_frame frames5[5] = {
	    {0, 0, 0}, {100, 1, 0}, {150, 0, 1}, {200, 1, 1}, {10, 0, 2},
	};
	static const uint32_t cels10[10] = {0};
	p = sample();
	p.nframes = 5;
	p.frames = frames5;
	p.cels = cels10;
	CHECK(written(&p, "frames outside the animations"),
	      "a frame outside the animations");

	static const struct ttoap_frame twice[4] = {
	    {0, 0, 0}, {100, 2, 0}, {150, 0, 2}, {200, 0, 2}};
	static const struct ttoa_palchg same[2] = {
	    {1, 0, {TTOA_FIXED, 255, 0xff, 0, 0, 0, 0}},
	    {1, 0, {TTOA_FIXED, 255, 0, 0xff, 0, 0, 0}},
	};
	p = sample();
	p.frames = twice;
	p.palchg = same;
	CHECK(written(&p, "palette change 1: invalid"),
	      "an entry changed twice in a frame");
	p.frames = frames;
	CHECK(written(&p, NULL), "the same entry, changed in two frames");
}

#define W 10
#define H 9

static const char *const art[4][3][H] = {
    {
        {"kk........", "k.k.......", "..........", "....kkkk..", "....k..k..",
         "....kkkk..", "..........", "..........", "........kk"},
        {"aaaaaaaa..", "aaaaaaaa..", "ww........", "ww..wwww..", "..........",
         "..........", "aaaaaaaaaa", "aaaaaaaaaa", "wwwwwwwwww"},
        {"wwwwwwwwww", "wwwwwwwwww", "wwwwwwwwww", "wwwwwwwwww", "wwwwwwwwww",
         "wwwwwwwwww", "wwwwwwwwww", "wwwwwwwwww", "wwwwwwwwww"},
    },
    {
        {".kk.......", "k..k......", "..........", ".....kk...", "....k..k..",
         ".....kk...", "..........", "..........", "kk........"},
        {NULL},
        {NULL},
    },
    {{NULL}, {NULL}, {NULL}},
    {
        {NULL},
        {"a........a", ".a......a.", "..a....a..", "...a..a...", "....aa....",
         "...w..w...", "..w....w..", ".w......w.", "w........w"},
        {NULL},
    },
};

static uint32_t art_maps[16][4];
static uint8_t art_tiles[64][64];
static uint32_t art_nmaps, art_ntiles;

static uint32_t pack(const char *const rows[H], uint32_t flips) {
	uint32_t *m = art_maps[art_nmaps];

	for (int c = 0; c < 4; c++) {
		uint8_t b[64] = {0};
		int any = 0;

		for (int y = 0; y < 8; y++)
			for (int x = 0; x < 8; x++) {
				int px = c % 2 * 8 + x, py = c / 2 * 8 + y;
				int sx = flips & TTOAP_CELL_HFLIP ? 7 - x : x;
				int sy = flips & TTOAP_CELL_VFLIP ? 7 - y : y;
				char ch = px < W && py < H ? rows[py][px] : '.';
				uint8_t v = (uint8_t)(strchr(".kaw", ch) - ".kaw");

				b[sy * 8 + sx] = v;
				any |= v;
			}
		m[c] = 0;
		if (any) {
			memcpy(art_tiles[art_ntiles++], b, 64);
			m[c] = art_ntiles | flips;
		}
	}
	return ++art_nmaps;
}

static const char *const *const shown[4][3] = {
    {art[0][0], art[0][1], art[0][2]},
    {art[1][0], art[0][1], NULL},
    {art[1][0], art[0][1], NULL},
    {NULL, art[3][1], art[0][2]},
};

static char merged(int f, int y, int x, int sketch) {
	for (int l = 0; l < 3; l++)
		if (shown[f][l] && (l < 2 || sketch) && shown[f][l][y][x] != '.')
			return shown[f][l][y][x];
	return '.';
}

static size_t src_of(char *out, int sketch) {
	static const char *const head[4] = {
	    "size = 10 9\npalette {\n\t. = clear\n\tk = 101820\n"
	    "\ta = accent ff9900\n\tw = color7 128 eeeeee\n}\nbase {\n",
	    "anim {\n\tname = walk\n\tloop = yes\n}\nframe {\n\tms = 100\n",
	    "frame {\n\tms = 50\n\tset = k ff0000\n",
	    "anim {\n\tname = blink\n}\nframe {\n\tms = 200\n"
	    "\tset = a color1 bf616a\n",
	};
	size_t n = 0;

	for (int f = 0; f < 4; f++) {
		n += (size_t)sprintf(out + n, "%s", head[f]);
		for (int y = 0; f != 2 && y < H; y++) {
			n += (size_t)sprintf(out + n, "\trow = ");
			for (int x = 0; x < W; x++)
				out[n++] = merged(f, y, x, sketch);
			out[n++] = '\n';
		}
		n += (size_t)sprintf(out + n, "}\n");
	}
	return n;
}

static void builder(void) {
	static const char bnames[] = "walk\0blink\0accent";
	static const char btext[] = "Line\0Fill\0Sketch";
	static const struct ttoa_color bpal[4] = {
	    {0},
	    {TTOA_FIXED, 255, 0x10, 0x18, 0x20, 0, 0},
	    {TTOA_NAMED, 255, 0xff, 0x99, 0x00, 0, 11},
	    {TTOA_TERMINAL, 128, 0xee, 0xee, 0xee, 0, 7},
	};
	static struct ttoap_layer blayers[3] = {
	    {0, 0}, {5, TTOAP_LOCKED}, {10, TTOAP_HIDDEN}};
	static const struct ttoa_anim banims[2] = {
	    {0, TTOA_LOOP, 1, 2},
	    {5, 0, 3, 1},
	};
	static const struct ttoap_frame bframes[4] = {
	    {0, 0, 0}, {100, 0, 0}, {50, 1, 0}, {200, 1, 1}};
	static const struct ttoa_palchg bpalchg[2] = {
	    {1, 0, {TTOA_FIXED, 255, 0xff, 0, 0, 0, 0}},
	    {2, 0, {TTOA_TERMINAL, 255, 0xbf, 0x61, 0x6a, 0, 1}},
	};
	uint32_t bcels[4][3];
	static char src[4096];
	void *a = NULL, *b = NULL, *buf;
	size_t alen = 0, blen = 0, n;
	struct ttoap p, o;
	char e[TTOA_ERR_MAX];

	bcels[0][0] = pack(art[0][0], 0);
	bcels[0][1] = pack(art[0][1], TTOAP_CELL_HFLIP);
	bcels[0][2] = pack(art[0][2], TTOAP_CELL_VFLIP);
	bcels[1][0] = pack(art[1][0], TTOAP_CELL_HFLIP | TTOAP_CELL_VFLIP);
	bcels[1][1] = bcels[0][1];
	bcels[1][2] = 0;
	memcpy(bcels[2], bcels[1], sizeof(bcels[1]));
	bcels[3][0] = 0;
	bcels[3][1] = pack(art[3][1], 0);
	bcels[3][2] = bcels[0][2];
	p = (struct ttoap){
	    .width = W,
	    .height = H,
	    .npal = 4,
	    .nlayers = 3,
	    .nanims = 2,
	    .nframes = 4,
	    .npalchg = 2,
	    .nmaps = art_nmaps,
	    .ntiles = art_ntiles,
	    .names_len = sizeof(bnames),
	    .text_len = sizeof(btext),
	    .palette = bpal,
	    .layers = blayers,
	    .anims = banims,
	    .frames = bframes,
	    .palchg = bpalchg,
	    .cels = bcels[0],
	    .maps = art_maps[0],
	    .tiles = art_tiles[0],
	    .names = bnames,
	    .text = btext,
	};
	n = ttoap_size(&p);
	buf = aligned_alloc(8, n);
	CHECK(ttoap_write(&p, buf, n) == 0 && ttoap_open(buf, n, &o) == 0,
	      "a drawing in layers, flipped tiles and shared maps is written");
	n = src_of(src, 0);
	CHECK(ttoa_compile(src, n, NULL, NULL, &a, &alen, e) == 0 &&
	          ttoap_build(&o, &b, &blen, e) == 0 && alen == blen &&
	          !memcmp(a, b, alen),
	      "it builds into the same .toa as a .toas of its pictures merged");
	free(a);
	free(b);
	free(buf);

	blayers[2].flags = 0;
	n = ttoap_size(&p);
	buf = aligned_alloc(8, n);
	CHECK(ttoap_write(&p, buf, n) == 0 && ttoap_open(buf, n, &o) == 0 &&
	          ttoa_compile(src, src_of(src, 1), NULL, NULL, &a, &alen, e) ==
	              0 &&
	          ttoap_build(&o, &b, &blen, e) == 0 && alen == blen &&
	          !memcmp(a, b, alen),
	      "a hidden layer is left out, and shows when it is not hidden");
	free(a);
	free(b);
	free(buf);
}

static void build_limits(void) {
	enum { SIDE = 1024, CELLS = SIDE / 8 * (SIDE / 8) };
	static const char ltext[] = "Layer";
	static const struct ttoap_layer layer = {0, 0};
	static const struct ttoa_color lpal[2] = {{0},
	                                          {TTOA_FIXED, 255, 1, 2, 3, 0, 0}};
	static const struct ttoap_frame base = {0, 0, 0};
	uint32_t *lmaps = malloc(CELLS * sizeof(*lmaps)), cel = 1;
	uint8_t *ltiles = calloc(CELLS, 64);
	void *buf, *toa = NULL;
	size_t n, toa_len;
	struct ttoap p, o;
	char e[TTOA_ERR_MAX];

	for (uint32_t i = 0; i < CELLS; i++) {
		uint8_t *t = ltiles + (size_t)i * 64;

		t[0] = 1;
		for (int bit = 0; bit < 14; bit++)
			t[9 + bit] = (uint8_t)(i >> bit & 1);
		lmaps[i] = i + 1;
	}
	p = (struct ttoap){
	    .width = SIDE,
	    .height = SIDE,
	    .npal = 2,
	    .nlayers = 1,
	    .nframes = 1,
	    .nmaps = 1,
	    .ntiles = CELLS,
	    .text_len = sizeof(ltext),
	    .palette = lpal,
	    .layers = &layer,
	    .frames = &base,
	    .cels = &cel,
	    .maps = lmaps,
	    .tiles = ltiles,
	    .text = ltext,
	};
	n = ttoap_size(&p);
	buf = aligned_alloc(8, n);
	CHECK(ttoap_write(&p, buf, n) == 0 && ttoap_open(buf, n, &o) == 0 &&
	          ttoap_build(&o, &toa, &toa_len, e) < 0 &&
	          !strcmp(e, "more than 16383 distinct tiles"),
	      "more distinct tiles than a .toa holds");
	free(buf);
	free(lmaps);
	free(ltiles);

	enum { HALF = 32767, ALL = 1 + 2 * HALF };
	static const struct ttoa_anim two[2] = {
	    {0, TTOA_LOOP, 1, HALF},
	    {2, TTOA_LOOP, 1 + HALF, HALF},
	};
	struct ttoap_frame *fr = calloc(ALL, sizeof(*fr));
	uint32_t *cels = calloc(ALL, sizeof(*cels));

	for (int k = 1; k < ALL; k++)
		fr[k].duration = 10;
	p = (struct ttoap){
	    .width = 8,
	    .height = 8,
	    .npal = 2,
	    .nlayers = 1,
	    .nanims = 2,
	    .nframes = ALL,
	    .names_len = 4,
	    .text_len = sizeof(ltext),
	    .palette = lpal,
	    .layers = &layer,
	    .anims = two,
	    .frames = fr,
	    .cels = cels,
	    .names = "a\0b",
	    .text = ltext,
	};
	n = ttoap_size(&p);
	buf = aligned_alloc(8, n);
	CHECK(ttoap_write(&p, buf, n) == 0 && ttoap_open(buf, n, &o) == 0 &&
	          ttoap_build(&o, &toa, &toa_len, e) < 0 &&
	          !strcmp(e, "more than 65535 frames"),
	      "more frames than a .toa holds, with the steps back of the loops");
	free(buf);
	free(fr);
	free(cels);
}

int main(void) {
	struct ttoap p = sample();

	for (int t = 0; t < 3; t++)
		for (int i = 0; i < 64; i++)
			tiles[t][i] = (uint8_t)((t + i) % 4);
	good_len = ttoap_size(&p);
	good = aligned_alloc(8, good_len);
	bad = aligned_alloc(8, good_len + 8);
	CHECK(good_len == 528 && ttoap_write(&p, good, good_len) == 0,
	      "a drawing is written");
	CHECK(ttoap_open(good, good_len, &s) == 0, "and opened");
	CHECK(s.width == 10 && s.height == 9 && s.cols == 2 && s.rows == 2 &&
	          s.npal == 4 && s.nlayers == 2 && s.nanims == 2 &&
	          s.nframes == 4 && s.nmaps == 3 && s.ntiles == 3 &&
	          s.nramps == 1 && s.nrefs == 1 && s.npalchg == 2 &&
	          s.nramp_entries == 3,
	      "with its header");
	CHECK(!memcmp(s.palette, palette, sizeof(palette)) &&
	          !memcmp(s.cels, cels, sizeof(cels)) &&
	          !memcmp(s.maps, maps, sizeof(maps)) &&
	          !memcmp(s.tiles, tiles, sizeof(tiles)) &&
	          !memcmp(s.palchg, palchg, sizeof(palchg)),
	      "its sections");
	CHECK(!strcmp(s.text + s.layers[0].name, "L\xc3\xadnea") &&
	          s.layers[1].flags == TTOAP_HIDDEN &&
	          !strcmp(s.text + s.ramps[0].name, "Piel") &&
	          !strcmp(s.text + s.refs[0], "refs/gato.png") &&
	          !strcmp(s.names + s.anims[1].name, "blink"),
	      "and its texts");
	CHECK(ttoap_map(&s, 0, 1) == s.maps + 4 && ttoap_map(&s, 2, 0) == s.maps &&
	          ttoap_map(&s, 2, 1) == NULL && ttoap_tile(&s, 2) == s.tiles + 64,
	      "ttoap_map and ttoap_tile find a cel and a tile");
	reader();
	bounds();
	writer();
	builder();
	build_limits();
	free(good);
	free(bad);
	return test_summary();
}
