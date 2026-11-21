#include "compile.c"
#include "test.h"
#include "toa.c"

static const char *tile_p[8] = {
    "k.......", "kk......", "kkk.....", "kkkk....",
    "kkkkk...", "kkkkkk..", "kkkkkkk.", "kkkkkkkw",
};

static char base_rows[9][25];

static void make_rows(void) {
	for (int y = 0; y < 8; y++)
		for (int x = 0; x < 8; x++) {
			base_rows[y][x] = tile_p[y][x];
			base_rows[y][8 + x] = tile_p[y][7 - x];
			base_rows[y][16 + x] = tile_p[7 - y][x];
		}
	memcpy(base_rows[8], "at......................", 25);
}

static char src[8192];
static size_t src_len;
static char err[TTOA_ERR_MAX];

static void add(const char *s) {
	size_t n = strlen(s);

	memcpy(src + src_len, s, n + 1);
	src_len += n;
}

static void add_rows(void) {
	for (int y = 0; y < 9; y++) {
		add("\trow = ");
		add(base_rows[y]);
		add("\n");
	}
}

static void sample(void) {
	src_len = 0;
	add("# sample\nsize = 24 9\n\npalette {\n\t. = clear\n\tk = 101820\n"
	    "\tw = f0f0f0\n\ta = accent\n\tt = color4 128\n}\n\nbase {\n");
	add_rows();
	add("}\n\nanim {\n\tname = blink\n\tloop = yes\n}\n\nframe {\n\tms = 100\n"
	    "}\n\nframe {\n\tms = 50\n\tset = k ff0000\n}\n\nanim {\n"
	    "\tname = wave\n}\n\nframe {\n\tms = 200\n");
	for (int y = 0; y < 9; y++) {
		char row[32];

		memcpy(row, base_rows[y], 25);
		if (y < 8)
			memcpy(row, base_rows[y] + 8, 8);
		else
			row[0] = row[1] = '.';
		add("\trow = ");
		add(row);
		add("\n");
	}
	add("}\n");
}

static int compile(const char *s, struct ttoa *t, void **buf) {
	size_t len;

	*buf = NULL;
	err[0] = '\0';
	if (ttoa_compile(s, strlen(s), buf, &len, err) < 0)
		return -1;
	return ttoa_open(*buf, len, t);
}

static void test_sample(void) {
	struct ttoa t;
	void *buf;
	const struct ttoa_color *p;

	sample();
	CHECK(compile(src, &t, &buf) == 0, "the sample compiles");
	if (!buf) {
		printf("# %s\n", err);
		return;
	}
	p = t.palette;
	CHECK(t.bpp == 4 && t.width == 24 && t.height == 9 && t.cols == 3 &&
	          t.rows == 2,
	      "five colors take 4 bits per pixel");
	CHECK(p[1].kind == TTOA_FIXED && p[1].alpha == 255 && p[1].r == 0x10 &&
	          p[1].g == 0x18 && p[1].b == 0x20 && p[3].kind == TTOA_NAMED &&
	          !strcmp(t.names + p[3].ref, "accent") &&
	          p[4].kind == TTOA_TERMINAL && p[4].ref == 4 && p[4].alpha == 128,
	      "fixed, theme and terminal colors, in the order written");
	CHECK(t.ntiles == 2, "a tile and its flips are stored once");
	CHECK(t.map[0] == 1 && t.map[1] == (1 | TTOA_CELL_HFLIP) &&
	          t.map[2] == (1 | TTOA_CELL_VFLIP) && t.map[3] == 2 &&
	          t.map[4] == 0 && t.map[5] == 0,
	      "the map: flips, and empty cells past the edges");
	CHECK(ttoa_pixel(ttoa_tile(&t, 1), 4, 0, 0) == 1 &&
	          ttoa_pixel(ttoa_tile(&t, 1), 4, 1, 0) == 0 &&
	          ttoa_pixel(ttoa_tile(&t, 1), 4, 7, 7) == 2 &&
	          ttoa_pixel(ttoa_tile(&t, 2), 4, 0, 0) == 3 &&
	          ttoa_pixel(ttoa_tile(&t, 2), 4, 1, 0) == 4,
	      "the pixels of each tile");
	CHECK(t.nanims == 2 && !strcmp(t.names + t.anims[0].name, "blink") &&
	          t.anims[0].flags == TTOA_LOOP && t.anims[0].nframes == 2 &&
	          !strcmp(t.names + t.anims[1].name, "wave") &&
	          t.anims[1].flags == 0 && t.anims[1].first == 3 && t.nframes == 4,
	      "two animations; the loop has its step back");
	CHECK(t.frames[0].duration == 100 && t.frames[0].ncell == 0 &&
	          t.frames[0].npal == 0 && t.frames[1].duration == 50 &&
	          t.frames[1].npal == 1 && t.palchg[0].entry == 1 &&
	          t.palchg[0].color.r == 0xff && t.palchg[0].color.g == 0,
	      "a frame with no rows repeats; set changes one color");
	CHECK(t.frames[2].duration == 0 && t.frames[2].npal == 1 &&
	          t.palchg[1].entry == 1 && t.palchg[1].color.r == 0x10,
	      "the step back of the loop restores the color");
	CHECK(t.frames[3].duration == 200 && t.frames[3].ncell == 2 &&
	          t.cellchg[0].cell == 0 &&
	          t.cellchg[0].value == (1 | TTOA_CELL_HFLIP) &&
	          t.cellchg[1].cell == 3 && t.cellchg[1].value == 0,
	      "a frame keeps only the cells that change");
	free(buf);
}

static int fails(const char *line, const char *with, int at) {
	char s[8192], *p;
	struct ttoa t;
	void *buf;
	int r;
	char want[16];

	sample();
	p = strstr(src, line);
	if (!p)
		return 0;
	memcpy(s, src, (size_t)(p - src));
	strcpy(s + (p - src), with);
	strcat(s, p + strlen(line));
	r = compile(s, &t, &buf);
	free(buf);
	snprintf(want, sizeof(want), "line %d:", at);
	if (r == 0 || (at && strncmp(err, want, strlen(want))))
		printf("# %s\n", err);
	return r < 0 && (!at || !strncmp(err, want, strlen(want)));
}

static void test_errors(void) {
	CHECK(fails("size = 24 9\n", "", 0) && !strcmp(err, "size missing"),
	      "size is required");
	CHECK(fails("size = 24 9", "size = 24 0", 2), "a height of 0 is refused");
	CHECK(fails("size = 24 9", "size = 24 9\nsize = 8 8", 3),
	      "size twice is refused");
	CHECK(fails("\t. = clear", "\t.. = clear", 5),
	      "a palette key of two characters is refused");
	CHECK(fails("\tw = f0f0f0", "\tk = f0f0f0", 7),
	      "a palette character twice is refused");
	CHECK(fails("\tw = f0f0f0", "\tw = f0f0f", 7),
	      "hex digits that are not 6 are refused");
	CHECK(fails("\tw = f0f0f0", "\tw = f0f0f0 256", 7),
	      "an alpha over 255 is refused");
	CHECK(fails("\tw = f0f0f0", "\tw = clear", 7), "clear twice is refused");
	CHECK(fails("\tt = color4 128", "\tt = color16", 9),
	      "a terminal color past color15 is refused");
	CHECK(fails("\trow = kk............kkkkkkkkk.", "\trow = kk.", 14),
	      "a row of another width is refused");
	CHECK(fails("\trow = kk............kkkkkkkkk.",
	            "\trow = kk............kkkkkkkkkz", 14),
	      "a character out of the palette is refused");
	CHECK(fails("\trow = at......................\n", "", 12),
	      "a missing row is refused, on its block");
	CHECK(fails("\tname = blink", "\tname = wave", 38),
	      "two animations with one name are refused");
	CHECK(fails("\tloop = yes", "\tloop = maybe", 26), "loop is yes or no");
	CHECK(fails("\tms = 100", "\tms = 0", 30), "a frame of 0 ms is refused");
	CHECK(fails("\tms = 100\n", "", 29), "a frame without ms is refused");
	CHECK(fails("\tset = k ff0000", "\tset = . ff0000", 35),
	      "set cannot change clear");
	CHECK(fails("\tset = k ff0000", "\tset = k ff0000\n\tset = k 000000", 36),
	      "set twice on one color is refused");
	CHECK(fails("\tset = k ff0000", "\tsize = 1", 35),
	      "an unknown key in a frame is refused");
	CHECK(fails("anim {\n\tname = blink",
	            "frame {\n\tms = 5\n}\nanim {\n\t"
	            "name = blink",
	            24),
	      "a frame before any animation is refused");
	CHECK(fails("frame {\n\tms = 200",
	            "anim {\n\tname = x\n}\nframe {\n\tms "
	            "= 200",
	            38),
	      "an animation without frames is refused");
	CHECK(fails("base {", "palette {\n}\nbase {", 12),
	      "two palettes are refused");
	CHECK(fails("base {", "sprite {\n}\nbase {", 12),
	      "an unknown block is refused");
	CHECK(fails("}\n\nbase", "\n\nbase", 0), "a syntax error is reported");
}

static void test_noise(void) {
	static const char subs[] = ".k\n={} z9#\"";
	int ok = 0, refused = 0, unopened = 0;

	sample();
	for (size_t i = 0; i < src_len; i++)
		for (size_t j = 0; j < sizeof(subs) - 1; j++) {
			char s[8192];
			struct ttoa t;
			void *buf;

			memcpy(s, src, src_len + 1);
			s[i] = subs[j];
			if (compile(s, &t, &buf) == 0)
				ok++;
			else if (buf)
				unopened++;
			else
				refused++;
			free(buf);
		}
	CHECK(ok > 0 && refused > 0 && unopened == 0,
	      "a byte changed anywhere compiles to a valid file, or is refused");
}

int main(void) {
	make_rows();
	test_sample();
	test_errors();
	test_noise();
	return test_summary();
}
