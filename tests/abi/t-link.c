#include <tundra/toa.h>

#include <stdlib.h>
#include <string.h>

#include "test.h"

int main(int argc, char **argv) {
	static const struct ttoa_color palette[2] = {
	    {0},
	    {TTOA_FIXED, 255, 255, 255, 255, 0, 0},
	};
	static const uint8_t tile[8] = {0x80};
	static const uint16_t map[1] = {1 | TTOA_CELL_HFLIP};
	struct ttoa t = {
	    .bpp = 1,
	    .width = 8,
	    .height = 8,
	    .ntiles = 1,
	    .palette = palette,
	    .tiles = tile,
	    .map = map,
	};
	static const char src[] = "size = 8 8\npalette {\n\tk = 000000\n}\n"
	                          "base {\n}\n";
	struct ttoa r;
	size_t len = ttoa_size(&t), clen = 0;
	void *buf = malloc(len), *cbuf = NULL;
	char err[TTOA_ERR_MAX];

	CHECK(argc == 2 && strcmp(ttoa_version(), argv[1]) == 0,
	      "the library reports the version of metapkg");
	CHECK(len == 56 && ttoa_write(&t, buf, len) == 0,
	      "a drawing is written through the shared library");
	CHECK(ttoa_open(buf, len, &r) == 0 && r.map[0] == map[0] &&
	          ttoa_pixel(ttoa_tile(&r, 1), r.bpp, 0, 0) == 1,
	      "and opened, with its tile and its pixels");
	CHECK(ttoa_compile(src, sizeof(src) - 1, NULL, NULL, &cbuf, &clen, err) ==
	              0 &&
	          ttoa_open(cbuf, clen, &r) == 0 && r.bpp == 1 && r.ntiles == 0,
	      "a source is compiled through the shared library");
	free(cbuf);
	free(buf);
	return test_summary();
}
