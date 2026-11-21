#include "internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/conf.h>
#include <tundra/toa.h>

#define NSLOT 32768
#define NMATCH 512
#define NTOK 4

struct png {
	char path[TCONF_VALUE_MAX];
	uint8_t *rgba;
	uint32_t w, h;
};

struct frame {
	int ms;
	uint16_t *map;
	struct ttoa_color pal[256];
};

struct anim {
	uint16_t name;
	int loop;
	int first;
	int n;
	int line;
};

struct cc {
	char *err;
	struct tconf *g;
	int w, h, cols, rows;
	int npal;
	int index[256];
	int clear;
	struct ttoa_color pal[256];
	uint32_t key[256];
	uint8_t keyed[256];
	uint32_t match_rgb[NMATCH];
	int match_entry[NMATCH];
	int match_ready;
	ttoa_load_fn load;
	void *ctx;
	struct png pngs[TCONF_BLOCKS_MAX];
	int npngs;
	uint8_t *px;
	uint8_t (*tiles)[64];
	int ntiles;
	int32_t slot[NSLOT];
	struct frame *frames;
	int nframes;
	struct anim anims[TTOA_ANIMS_MAX];
	int nanims;
	char names[TTOA_NAMES_MAX];
	size_t names_len;
};

static int err_at(struct cc *cc, int line, const char *fmt, ...) {
	int n = line > 0 ? snprintf(cc->err, TTOA_ERR_MAX, "line %d: ", line) : 0;
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(cc->err + n, (size_t)(TTOA_ERR_MAX - n), fmt, ap);
	va_end(ap);
	return -1;
}

static int valid_name(const char *s) {
	size_t n = strlen(s);

	if (n == 0 || n > TTOA_NAME_MAX)
		return 0;
	for (size_t i = 0; i < n; i++)
		if (!name_char(s[i]))
			return 0;
	return 1;
}

static int add_name(struct cc *cc, const char *s, uint16_t *off) {
	size_t n = strlen(s);

	for (size_t p = 0; p < cc->names_len; p += strlen(cc->names + p) + 1)
		if (!strcmp(cc->names + p, s)) {
			*off = (uint16_t)p;
			return 0;
		}
	if (cc->names_len + n + 1 > TTOA_NAMES_MAX)
		return -1;
	*off = (uint16_t)cc->names_len;
	memcpy(cc->names + cc->names_len, s, n + 1);
	cc->names_len += n + 1;
	return 0;
}

static int tokens(const char *v, char tok[NTOK][TCONF_VALUE_MAX]) {
	int n = 0;

	while (*v) {
		size_t k = 0;

		while (*v == ' ' || *v == '\t')
			v++;
		if (!*v)
			break;
		if (n == NTOK)
			return -1;
		while (*v && *v != ' ' && *v != '\t')
			tok[n][k++] = *v++;
		tok[n++][k] = '\0';
	}
	return n;
}

static int parse_uint(const char *s, int max, int *v) {
	size_t n = strlen(s);
	long x = 0;

	if (n == 0 || n > 5)
		return 0;
	for (size_t i = 0; i < n; i++) {
		if (s[i] < '0' || s[i] > '9')
			return 0;
		x = x * 10 + (s[i] - '0');
	}
	if (x > max)
		return 0;
	*v = (int)x;
	return 1;
}

static int hex_only(const char *s) {
	if (!*s)
		return 0;
	for (; *s; s++)
		if (!((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') ||
		      (*s >= 'A' && *s <= 'F')))
			return 0;
	return 1;
}

static int parse_rgb(const char *s, uint32_t *rgb) {
	if (strlen(s) != 6 || !hex_only(s))
		return 0;
	*rgb = (uint32_t)strtoul(s, NULL, 16);
	return 1;
}

static int parse_color(struct cc *cc, int line, char tok[][TCONF_VALUE_MAX],
                       int n, int in_palette, struct ttoa_color *c,
                       uint32_t *key, int *keyed) {
	uint32_t rgb;
	int alpha = 255, term, i;

	memset(c, 0, sizeof(*c));
	if (keyed)
		*keyed = 0;
	if (n == 0)
		return err_at(cc, line, "color missing");
	if (!strcmp(tok[0], "clear")) {
		if (!in_palette || n > 1)
			return err_at(cc, line, "clear only alone, in the palette");
		return 1;
	}
	if (parse_rgb(tok[0], &rgb)) {
		c->kind = TTOA_FIXED;
		c->r = (uint8_t)(rgb >> 16);
		c->g = (uint8_t)(rgb >> 8);
		c->b = (uint8_t)rgb;
		if (keyed) {
			*key = rgb;
			*keyed = 1;
		}
	} else if (hex_only(tok[0])) {
		return err_at(cc, line, "color %s: not 6 hex digits", tok[0]);
	} else if (!strncmp(tok[0], "color", 5) &&
	           parse_uint(tok[0] + 5, 99999, &term)) {
		if (term > 15 || (tok[0][5] == '0' && tok[0][6]))
			return err_at(cc, line, "%s: color0 to color15", tok[0]);
		c->kind = TTOA_TERMINAL;
		c->ref = (uint16_t)term;
	} else if (valid_name(tok[0])) {
		c->kind = TTOA_NAMED;
		if (add_name(cc, tok[0], &c->ref) < 0)
			return err_at(cc, line, "names too long");
	} else {
		return err_at(cc, line, "color %s: invalid", tok[0]);
	}
	i = n > 1 && parse_uint(tok[1], 255, &alpha) ? 2 : 1;
	if (keyed && c->kind != TTOA_FIXED && i < n && parse_rgb(tok[i], key)) {
		*keyed = 1;
		i++;
	}
	if (i < n)
		return err_at(cc, line, "%s: not an alpha of 0 to 255%s", tok[i],
		              keyed && c->kind != TTOA_FIXED ? " or an RGB" : "");
	c->alpha = (uint8_t)alpha;
	return 0;
}

static int read_palette(struct cc *cc, int b) {
	char tok[NTOK][TCONF_VALUE_MAX];
	struct ttoa_color c;
	uint32_t key = 0;
	int keyed;

	for (int i = 0; i < cc->g->n; i++) {
		const struct tconf_item *it = &cc->g->items[i];
		unsigned char ch = (unsigned char)it->key[0];
		int n, r;

		if (it->block != b)
			continue;
		if (it->key[1] != '\0')
			return err_at(cc, it->line, "%s: not one character", it->key);
		if (cc->index[ch] >= 0)
			return err_at(cc, it->line, "%c repeated", ch);
		if ((n = tokens(it->value, tok)) < 0)
			return err_at(cc, it->line, "too many words");
		r = parse_color(cc, it->line, tok, n, 1, &c, &key, &keyed);
		if (r < 0)
			return -1;
		if (r == 1) {
			if (cc->clear)
				return err_at(cc, it->line, "clear repeated");
			cc->clear = 1;
			cc->index[ch] = 0;
			continue;
		}
		if (cc->npal == 256)
			return err_at(cc, it->line, "more than 256 colors");
		cc->pal[cc->npal] = c;
		cc->key[cc->npal] = key;
		cc->keyed[cc->npal] = (uint8_t)keyed;
		cc->index[ch] = cc->npal++;
	}
	return 0;
}

static uint32_t tile_hash(const uint8_t b[64]) {
	uint32_t h = 2166136261u;

	for (int i = 0; i < 64; i++)
		h = (h ^ b[i]) * 16777619u;
	return h;
}

static int tile_find(const struct cc *cc, const uint8_t b[64]) {
	for (uint32_t s = tile_hash(b) & (NSLOT - 1);; s = (s + 1) & (NSLOT - 1)) {
		int t = cc->slot[s];

		if (t == 0 || !memcmp(cc->tiles[t - 1], b, 64))
			return t;
	}
}

static int tile_add(struct cc *cc, const uint8_t b[64]) {
	uint32_t s = tile_hash(b) & (NSLOT - 1);

	while (cc->slot[s])
		s = (s + 1) & (NSLOT - 1);
	memcpy(cc->tiles[cc->ntiles], b, 64);
	cc->slot[s] = ++cc->ntiles;
	return cc->ntiles;
}

static int cell_of(struct cc *cc, const uint8_t b[64], uint16_t *cell) {
	static const uint16_t flips[4] = {0, TTOA_CELL_HFLIP, TTOA_CELL_VFLIP,
	                                  TTOA_CELL_HFLIP | TTOA_CELL_VFLIP};
	uint8_t v[4][64];

	for (int i = 0; i < 64; i++) {
		int x = i % 8, y = i / 8;

		v[0][i] = b[i];
		v[1][i] = b[y * 8 + 7 - x];
		v[2][i] = b[(7 - y) * 8 + x];
		v[3][i] = b[(7 - y) * 8 + 7 - x];
	}
	for (int k = 0; k < 4; k++) {
		int t = tile_find(cc, v[k]);

		if (t) {
			*cell = (uint16_t)(t | flips[k]);
			return 0;
		}
	}
	if (cc->ntiles == TTOA_TILES_MAX)
		return -1;
	*cell = (uint16_t)tile_add(cc, b);
	return 0;
}

static int map_picture(struct cc *cc, int line, uint16_t *map) {
	uint8_t b[64];

	for (int cy = 0; cy < cc->rows; cy++)
		for (int cx = 0; cx < cc->cols; cx++) {
			int any = 0;

			for (int y = 0; y < 8; y++)
				for (int x = 0; x < 8; x++) {
					int px = cx * 8 + x, py = cy * 8 + y;

					b[y * 8 + x] =
					    px < cc->w && py < cc->h ? cc->px[py * cc->w + px] : 0;
					any |= b[y * 8 + x];
				}
			map[cy * cc->cols + cx] = 0;
			if (any && cell_of(cc, b, &map[cy * cc->cols + cx]) < 0)
				return err_at(cc, line, "more than 16383 distinct tiles");
		}
	return 0;
}

static int read_row(struct cc *cc, const struct tconf_item *it, int y) {
	if (y == cc->h)
		return err_at(cc, it->line, "more than %d rows", cc->h);
	if ((int)it->len != cc->w)
		return err_at(cc, it->line, "row of %zu pixels, %d expected", it->len,
		              cc->w);
	for (int x = 0; x < cc->w; x++) {
		int e = cc->index[(unsigned char)it->value[x]];

		if (e < 0)
			return err_at(cc, it->line, "%c not in the palette", it->value[x]);
		cc->px[y * cc->w + x] = (uint8_t)e;
	}
	return 0;
}

static int read_set(struct cc *cc, const struct tconf_item *it, struct frame *f,
                    uint8_t seen[256]) {
	char tok[NTOK][TCONF_VALUE_MAX];
	int n = tokens(it->value, tok), e;

	if (n < 0)
		return err_at(cc, it->line, "too many words");
	if (n < 2 || tok[0][1] != '\0')
		return err_at(cc, it->line, "set: a character and a color");
	e = cc->index[(unsigned char)tok[0][0]];
	if (e < 0)
		return err_at(cc, it->line, "%c not in the palette", tok[0][0]);
	if (e == 0)
		return err_at(cc, it->line, "clear cannot change");
	if (seen[e]++)
		return err_at(cc, it->line, "%c set twice", tok[0][0]);
	return parse_color(cc, it->line, tok + 1, n - 1, 0, &f->pal[e], NULL, NULL);
}

static uint32_t match_slot(uint32_t rgb) {
	return (rgb * 2654435761u) >> (32 - 9) & (NMATCH - 1);
}

static void build_match(struct cc *cc) {
	for (int e = 1; e < cc->npal; e++) {
		uint32_t s = match_slot(cc->key[e]);

		if (!cc->keyed[e])
			continue;
		while (cc->match_rgb[s] && cc->match_rgb[s] != cc->key[e] + 1)
			s = (s + 1) & (NMATCH - 1);
		cc->match_entry[s] = cc->match_rgb[s] ? -2 : e;
		cc->match_rgb[s] = cc->key[e] + 1;
	}
	cc->match_ready = 1;
}

static int match(const struct cc *cc, uint32_t rgb) {
	for (uint32_t s = match_slot(rgb); cc->match_rgb[s];
	     s = (s + 1) & (NMATCH - 1))
		if (cc->match_rgb[s] == rgb + 1)
			return cc->match_entry[s];
	return -1;
}

static const struct png *load_png(struct cc *cc, const struct tconf_item *it) {
	struct png *p = &cc->pngs[cc->npngs];
	const char *e;
	void *data;
	size_t len = 0;

	for (int i = 0; i < cc->npngs; i++)
		if (!strcmp(cc->pngs[i].path, it->value))
			return &cc->pngs[i];
	if (!cc->load || !(data = cc->load(cc->ctx, it->value, &len))) {
		err_at(cc, it->line, "png %s: cannot read it", it->value);
		return NULL;
	}
	e = toa_png_decode(data, len, &p->rgba, &p->w, &p->h);
	free(data);
	if (e) {
		err_at(cc, it->line, "png %s: %s", it->value, e);
		return NULL;
	}
	memcpy(p->path, it->value, strlen(it->value) + 1);
	cc->npngs++;
	return p;
}

static int read_png(struct cc *cc, const struct tconf_item *png,
                    const struct tconf_item *at) {
	char tok[NTOK][TCONF_VALUE_MAX];
	const struct png *p;
	int x0 = 0, y0 = 0;

	if (at && (tokens(at->value, tok) != 2 || !parse_uint(tok[0], 65535, &x0) ||
	           !parse_uint(tok[1], 65535, &y0)))
		return err_at(cc, at->line, "at: x and y");
	if (!(p = load_png(cc, png)))
		return -1;
	if ((uint32_t)x0 + (uint32_t)cc->w > p->w ||
	    (uint32_t)y0 + (uint32_t)cc->h > p->h)
		return err_at(cc, png->line, "png %s: %dx%d at %d %d is past its %ux%u",
		              png->value, cc->w, cc->h, x0, y0, p->w, p->h);
	if (!cc->match_ready)
		build_match(cc);
	for (int y = 0; y < cc->h; y++)
		for (int x = 0; x < cc->w; x++) {
			const uint8_t *q =
			    p->rgba + ((size_t)(y0 + y) * p->w + (size_t)(x0 + x)) * 4;
			uint32_t rgb = (uint32_t)q[0] << 16 | (uint32_t)q[1] << 8 | q[2];
			int e = q[3] ? match(cc, rgb) : 0;

			if (e < 0)
				return err_at(cc, png->line, "png %s: pixel %d %d: %06x %s",
				              png->value, x0 + x, y0 + y, rgb,
				              e == -1 ? "not in the palette"
				                      : "is two colors of the palette");
			cc->px[y * cc->w + x] = (uint8_t)e;
		}
	return 0;
}

static int read_frame(struct cc *cc, int b, const struct frame *prev,
                      struct frame *f) {
	const struct tconf_block *bl = &cc->g->blocks[b];
	const struct tconf_item *png = NULL, *at = NULL;
	uint8_t seen[256] = {0};
	int rows = 0;

	memcpy(f->pal, cc->pal, sizeof(f->pal));
	f->ms = 0;
	for (int i = 0; i < cc->g->n; i++) {
		const struct tconf_item *it = &cc->g->items[i];

		if (it->block != b)
			continue;
		if (!strcmp(it->key, "row")) {
			if (read_row(cc, it, rows++) < 0)
				return -1;
		} else if (prev && !strcmp(it->key, "ms")) {
			if (f->ms)
				return err_at(cc, it->line, "ms repeated");
			if (!parse_uint(it->value, 65535, &f->ms) || f->ms == 0)
				return err_at(cc, it->line, "ms not 1 to 65535");
		} else if (prev && !strcmp(it->key, "set")) {
			if (read_set(cc, it, f, seen) < 0)
				return -1;
		} else if (!strcmp(it->key, "png") && !png) {
			png = it;
		} else if (!strcmp(it->key, "at") && !at) {
			at = it;
		} else {
			return err_at(cc, it->line, "unknown or repeated key %s", it->key);
		}
	}
	if (prev && !f->ms)
		return err_at(cc, bl->line, "ms missing");
	if (at && !png)
		return err_at(cc, at->line, "at without png");
	if (png && rows)
		return err_at(cc, png->line, "rows and png together");
	if (png)
		return read_png(cc, png, at) < 0 ? -1
		                                 : map_picture(cc, png->line, f->map);
	if (rows == 0) {
		if (prev)
			memcpy(f->map, prev->map,
			       (size_t)cc->cols * cc->rows * sizeof(uint16_t));
		else
			memset(f->map, 0, (size_t)cc->cols * cc->rows * sizeof(uint16_t));
		return 0;
	}
	if (rows != cc->h)
		return err_at(cc, bl->line, "%d rows, %d expected", rows, cc->h);
	return map_picture(cc, bl->line, f->map);
}

static int read_anim(struct cc *cc, int b) {
	struct anim *a = &cc->anims[cc->nanims];
	const char *name = NULL;
	int loop = -1;

	a->line = cc->g->blocks[b].line;
	for (int i = 0; i < cc->g->n; i++) {
		const struct tconf_item *it = &cc->g->items[i];

		if (it->block != b)
			continue;
		if (!strcmp(it->key, "name") && !name) {
			if (!valid_name(it->value))
				return err_at(cc, it->line, "name %s: invalid", it->value);
			name = it->value;
		} else if (!strcmp(it->key, "loop") && loop < 0) {
			if (strcmp(it->value, "yes") && strcmp(it->value, "no"))
				return err_at(cc, it->line, "loop: yes or no");
			loop = !strcmp(it->value, "yes");
		} else {
			return err_at(cc, it->line, "unknown or repeated key %s", it->key);
		}
	}
	if (!name)
		return err_at(cc, a->line, "name missing");
	for (int i = 0; i < cc->nanims; i++)
		if (!strcmp(cc->names + cc->anims[i].name, name))
			return err_at(cc, a->line, "animation %s repeated", name);
	if (add_name(cc, name, &a->name) < 0)
		return err_at(cc, a->line, "names too long");
	a->loop = loop > 0;
	a->first = cc->nframes;
	a->n = 0;
	cc->nanims++;
	return 0;
}

static int read_size(struct cc *cc) {
	char tok[NTOK][TCONF_VALUE_MAX];

	for (int i = 0; i < cc->g->n; i++) {
		const struct tconf_item *it = &cc->g->items[i];

		if (it->block >= 0)
			continue;
		if (strcmp(it->key, "size") || cc->w)
			return err_at(cc, it->line, "unknown or repeated key %s", it->key);
		if (tokens(it->value, tok) != 2 ||
		    !parse_uint(tok[0], TTOA_SIZE_MAX, &cc->w) ||
		    !parse_uint(tok[1], TTOA_SIZE_MAX, &cc->h) || !cc->w || !cc->h)
			return err_at(cc, it->line, "size: width and height, 1 to 2048");
	}
	if (!cc->w)
		return err_at(cc, 0, "size missing");
	cc->cols = (cc->w + 7) / 8;
	cc->rows = (cc->h + 7) / 8;
	return 0;
}

static void diff(const struct cc *cc, int entries, const struct frame *a,
                 const struct frame *b, struct ttoa_cellchg *cells,
                 uint32_t *ncell, struct ttoa_palchg *pals, uint32_t *npal) {
	for (int i = 0; i < cc->cols * cc->rows; i++)
		if (a->map[i] != b->map[i]) {
			if (cells)
				cells[*ncell] = (struct ttoa_cellchg){(uint16_t)i, b->map[i]};
			(*ncell)++;
		}
	for (int e = 1; e < entries; e++)
		if (memcmp(&a->pal[e], &b->pal[e], sizeof(a->pal[e]))) {
			if (pals)
				pals[*npal] = (struct ttoa_palchg){(uint16_t)e, 0, b->pal[e]};
			(*npal)++;
		}
}

static void steps(const struct cc *cc, int entries, struct ttoa *out,
                  struct ttoa_anim *anims, struct ttoa_frame *frames,
                  struct ttoa_cellchg *cells, struct ttoa_palchg *pals) {
	uint32_t ncell = 0, npal = 0;
	int f = 0;

	for (int a = 0; a < cc->nanims; a++) {
		const struct anim *an = &cc->anims[a];

		if (anims)
			anims[a] = (struct ttoa_anim){an->name, an->loop ? TTOA_LOOP : 0,
			                              (uint16_t)f, (uint16_t)an->n};
		for (int k = 0; k <= an->n; k++) {
			const struct frame *from, *to;
			uint32_t c0 = ncell, p0 = npal;

			if (k == an->n && !an->loop)
				break;
			from = &cc->frames[k == 0 ? 0 : an->first + k - 1];
			to = &cc->frames[an->first + (k == an->n ? 0 : k)];
			diff(cc, entries, from, to, cells, &ncell, pals, &npal);
			if (frames)
				frames[f] = (struct ttoa_frame){
				    (uint16_t)(k == an->n ? 0 : to->ms), (uint16_t)(npal - p0),
				    ncell - c0, c0, p0};
			f++;
		}
	}
	out->nframes = f;
	out->ncellchg = ncell;
	out->npalchg = npal;
}

static int build(struct cc *cc, const char *src, size_t len, void **toa,
                 size_t *toa_len) {
	struct ttoa t = {0};
	int palette = -1, base = -1, bpp, entries;
	size_t cells, size;
	uint8_t *tiles = NULL;
	struct ttoa_anim *anims = NULL;
	struct ttoa_frame *frames = NULL;
	struct ttoa_cellchg *cellchg = NULL;
	struct ttoa_palchg *palchg = NULL;
	void *buf = NULL;
	int r = -1;

	if (tconf_parse(src, len, cc->g) < 0)
		return err_at(cc, cc->g->err_line, "%s", cc->g->err);
	if (read_size(cc) < 0)
		return -1;
	for (int b = 0; b < cc->g->nblocks; b++) {
		const struct tconf_block *bl = &cc->g->blocks[b];
		int *only = !strcmp(bl->name, "palette") ? &palette
		            : !strcmp(bl->name, "base")  ? &base
		                                         : NULL;

		if (!only && strcmp(bl->name, "anim") && strcmp(bl->name, "frame"))
			return err_at(cc, bl->line, "unknown block %s", bl->name);
		if (only && *only >= 0)
			return err_at(cc, bl->line, "%s repeated", bl->name);
		if (only)
			*only = b;
	}
	if (palette < 0 || base < 0)
		return err_at(cc, 0, "%s missing", palette < 0 ? "palette" : "base");

	cells = (size_t)cc->cols * cc->rows;
	cc->px = malloc((size_t)cc->w * cc->h);
	cc->tiles = malloc(sizeof(*cc->tiles) * TTOA_TILES_MAX);
	cc->frames = calloc((size_t)cc->g->nblocks, sizeof(*cc->frames));
	if (!cc->px || !cc->tiles || !cc->frames)
		return err_at(cc, 0, "out of memory");
	for (int i = 0; i < cc->g->nblocks; i++)
		if (!(cc->frames[i].map = malloc(cells * sizeof(uint16_t))))
			return err_at(cc, 0, "out of memory");

	if (read_palette(cc, palette) < 0 ||
	    read_frame(cc, base, NULL, &cc->frames[0]) < 0)
		return -1;
	cc->nframes = 1;
	for (int b = 0; b < cc->g->nblocks; b++) {
		const char *name = cc->g->blocks[b].name;
		struct anim *an;

		if (!strcmp(name, "anim")) {
			if (read_anim(cc, b) < 0)
				return -1;
		} else if (!strcmp(name, "frame")) {
			if (cc->nanims == 0)
				return err_at(cc, cc->g->blocks[b].line,
				              "frame before any anim");
			an = &cc->anims[cc->nanims - 1];
			if (read_frame(cc, b, &cc->frames[an->n ? cc->nframes - 1 : 0],
			               &cc->frames[cc->nframes]) < 0)
				return -1;
			cc->nframes++;
			an->n++;
		}
	}
	for (int a = 0; a < cc->nanims; a++)
		if (cc->anims[a].n == 0)
			return err_at(cc, cc->anims[a].line, "animation without frames");

	entries = cc->npal;
	bpp = entries <= 2 ? 1 : entries <= 4 ? 2 : entries <= 16 ? 4 : 8;
	entries = 1 << bpp;
	steps(cc, entries, &t, NULL, NULL, NULL, NULL);
	tiles = calloc((size_t)cc->ntiles * 8 * bpp + 1, 1);
	anims = calloc((size_t)cc->nanims + 1, sizeof(*anims));
	frames = calloc((size_t)t.nframes + 1, sizeof(*frames));
	cellchg = calloc((size_t)t.ncellchg + 1, sizeof(*cellchg));
	palchg = calloc((size_t)t.npalchg + 1, sizeof(*palchg));
	if (!tiles || !anims || !frames || !cellchg || !palchg) {
		err_at(cc, 0, "out of memory");
		goto out;
	}
	for (int i = 0; i < cc->ntiles; i++)
		for (int p = 0; p < 64; p++) {
			unsigned bit = (unsigned)(p % 8 * bpp);

			tiles[(size_t)i * 8 * bpp + p / 8 * bpp + bit / 8] |=
			    (uint8_t)(cc->tiles[i][p] << (8 - bpp - bit % 8));
		}
	steps(cc, entries, &t, anims, frames, cellchg, palchg);
	t.bpp = bpp;
	t.width = cc->w;
	t.height = cc->h;
	t.ntiles = cc->ntiles;
	t.nanims = cc->nanims;
	t.names_len = cc->names_len;
	t.palette = cc->frames[0].pal;
	t.tiles = tiles;
	t.map = cc->frames[0].map;
	t.anims = anims;
	t.frames = frames;
	t.cellchg = cellchg;
	t.palchg = palchg;
	t.names = cc->names;
	size = ttoa_size(&t);
	if (!size || !(buf = aligned_alloc(8, size))) {
		err_at(cc, 0, size ? "out of memory" : "drawing out of the limits");
		goto out;
	}
	if (ttoa_write(&t, buf, size) < 0) {
		err_at(cc, 0, "%s", t.err);
		goto out;
	}
	*toa = buf;
	*toa_len = size;
	buf = NULL;
	r = 0;
out:
	free(buf);
	free(tiles);
	free(anims);
	free(frames);
	free(cellchg);
	free(palchg);
	return r;
}

TTOA_API int ttoa_compile(const char *src, size_t len, ttoa_load_fn load,
                          void *ctx, void **toa, size_t *toa_len, char *err) {
	struct cc *cc = calloc(1, sizeof(*cc));
	int r;

	if (!cc) {
		snprintf(err, TTOA_ERR_MAX, "out of memory");
		return -1;
	}
	cc->err = err;
	cc->load = load;
	cc->ctx = ctx;
	cc->npal = 1;
	memset(cc->index, -1, sizeof(cc->index));
	if (!(cc->g = malloc(sizeof(*cc->g))))
		r = err_at(cc, 0, "out of memory");
	else
		r = build(cc, src, len, toa, toa_len);
	if (cc->frames)
		for (int i = 0; i < cc->g->nblocks; i++)
			free(cc->frames[i].map);
	for (int i = 0; i < cc->npngs; i++)
		free(cc->pngs[i].rgba);
	free(cc->frames);
	free(cc->tiles);
	free(cc->px);
	free(cc->g);
	free(cc);
	return r;
}
