#include <stdio.h>

#include "png-encode.h"

int main(int argc, char **argv) {
	static const char *rows[8] = {
	    "k.......", "kk......", "kkk.....", "kkkk....",
	    "kkkkk...", "kkkkkk..", "kkkkkkk.", "kkkkkkkk",
	};
	static const uint8_t ink[4] = {0x10, 0x18, 0x20, 255};
	static uint8_t rgba[8][16][4], out[4096];
	size_t n;
	FILE *f;

	if (argc != 2)
		return 2;
	for (int y = 0; y < 8; y++)
		for (int x = 0; x < 8; x++)
			if (rows[y][x] == 'k') {
				memcpy(rgba[y][x], ink, 4);
				memcpy(rgba[y][15 - x], ink, 4);
			}
	n = png_encode(out, 16, 8, &rgba[0][0][0]);
	if (!(f = fopen(argv[1], "wb")) || fwrite(out, 1, n, f) != n || fclose(f))
		return 1;
	return 0;
}
