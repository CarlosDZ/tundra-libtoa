#include "internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <tundra/toa.h>

_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "little-endian only");
_Static_assert(sizeof(struct ttoa_color) == 8, "ttoa_color");
_Static_assert(sizeof(struct ttoa_cellchg) == 4, "ttoa_cellchg");
_Static_assert(sizeof(struct ttoa_palchg) == 12, "ttoa_palchg");
_Static_assert(sizeof(struct ttoa_frame) == 16, "ttoa_frame");
_Static_assert(sizeof(struct ttoa_anim) == 8, "ttoa_anim");

struct header {
	char magic[3];
	uint8_t format;
	uint8_t bpp;
	uint8_t nanims;
	uint16_t width;
	uint16_t height;
	uint16_t ntiles;
	uint16_t nframes;
	uint16_t names_len;
	uint32_t ncellchg;
	uint32_t npalchg;
};
_Static_assert(sizeof(struct header) == 24, "header");

enum {
	S_PALETTE,
	S_TILES,
	S_MAP,
	S_ANIMS,
	S_FRAMES,
	S_CELLCHG,
	S_PALCHG,
	S_NAMES,
	NSECT
};

int toa_fail(char *err, const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(err, TTOA_ERR_MAX, fmt, ap);
	va_end(ap);
	return -1;
}

static const char *limits(const struct ttoa *t) {
	if (t->bpp != 1 && t->bpp != 2 && t->bpp != 4 && t->bpp != 8)
		return "bits per pixel not 1, 2, 4 or 8";
	if (t->width < 1 || t->width > TTOA_SIZE_MAX || t->height < 1 ||
	    t->height > TTOA_SIZE_MAX)
		return "size out of 1 to 2048";
	if (t->ntiles < 0 || t->ntiles > TTOA_TILES_MAX)
		return "more than 16383 tiles";
	if (t->nanims < 0 || t->nanims > TTOA_ANIMS_MAX)
		return "more than 255 animations";
	if (t->nframes < 0 || t->nframes > TTOA_FRAMES_MAX)
		return "more than 65535 frames";
	if (t->names_len > TTOA_NAMES_MAX)
		return "names longer than 65535 bytes";
	return NULL;
}

static size_t layout(const struct ttoa *t, size_t off[NSECT],
                     size_t len[NSECT]) {
	size_t pos = sizeof(struct header);

	len[S_PALETTE] = ((size_t)1 << t->bpp) * sizeof(struct ttoa_color);
	len[S_TILES] = (size_t)t->ntiles * 8 * t->bpp;
	len[S_MAP] = (size_t)t->cols * t->rows * sizeof(uint16_t);
	len[S_ANIMS] = (size_t)t->nanims * sizeof(struct ttoa_anim);
	len[S_FRAMES] = (size_t)t->nframes * sizeof(struct ttoa_frame);
	len[S_CELLCHG] = (size_t)t->ncellchg * sizeof(struct ttoa_cellchg);
	len[S_PALCHG] = (size_t)t->npalchg * sizeof(struct ttoa_palchg);
	len[S_NAMES] = t->names_len;
	for (int i = 0; i < NSECT; i++) {
		off[i] = pos;
		pos += toa_pad8(len[i]);
	}
	return pos;
}

int toa_name_ok(const char *names, size_t len, size_t off) {
	return off < len && (off == 0 || names[off - 1] == '\0');
}

int toa_color_ok(const char *names, size_t len, const struct ttoa_color *c) {
	if (c->reserved)
		return 0;
	switch (c->kind) {
	case TTOA_FIXED:
		return c->ref == 0;
	case TTOA_TERMINAL:
		return c->ref <= 15;
	case TTOA_NAMED:
		return toa_name_ok(names, len, c->ref);
	}
	return 0;
}

static int name_ok(const struct ttoa *t, size_t off) {
	return toa_name_ok(t->names, t->names_len, off);
}

static int color_ok(const struct ttoa *t, const struct ttoa_color *c) {
	return toa_color_ok(t->names, t->names_len, c);
}

static int cell_ok(const struct ttoa *t, uint16_t v) {
	int tile = v & TTOA_CELL_TILE;

	return tile == 0 ? v == 0 : tile <= t->ntiles;
}

int toa_check_names(const char *names, size_t len, char *err) {
	size_t start = 0;

	if (len == 0)
		return 0;
	if (names[len - 1] != '\0')
		return toa_fail(err, "names not NUL-terminated");
	for (size_t i = 0; i < len; i++) {
		if (names[i] != '\0') {
			if (!name_char(names[i]))
				return toa_fail(err, "name at %zu: invalid character", start);
			continue;
		}
		if (i == start || i - start > TTOA_NAME_MAX)
			return toa_fail(err, "name at %zu: not 1 to 31 bytes", start);
		start = i + 1;
	}
	return 0;
}

static int check_palette(struct ttoa *t) {
	static const struct ttoa_color clear;

	if (memcmp(&t->palette[0], &clear, sizeof(clear)) != 0)
		return toa_fail(t->err, "palette entry 0 not transparent");
	for (int i = 1; i < 1 << t->bpp; i++)
		if (!color_ok(t, &t->palette[i]))
			return toa_fail(t->err, "palette entry %d: invalid color", i);
	return 0;
}

static int check_map(struct ttoa *t) {
	for (int i = 0; i < t->cols * t->rows; i++)
		if (!cell_ok(t, t->map[i]))
			return toa_fail(t->err, "map cell %d: invalid value", i);
	return 0;
}

static int check_anims(struct ttoa *t) {
	int f = 0;
	uint32_t cells = 0, pals = 0;

	for (int a = 0; a < t->nanims; a++) {
		const struct ttoa_anim *an = &t->anims[a];
		int steps = an->nframes + (an->flags & TTOA_LOOP);

		if (!name_ok(t, an->name))
			return toa_fail(t->err, "animation %d: invalid name", a);
		for (int b = 0; b < a; b++)
			if (!strcmp(t->names + t->anims[b].name, t->names + an->name))
				return toa_fail(t->err, "animation %d: repeated name", a);
		if (an->flags & ~TTOA_LOOP)
			return toa_fail(t->err, "animation %d: unknown flags", a);
		if (an->nframes == 0 || an->first != f || steps > t->nframes - f)
			return toa_fail(t->err, "animation %d: frames out of place", a);
		for (int k = 0; k < steps; k++) {
			const struct ttoa_frame *fr = &t->frames[f + k];

			if ((fr->duration == 0) != (k == an->nframes))
				return toa_fail(t->err, "frame %d: invalid duration", f + k);
			if (fr->cell_first != cells || fr->ncell > t->ncellchg - cells ||
			    fr->pal_first != pals || fr->npal > t->npalchg - pals)
				return toa_fail(t->err, "frame %d: changes out of place",
				                f + k);
			cells += fr->ncell;
			pals += fr->npal;
		}
		f += steps;
	}
	if (f != t->nframes)
		return toa_fail(t->err, "frames outside the animations");
	if (cells != t->ncellchg || pals != t->npalchg)
		return toa_fail(t->err, "changes outside the frames");
	return 0;
}

static int check_changes(struct ttoa *t) {
	for (uint32_t i = 0; i < t->ncellchg; i++)
		if (t->cellchg[i].cell >= t->cols * t->rows ||
		    !cell_ok(t, t->cellchg[i].value))
			return toa_fail(t->err, "cell change %u: invalid", i);
	for (uint32_t i = 0; i < t->npalchg; i++) {
		const struct ttoa_palchg *c = &t->palchg[i];

		if (c->entry == 0 || c->entry >= 1 << t->bpp || c->reserved ||
		    !color_ok(t, &c->color))
			return toa_fail(t->err, "palette change %u: invalid", i);
	}
	return 0;
}

static int check(const uint8_t *p, size_t len, struct ttoa *t) {
	struct header h;
	size_t off[NSECT], sl[NSECT], size;
	const char *e;

	if ((uintptr_t)p % 8)
		return toa_fail(t->err, "buffer not aligned to 8 bytes");
	if (len < sizeof(h))
		return toa_fail(t->err, "file too short");
	memcpy(&h, p, sizeof(h));
	if (memcmp(h.magic, "TOA", 3) != 0)
		return toa_fail(t->err, "not a toa file");
	if (h.format != TTOA_FORMAT)
		return toa_fail(t->err, "format %d not supported", h.format);
	t->bpp = h.bpp;
	t->width = h.width;
	t->height = h.height;
	t->cols = (h.width + 7) / 8;
	t->rows = (h.height + 7) / 8;
	t->ntiles = h.ntiles;
	t->nanims = h.nanims;
	t->nframes = h.nframes;
	t->ncellchg = h.ncellchg;
	t->npalchg = h.npalchg;
	t->names_len = h.names_len;
	if ((e = limits(t)))
		return toa_fail(t->err, "%s", e);
	size = layout(t, off, sl);
	if (len != size)
		return toa_fail(t->err, "%zu bytes, %zu expected", len, size);
	for (int i = 0; i < NSECT; i++)
		for (size_t j = off[i] + sl[i]; j < off[i] + toa_pad8(sl[i]); j++)
			if (p[j])
				return toa_fail(t->err, "padding not zero");
	t->palette = (const void *)(p + off[S_PALETTE]);
	t->tiles = p + off[S_TILES];
	t->map = (const void *)(p + off[S_MAP]);
	t->anims = (const void *)(p + off[S_ANIMS]);
	t->frames = (const void *)(p + off[S_FRAMES]);
	t->cellchg = (const void *)(p + off[S_CELLCHG]);
	t->palchg = (const void *)(p + off[S_PALCHG]);
	t->names = (const char *)(p + off[S_NAMES]);
	if (toa_check_names(t->names, t->names_len, t->err) < 0 ||
	    check_palette(t) < 0 || check_map(t) < 0 || check_anims(t) < 0 ||
	    check_changes(t) < 0)
		return -1;
	return 0;
}

TTOA_API int ttoa_open(const void *buf, size_t len, struct ttoa *t) {
	char err[sizeof(t->err)];

	memset(t, 0, sizeof(*t));
	if (check(buf, len, t) == 0)
		return 0;
	memcpy(err, t->err, sizeof(err));
	memset(t, 0, sizeof(*t));
	memcpy(t->err, err, sizeof(err));
	return -1;
}

TTOA_API size_t ttoa_size(const struct ttoa *t) {
	struct ttoa c = *t;
	size_t off[NSECT], len[NSECT];

	c.cols = (t->width + 7) / 8;
	c.rows = (t->height + 7) / 8;
	if (limits(&c))
		return 0;
	return layout(&c, off, len);
}

TTOA_API int ttoa_write(struct ttoa *t, void *buf, size_t len) {
	struct ttoa c = *t, back;
	size_t off[NSECT], sl[NSECT], size;
	uint8_t *p = buf;
	const char *e;

	c.cols = (t->width + 7) / 8;
	c.rows = (t->height + 7) / 8;
	if ((e = limits(&c)))
		return toa_fail(t->err, "%s", e);
	size = layout(&c, off, sl);
	if ((uintptr_t)p % 8)
		return toa_fail(t->err, "buffer not aligned to 8 bytes");
	if (len < size)
		return toa_fail(t->err, "buffer of %zu bytes, %zu needed", len, size);

	const void *src[NSECT] = {
	    [S_PALETTE] = t->palette, [S_TILES] = t->tiles,
	    [S_MAP] = t->map,         [S_ANIMS] = t->anims,
	    [S_FRAMES] = t->frames,   [S_CELLCHG] = t->cellchg,
	    [S_PALCHG] = t->palchg,   [S_NAMES] = t->names,
	};
	struct header h = {
	    .magic = {'T', 'O', 'A'},
	    .format = TTOA_FORMAT,
	    .bpp = t->bpp,
	    .nanims = t->nanims,
	    .width = t->width,
	    .height = t->height,
	    .ntiles = t->ntiles,
	    .nframes = t->nframes,
	    .names_len = t->names_len,
	    .ncellchg = t->ncellchg,
	    .npalchg = t->npalchg,
	};

	for (int i = 0; i < NSECT; i++)
		if (sl[i] && !src[i])
			return toa_fail(t->err, "section %d missing", i);
	memset(p, 0, size);
	memcpy(p, &h, sizeof(h));
	for (int i = 0; i < NSECT; i++)
		if (sl[i])
			memcpy(p + off[i], src[i], sl[i]);
	if (ttoa_open(p, size, &back) < 0) {
		memcpy(t->err, back.err, sizeof(t->err));
		return -1;
	}
	return 0;
}
