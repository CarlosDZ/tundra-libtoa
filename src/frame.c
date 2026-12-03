#include "internal.h"

#include <tundra/toa.h>

TTOA_API void ttoa_step(const struct ttoa *t, int frame, uint16_t *map,
                        struct ttoa_color *pal) {
	const struct ttoa_frame *fr = &t->frames[frame];

	for (uint32_t k = fr->cell_first; k < fr->cell_first + fr->ncell; k++)
		map[t->cellchg[k].cell] = t->cellchg[k].value;
	for (uint32_t k = fr->pal_first; k < fr->pal_first + fr->npal; k++)
		pal[t->palchg[k].entry] = t->palchg[k].color;
}

TTOA_API void ttoa_paint(const struct ttoa *t, const uint16_t *map,
                         uint8_t *idx) {
	for (int i = 0; i < t->cols * t->rows; i++) {
		unsigned v = map[i], tile = v & TTOA_CELL_TILE;
		const uint8_t *bits = tile ? ttoa_tile(t, (int)tile) : NULL;
		int hx = v & TTOA_CELL_HFLIP ? 7 : 0, vy = v & TTOA_CELL_VFLIP ? 7 : 0;
		int x1 = i % t->cols * 8, y1 = i / t->cols * 8;
		int x2 = x1 + 8 < t->width ? x1 + 8 : t->width;
		int y2 = y1 + 8 < t->height ? y1 + 8 : t->height;

		for (int y = y1; y < y2; y++)
			for (int x = x1; x < x2; x++)
				idx[(size_t)y * (size_t)t->width + (size_t)x] =
				    bits ? (uint8_t)ttoa_pixel(bits, t->bpp, (x - x1) ^ hx,
				                               (y - y1) ^ vy)
				         : 0;
	}
}
