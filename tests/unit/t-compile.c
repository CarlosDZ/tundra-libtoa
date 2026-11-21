#include "compile.c"
#include "png.c"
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

static void wave_row(int y, char row[25]) {
	memcpy(row, base_rows[y], 25);
	if (y < 8)
		memcpy(row, base_rows[y] + 8, 8);
	else
		row[0] = row[1] = '.';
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
		char row[25];

		wave_row(y, row);
		add("\trow = ");
		add(row);
		add("\n");
	}
	add("}\n");
}

static void sample_png(void) {
	src_len = 0;
	add("# sample\nsize = 24 9\n\npalette {\n\t. = clear\n\tk = 101820\n"
	    "\tw = f0f0f0\n\ta = accent ff9900\n\tt = color4 128 00ff00\n}\n\n"
	    "base {\n\tpng = sheet.png\n}\n\nanim {\n\tname = blink\n\tloop = "
	    "yes\n}\n\nframe {\n\tms = 100\n}\n\nframe {\n\tms = 50\n\tset = k "
	    "ff0000\n}\n\nanim {\n\tname = wave\n}\n\nframe {\n\tms = 200\n"
	    "\tpng = sheet.png\n\tat = 24 0\n}\n");
}

static uint8_t sheet[4096], bad[4096];
static size_t sheet_len, bad_len;
static int loads;

static void be32(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static uint32_t crc32_of(const uint8_t *p, size_t n) {
	uint32_t c = 0xffffffffu;

	for (size_t i = 0; i < n; i++) {
		c ^= p[i];
		for (int k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1)));
	}
	return ~c;
}

static size_t chunk(uint8_t *out, const char *type, const uint8_t *data,
                    uint32_t n) {
	be32(out, n);
	memcpy(out + 4, type, 4);
	if (n)
		memcpy(out + 8, data, n);
	be32(out + 8 + n, crc32_of(out + 4, n + 4));
	return n + 12;
}

static size_t png_encode(uint8_t *out, int w, int h, const uint8_t *rgba) {
	static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
	uint8_t ihdr[13] = {0}, z[4096];
	uint32_t raw = (uint32_t)h * (1 + (uint32_t)w * 4), a = 1, b = 0;
	size_t n = 8, k = 0;

	memcpy(out, sig, 8);
	be32(ihdr, (uint32_t)w);
	be32(ihdr + 4, (uint32_t)h);
	ihdr[8] = 8;
	ihdr[9] = 6;
	n += chunk(out + n, "IHDR", ihdr, 13);
	z[k++] = 0x78;
	z[k++] = 0x01;
	z[k++] = 1;
	z[k++] = (uint8_t)raw;
	z[k++] = (uint8_t)(raw >> 8);
	z[k++] = (uint8_t)~raw;
	z[k++] = (uint8_t)(~raw >> 8);
	for (int y = 0; y < h; y++)
		for (int x = -1; x < w * 4; x++) {
			uint8_t v = x < 0 ? 0 : rgba[(size_t)y * w * 4 + (size_t)x];

			z[k++] = v;
			a = (a + v) % 65521;
			b = (b + a) % 65521;
		}
	be32(z + k, b << 16 | a);
	k += 4;
	n += chunk(out + n, "IDAT", z, (uint32_t)k);
	n += chunk(out + n, "IEND", NULL, 0);
	return n;
}

static void paint(uint8_t *p, char c) {
	static const struct {
		char c;
		uint8_t rgba[4];
	} colors[] = {
	    {'.', {0, 0, 0, 0}},
	    {'k', {0x10, 0x18, 0x20, 255}},
	    {'w', {0xf0, 0xf0, 0xf0, 255}},
	    {'a', {0xff, 0x99, 0x00, 255}},
	    {'t', {0x00, 0xff, 0x00, 128}},
	};

	for (size_t i = 0; i < sizeof(colors) / sizeof(colors[0]); i++)
		if (colors[i].c == c)
			memcpy(p, colors[i].rgba, 4);
}

static void make_sheets(void) {
	static uint8_t rgba[9][48][4];
	static const uint8_t odd[4] = {0x12, 0x34, 0x56, 255};

	for (int y = 0; y < 9; y++) {
		char wave[25];

		wave_row(y, wave);
		for (int x = 0; x < 24; x++) {
			paint(rgba[y][x], base_rows[y][x]);
			paint(rgba[y][24 + x], wave[x]);
		}
	}
	sheet_len = png_encode(sheet, 48, 9, &rgba[0][0][0]);
	memcpy(rgba[0][5], odd, 4);
	bad_len = png_encode(bad, 48, 9, &rgba[0][0][0]);
}

static void *load(void *ctx, const char *path, size_t *len) {
	const int *flip = ctx;
	int is_bad = !strcmp(path, "bad.png"), is_cut = !strcmp(path, "cut.png");
	size_t n = is_bad ? bad_len : is_cut ? sheet_len / 2 : sheet_len;
	uint8_t *p;

	if (!is_bad && !is_cut && strcmp(path, "sheet.png"))
		return NULL;
	loads++;
	p = malloc(n);
	memcpy(p, is_bad ? bad : sheet, n);
	if (flip && *flip >= 0)
		p[*flip] ^= 0x55;
	*len = n;
	return p;
}

static ttoa_load_fn loader = load;
static void *loader_ctx;
static void (*make_src)(void) = sample;

static int compile(const char *s, struct ttoa *t, void **buf) {
	size_t len;

	*buf = NULL;
	err[0] = '\0';
	if (ttoa_compile(s, strlen(s), loader, loader_ctx, buf, &len, err) < 0)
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

	make_src();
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

static void test_png(void) {
	void *a = NULL, *b = NULL;
	size_t alen = 0, blen = 0;

	sample();
	CHECK(ttoa_compile(src, src_len, load, NULL, &a, &alen, err) == 0, "rows");
	sample_png();
	loads = 0;
	CHECK(ttoa_compile(src, src_len, load, NULL, &b, &blen, err) == 0 &&
	          alen == blen && !memcmp(a, b, alen),
	      "a drawing from a PNG is the same as from its rows");
	CHECK(loads == 1, "a PNG named twice is read once");
	free(a);
	free(b);
	make_src = sample_png;
	CHECK(fails("\tpng = sheet.png\n}", "\tpng = bad.png\n}", 13) &&
	          strstr(err, "pixel 5 0: 123456 not in the palette"),
	      "a pixel out of the palette is refused, and named");
	CHECK(fails("\tw = f0f0f0", "\tw = f0f0f0\n\ts = 101820 128", 14) &&
	          strstr(err, "two colors"),
	      "a pixel of two colors of the palette is refused");
	CHECK(fails("\tpng = sheet.png\n}", "\tpng = cut.png\n}", 13),
	      "a cut PNG is refused");
	CHECK(fails("\tpng = sheet.png\n}", "\tpng = none.png\n}", 13) &&
	          strstr(err, "cannot read"),
	      "a PNG that cannot be read is refused");
	CHECK(fails("\tat = 24 0", "\tat = 25 0", 36) && strstr(err, "past"),
	      "a zone past the PNG is refused");
	CHECK(fails("\tat = 24 0", "\tat = 24", 37), "at takes x and y");
	CHECK(fails("\tpng = sheet.png\n}", "\tat = 0 0\n}", 13),
	      "at without png is refused");
	CHECK(fails("\tpng = sheet.png\n}",
	            "\tpng = sheet.png\n\trow = ........................\n}", 13),
	      "rows and png together are refused");
	CHECK(fails("\tk = 101820", "\tk = 101820 ff9900", 6),
	      "a fixed color takes no other RGB");
	loader = NULL;
	CHECK(fails("\tms = 100", "\tms = 100", 13) && strstr(err, "cannot read"),
	      "without a loader, a PNG cannot be read");
	loader = load;
	make_src = sample;
}

static void test_png_noise(void) {
	int refused = 0, unopened = 0, flip;

	sample_png();
	loader_ctx = &flip;
	for (flip = 0; flip < (int)sheet_len; flip++) {
		struct ttoa t;
		void *buf;

		if (compile(src, &t, &buf) < 0) {
			if (buf)
				unopened++;
			else
				refused++;
		}
		free(buf);
	}
	loader_ctx = NULL;
	CHECK(refused > 0 && unopened == 0,
	      "a byte changed anywhere in a PNG is read or refused");
}

int main(void) {
	make_rows();
	make_sheets();
	test_sample();
	test_errors();
	test_noise();
	test_png();
	test_png_noise();
	return test_summary();
}
