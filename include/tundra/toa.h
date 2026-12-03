#ifndef TUNDRA_TOA_H
#define TUNDRA_TOA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TTOA_FORMAT 2

#define TTOA_SIZE_MAX 2048
#define TTOA_TILES_MAX 16383
#define TTOA_ANIMS_MAX 255
#define TTOA_FRAMES_MAX 65535
#define TTOA_NAMES_MAX 65535
#define TTOA_NAME_MAX 31
#define TTOA_ERR_MAX 96

#define TTOA_CELL_TILE 0x3fff
#define TTOA_CELL_HFLIP 0x4000
#define TTOA_CELL_VFLIP 0x8000

enum ttoa_kind { TTOA_FIXED, TTOA_TERMINAL, TTOA_NAMED };

struct ttoa_color {
	uint8_t kind;
	uint8_t alpha;
	uint8_t r, g, b;
	uint8_t reserved;
	uint16_t ref;
};

struct ttoa_cellchg {
	uint16_t cell;
	uint16_t value;
};

struct ttoa_palchg {
	uint16_t entry;
	uint16_t reserved;
	struct ttoa_color color;
};

struct ttoa_frame {
	uint16_t duration;
	uint16_t npal;
	uint32_t ncell;
	uint32_t cell_first;
	uint32_t pal_first;
};

#define TTOA_LOOP 1

struct ttoa_anim {
	uint16_t name;
	uint16_t flags;
	uint16_t first;
	uint16_t nframes;
};

struct ttoa {
	int bpp;
	int width, height;
	int cols, rows;
	int ntiles;
	int nanims;
	int nframes;
	uint32_t ncellchg;
	uint32_t npalchg;
	size_t names_len;
	const struct ttoa_color *palette;
	const uint8_t *tiles;
	const uint16_t *map;
	const struct ttoa_anim *anims;
	const struct ttoa_frame *frames;
	const struct ttoa_cellchg *cellchg;
	const struct ttoa_palchg *palchg;
	const char *names;
	char err[TTOA_ERR_MAX];
};

const char *ttoa_version(void);

int ttoa_open(const void *buf, size_t len, struct ttoa *t);

size_t ttoa_size(const struct ttoa *t);

int ttoa_write(struct ttoa *t, void *buf, size_t len);

typedef void *(*ttoa_load_fn)(void *ctx, const char *path, size_t *len);

int ttoa_compile(const char *src, size_t len, ttoa_load_fn load, void *ctx,
                 void **toa, size_t *toa_len, char *err);

void ttoa_step(const struct ttoa *t, int frame, uint16_t *map,
               struct ttoa_color *pal);
void ttoa_paint(const struct ttoa *t, const uint16_t *map, uint8_t *idx);

static inline const uint8_t *ttoa_tile(const struct ttoa *t, int i) {
	return t->tiles + (size_t)(i - 1) * 8 * t->bpp;
}

static inline unsigned ttoa_pixel(const uint8_t *tile, int bpp, int x, int y) {
	unsigned bit = (unsigned)(x * bpp);
	return (tile[y * bpp + bit / 8] >> (8 - bpp - bit % 8)) & ((1u << bpp) - 1);
}

#ifdef __cplusplus
}
#endif

#endif
