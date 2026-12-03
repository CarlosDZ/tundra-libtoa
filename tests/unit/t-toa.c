#include "frame.c"
#include "test.h"
#include "toa.c"

#include <stdlib.h>

static const struct ttoa_color palette[4] = {
    {0},
    {TTOA_FIXED, 255, 0x12, 0x34, 0x56, 0, 0},
    {TTOA_TERMINAL, 128, 0x5e, 0x81, 0xac, 0, 4},
    {TTOA_NAMED, 255, 0x88, 0xc0, 0xd0, 0, 0},
};
static const char names[] = "accent\0idle\0walk";
static uint8_t tiles[3][16];
static const uint16_t map[4] = {1, 2 | TTOA_CELL_HFLIP, 0, 3 | TTOA_CELL_VFLIP};
static const struct ttoa_anim anims[2] = {
    {7, TTOA_LOOP, 0, 2},
    {12, 0, 3, 1},
};
static const struct ttoa_frame frames[4] = {
    {100, 0, 1, 0, 0},
    {150, 1, 1, 1, 0},
    {0, 1, 1, 2, 1},
    {200, 0, 2, 3, 2},
};
static const struct ttoa_cellchg cellchg[5] = {
    {0, 2}, {2, 1}, {2, 0}, {1, 3}, {3, 1 | TTOA_CELL_HFLIP},
};
static const struct ttoa_palchg palchg[2] = {
    {1, 0, {TTOA_FIXED, 255, 0xff, 0, 0, 0, 0}},
    {1, 0, {TTOA_FIXED, 255, 0x12, 0x34, 0x56, 0, 0}},
};

static struct ttoa sample(void) {
	struct ttoa t = {
	    .bpp = 2,
	    .width = 10,
	    .height = 9,
	    .ntiles = 3,
	    .nanims = 2,
	    .nframes = 4,
	    .ncellchg = 5,
	    .npalchg = 2,
	    .names_len = sizeof(names),
	    .palette = palette,
	    .tiles = tiles[0],
	    .map = map,
	    .anims = anims,
	    .frames = frames,
	    .cellchg = cellchg,
	    .palchg = palchg,
	    .names = names,
	};
	return t;
}

static uint8_t *good;
static size_t good_len;
static struct ttoa s;

static size_t at(const void *p) { return (size_t)((const uint8_t *)p - good); }

static uint8_t *copy(void) {
	uint8_t *b = malloc(good_len);

	memcpy(b, good, good_len);
	return b;
}

static void w16(uint8_t *b, size_t off, uint16_t v) { memcpy(b + off, &v, 2); }

static int opens(uint8_t *b) {
	struct ttoa t;
	int r = ttoa_open(b, good_len, &t);

	if (r < 0 && !t.err[0])
		r = -2;
	free(b);
	return r;
}

static void test_roundtrip(void) {
	struct ttoa t = sample();

	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 16; j++)
			tiles[i][j] = (uint8_t)(i * 16 + j + 1);
	good_len = ttoa_size(&t);
	CHECK(good_len == 264, "the size adds up the padded sections");
	good = malloc(good_len);
	CHECK(ttoa_write(&t, good, good_len) == 0, "the sample is written");
	CHECK(ttoa_open(good, good_len, &s) == 0, "and opened");
	if (!s.palette) {
		printf("# %s%s\n", t.err, s.err);
		exit(test_summary());
	}
	CHECK(s.bpp == 2 && s.width == 10 && s.height == 9 && s.cols == 2 &&
	          s.rows == 2 && s.ntiles == 3 && s.nanims == 2 && s.nframes == 4 &&
	          s.ncellchg == 5 && s.npalchg == 2 && s.names_len == sizeof(names),
	      "the counts come back");
	CHECK(!memcmp(s.palette, palette, sizeof(palette)) &&
	          !memcmp(s.tiles, tiles, sizeof(tiles)) &&
	          !memcmp(s.map, map, sizeof(map)) &&
	          !memcmp(s.anims, anims, sizeof(anims)) &&
	          !memcmp(s.frames, frames, sizeof(frames)) &&
	          !memcmp(s.cellchg, cellchg, sizeof(cellchg)) &&
	          !memcmp(s.palchg, palchg, sizeof(palchg)) &&
	          !memcmp(s.names, names, sizeof(names)),
	      "every section comes back");
	CHECK(at(s.palette) == 24 && at(s.tiles) == 56 && at(s.map) == 104 &&
	          at(s.anims) == 112 && at(s.frames) == 128 &&
	          at(s.cellchg) == 192 && at(s.palchg) == 216 && at(s.names) == 240,
	      "the sections point into the buffer, at their offsets");
	CHECK(ttoa_tile(&s, 2) == good + 56 + 16, "ttoa_tile finds tile 2");
}

static void test_pixel(void) {
	static const uint8_t t1[8] = {0x80, 0x01};
	static const uint8_t t2[16] = {0xe4, 0, 0x40};
	static const uint8_t t4[32] = {0x12, 0, 0, 0, 0xf0};
	static const uint8_t t8[64] = {7, 0, 0, 0, 0, 0, 0, 9};

	CHECK(ttoa_pixel(t1, 1, 0, 0) == 1 && ttoa_pixel(t1, 1, 1, 0) == 0 &&
	          ttoa_pixel(t1, 1, 7, 1) == 1,
	      "1 bit: the leftmost pixel in the high bit");
	CHECK(ttoa_pixel(t2, 2, 0, 0) == 3 && ttoa_pixel(t2, 2, 3, 0) == 0 &&
	          ttoa_pixel(t2, 2, 0, 1) == 1,
	      "2 bits: four pixels per byte, two bytes per row");
	CHECK(ttoa_pixel(t4, 4, 0, 0) == 1 && ttoa_pixel(t4, 4, 1, 0) == 2 &&
	          ttoa_pixel(t4, 4, 0, 1) == 15,
	      "4 bits: two pixels per byte");
	CHECK(ttoa_pixel(t8, 8, 0, 0) == 7 && ttoa_pixel(t8, 8, 7, 0) == 9,
	      "8 bits: a byte per pixel");
}

static void test_broken(void) {
	uint8_t *b;

	b = copy();
	b[0] = 'X';
	CHECK(opens(b) == -1, "a wrong signature is refused");
	b = copy();
	b[3] = 1;
	CHECK(opens(b) == -1,
	      "format 1, without the RGB of theme colors, is refused");
	b = copy();
	b[3] = 3;
	CHECK(opens(b) == -1, "and so is an unknown one");
	b = copy();
	b[4] = 3;
	CHECK(opens(b) == -1, "3 bits per pixel are refused");
	b = copy();
	w16(b, 6, 0);
	CHECK(opens(b) == -1, "a width of 0 is refused");
	b = copy();
	w16(b, 8, 2049);
	CHECK(opens(b) == -1, "a height over 2048 is refused");
	b = copy();
	b[at(s.names) + sizeof(names)] = 1;
	CHECK(opens(b) == -1, "padding that is not zero is refused");
	b = copy();
	b[at(s.palette)] = 1;
	CHECK(opens(b) == -1, "a palette entry 0 that is not clear is refused");
	b = copy();
	w16(b, at(&s.palette[2].ref), 16);
	CHECK(opens(b) == -1, "a terminal color past color15 is refused");
	b = copy();
	w16(b, at(&s.palette[3].ref), 3);
	CHECK(opens(b) == -1, "a name offset inside a name is refused");
	b = copy();
	w16(b, at(&s.palette[3].ref), sizeof(names));
	CHECK(opens(b) == -1, "a name offset past the names is refused");
	b = copy();
	b[at(&s.palette[1]) + 5] = 1;
	CHECK(opens(b) == -1, "a reserved byte that is not zero is refused");
	b = copy();
	w16(b, at(&s.map[0]), 4);
	CHECK(opens(b) == -1, "a cell with a tile past the last is refused");
	b = copy();
	w16(b, at(&s.map[2]), TTOA_CELL_HFLIP);
	CHECK(opens(b) == -1, "an empty cell with a flip is refused");
	b = copy();
	b[at(s.names) + sizeof(names) - 1] = 'x';
	CHECK(opens(b) == -1, "names without their final NUL are refused");
	b = copy();
	b[at(s.names) + 2] = ' ';
	CHECK(opens(b) == -1, "a name with a space is refused");
	b = copy();
	b[at(s.names) + 7] = '\0';
	CHECK(opens(b) == -1, "an empty name is refused");
	b = copy();
	w16(b, at(&s.anims[1].name), 7);
	CHECK(opens(b) == -1, "two animations with one name are refused");
	b = copy();
	w16(b, at(&s.anims[0].flags), 2);
	CHECK(opens(b) == -1, "unknown animation flags are refused");
	b = copy();
	w16(b, at(&s.anims[1].first), 2);
	CHECK(opens(b) == -1, "animations whose frames overlap are refused");
	b = copy();
	w16(b, at(&s.anims[1].nframes), 2);
	CHECK(opens(b) == -1, "an animation past the last frame is refused");
	b = copy();
	w16(b, at(&s.frames[1].duration), 0);
	CHECK(opens(b) == -1, "a frame of 0 ms is refused");
	b = copy();
	w16(b, at(&s.frames[2].duration), 10);
	CHECK(opens(b) == -1, "a loop step with a duration is refused");
	b = copy();
	w16(b, at(&s.frames[3].ncell), 3);
	CHECK(opens(b) == -1, "a frame past the last cell change is refused");
	b = copy();
	w16(b, at(&s.frames[1].pal_first), 1);
	CHECK(opens(b) == -1, "palette changes out of order are refused");
	b = copy();
	w16(b, at(&s.cellchg[0].cell), 4);
	CHECK(opens(b) == -1, "a change to a cell past the map is refused");
	b = copy();
	w16(b, at(&s.palchg[0].entry), 0);
	CHECK(opens(b) == -1, "a change to palette entry 0 is refused");
	b = copy();
	w16(b, at(&s.palchg[1].entry), 4);
	CHECK(opens(b) == -1, "a change past the palette is refused");
}

static void test_bounds(void) {
	int cut = 0, opened = 0, refused = 0;
	struct ttoa t;

	for (size_t n = 0; n < good_len; n++) {
		uint8_t *b = malloc(n ? n : 1);

		memcpy(b, good, n);
		cut += ttoa_open(b, n, &t) == -1;
		free(b);
	}
	CHECK(cut == (int)good_len, "every cut of the file is refused");
	for (size_t i = 0; i < good_len; i++)
		for (int bit = 0; bit < 8; bit++) {
			uint8_t *b = copy();

			b[i] ^= (uint8_t)(1u << bit);
			if (opens(b) == 0)
				opened++;
			else
				refused++;
		}
	CHECK(refused > 0 && opened + refused == (int)good_len * 8,
	      "a bit flipped anywhere is opened or refused inside the buffer");

	uint8_t *b = malloc(good_len + 1);

	memcpy(b + 1, good, good_len);
	CHECK(ttoa_open(b + 1, good_len, &t) == -1 && t.err[0],
	      "a buffer not aligned to 8 bytes is refused");
	free(b);
}

static void test_write(void) {
	struct ttoa t = sample();
	uint8_t *b = malloc(good_len + 16);
	uint16_t bad[4] = {1, 2, 0, 4};
	struct ttoa_frame more[5];

	CHECK(ttoa_write(&t, b, good_len - 1) == -1 && t.err[0],
	      "a buffer too small is refused");
	CHECK(ttoa_write(&t, b, good_len) == 0 && !memcmp(b, good, good_len),
	      "writing again gives the same bytes");
	t.map = bad;
	CHECK(ttoa_write(&t, b, good_len) == -1 &&
	          strstr(t.err, "map cell 3") != NULL,
	      "an invalid drawing is not written, and says why");
	t = sample();
	t.bpp = 3;
	CHECK(ttoa_size(&t) == 0, "the size of a drawing out of the limits is 0");
	t = sample();
	memcpy(more, frames, sizeof(frames));
	more[4] = (struct ttoa_frame){10, 0, 0, 5, 2};
	t.frames = more;
	t.nframes = 5;
	CHECK(ttoa_size(&t) == good_len + 16 &&
	          ttoa_write(&t, b, good_len + 16) == -1 &&
	          strstr(t.err, "frames outside") != NULL,
	      "a frame outside the animations is not written");
	free(b);
}

static void test_frames(void) {
	uint16_t m[4];
	struct ttoa_color pal[4];
	uint8_t idx[90];

	memcpy(m, s.map, sizeof(m));
	memcpy(pal, s.palette, sizeof(pal));
	ttoa_paint(&s, m, idx);
	CHECK(idx[3] == 1 && idx[7] == 2 && idx[8] == 2 && idx[9] == 0 &&
	          idx[80] == 0 && idx[87] == 0 && idx[88] == 0 && idx[89] == 2,
	      "paint gives each pixel its entry, flipped where the map says");
	ttoa_step(&s, 0, m, pal);
	ttoa_step(&s, 1, m, pal);
	CHECK(m[0] == 2 && m[2] == 1 && pal[1].r == 0xff && pal[1].b == 0,
	      "step applies the cells and the colors of a frame");
	ttoa_step(&s, 2, m, pal);
	CHECK(m[2] == 0 && !memcmp(&pal[1], &s.palette[1], sizeof(pal[1])),
	      "the step back of a loop leaves the first frame again");
	memcpy(m, s.map, sizeof(m));
	ttoa_step(&s, s.anims[1].first, m, pal);
	ttoa_paint(&s, m, idx);
	CHECK(idx[9] == 2 && idx[88] == 2 && idx[89] == 0 && idx[3] == 1,
	      "a frame of another animation paints from the map it leaves");
}

int main(void) {
	test_roundtrip();
	test_frames();
	test_pixel();
	test_broken();
	test_bounds();
	test_write();
	free(good);
	return test_summary();
}
