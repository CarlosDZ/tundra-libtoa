#include "internal.h"

#include <string.h>
#include <tundra/toa.h>

_Static_assert(sizeof(struct ttoap_layer) == 8, "ttoap_layer");
_Static_assert(sizeof(struct ttoap_frame) == 8, "ttoap_frame");
_Static_assert(sizeof(struct ttoap_ramp) == 12, "ttoap_ramp");

struct toap_header {
	char magic[4];
	uint8_t format;
	uint8_t reserved;
	uint16_t npal;
	uint16_t width;
	uint16_t height;
	uint16_t nlayers;
	uint16_t nanims;
	uint16_t nframes;
	uint16_t nramps;
	uint16_t nrefs;
	uint16_t names_len;
	uint32_t npalchg;
	uint32_t nmaps;
	uint32_t ntiles;
	uint32_t nramp_entries;
	uint32_t text_len;
	uint32_t reserved2;
};
_Static_assert(sizeof(struct toap_header) == 48, "toap_header");

enum {
	Q_PALETTE,
	Q_LAYERS,
	Q_ANIMS,
	Q_FRAMES,
	Q_PALCHG,
	Q_CELS,
	Q_MAPS,
	Q_TILES,
	Q_RAMPS,
	Q_RAMP_ENTRIES,
	Q_REFS,
	Q_NAMES,
	Q_TEXT,
	NQ
};

static const char *toap_limits(const struct ttoap *p) {
	if (p->width < 1 || p->width > TTOA_SIZE_MAX || p->height < 1 ||
	    p->height > TTOA_SIZE_MAX)
		return "size out of 1 to 2048";
	if (p->npal < 1 || p->npal > TTOAP_PALETTE_MAX)
		return "palette not 1 to 256 colors";
	if (p->nlayers < 1 || p->nlayers > TTOAP_LAYERS_MAX)
		return "layers not 1 to 256";
	if (p->nanims < 0 || p->nanims > TTOA_ANIMS_MAX)
		return "more than 255 animations";
	if (p->nframes < 1 || p->nframes > TTOA_FRAMES_MAX)
		return "frames not 1 to 65535";
	if (p->nramps < 0 || p->nramps > TTOAP_RAMPS_MAX)
		return "more than 256 ramps";
	if (p->nrefs < 0 || p->nrefs > TTOAP_REFS_MAX)
		return "more than 256 references";
	if (p->ntiles > TTOAP_CELL_TILE)
		return "more than 1073741823 tiles";
	if (p->names_len > TTOA_NAMES_MAX)
		return "names longer than 65535 bytes";
	if ((uint64_t)p->text_len > UINT32_MAX)
		return "text longer than 4 GiB";
	return NULL;
}

static uint64_t toap_layout(const struct ttoap *p, uint64_t off[NQ],
                            uint64_t len[NQ]) {
	uint64_t pos = sizeof(struct toap_header);
	uint64_t cells = (uint64_t)p->cols * (uint64_t)p->rows;

	len[Q_PALETTE] = (uint64_t)p->npal * sizeof(struct ttoa_color);
	len[Q_LAYERS] = (uint64_t)p->nlayers * sizeof(struct ttoap_layer);
	len[Q_ANIMS] = (uint64_t)p->nanims * sizeof(struct ttoa_anim);
	len[Q_FRAMES] = (uint64_t)p->nframes * sizeof(struct ttoap_frame);
	len[Q_PALCHG] = (uint64_t)p->npalchg * sizeof(struct ttoa_palchg);
	len[Q_CELS] = (uint64_t)p->nframes * (uint64_t)p->nlayers * 4;
	len[Q_MAPS] = (uint64_t)p->nmaps * cells * 4;
	len[Q_TILES] = (uint64_t)p->ntiles * 64;
	len[Q_RAMPS] = (uint64_t)p->nramps * sizeof(struct ttoap_ramp);
	len[Q_RAMP_ENTRIES] = p->nramp_entries;
	len[Q_REFS] = (uint64_t)p->nrefs * 4;
	len[Q_NAMES] = p->names_len;
	len[Q_TEXT] = p->text_len;
	for (int i = 0; i < NQ; i++) {
		off[i] = pos;
		pos += (len[i] + 7) & ~(uint64_t)7;
	}
	return pos;
}

static int toap_utf8_len(const unsigned char *s, size_t left) {
	unsigned c = s[0], cp;
	int n;

	if (c < 0x20 || c == 0x7f)
		return 0;
	if (c < 0x80)
		return 1;
	n = c < 0xc2 ? 0 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : c < 0xf5 ? 4 : 0;
	if (n == 0 || (size_t)n > left)
		return 0;
	cp = c & (0x7fu >> n);
	for (int k = 1; k < n; k++) {
		if ((s[k] & 0xc0) != 0x80)
			return 0;
		cp = cp << 6 | (s[k] & 0x3fu);
	}
	if ((n == 3 && cp < 0x800) || (n == 4 && (cp < 0x10000 || cp > 0x10ffff)) ||
	    (cp >= 0xd800 && cp <= 0xdfff) || cp < 0xa0)
		return 0;
	return n;
}

static int toap_check_text(struct ttoap *t) {
	const unsigned char *s = (const unsigned char *)t->text;
	size_t start = 0, i = 0;

	if (t->text_len == 0)
		return 0;
	if (s[t->text_len - 1] != '\0')
		return toa_fail(t->err, "text not NUL-terminated");
	while (i < t->text_len) {
		int n;

		if (s[i] == '\0') {
			if (i == start || i - start > TTOAP_TEXT_MAX)
				return toa_fail(t->err, "text at %zu: not 1 to 4095 bytes",
				                start);
			start = ++i;
			continue;
		}
		if ((n = toap_utf8_len(s + i, t->text_len - i)) == 0)
			return toa_fail(t->err, "text at %zu: not printable UTF-8", start);
		i += (size_t)n;
	}
	return 0;
}

static int toap_text_ok(const struct ttoap *t, uint32_t off, size_t max) {
	return off < t->text_len && (off == 0 || t->text[off - 1] == '\0') &&
	       strlen(t->text + off) <= max;
}

static int toap_check_palette(struct ttoap *t) {
	static const struct ttoa_color clear;

	if (memcmp(&t->palette[0], &clear, sizeof(clear)) != 0)
		return toa_fail(t->err, "palette entry 0 not transparent");
	for (int i = 1; i < t->npal; i++)
		if (!toa_color_ok(t->names, t->names_len, &t->palette[i]))
			return toa_fail(t->err, "palette entry %d: invalid color", i);
	return 0;
}

static int toap_check_layers(struct ttoap *t) {
	for (int i = 0; i < t->nlayers; i++) {
		const struct ttoap_layer *l = &t->layers[i];

		if (!toap_text_ok(t, l->name, TTOAP_LABEL_MAX))
			return toa_fail(t->err, "layer %d: invalid name", i);
		if (l->flags & ~(uint32_t)(TTOAP_HIDDEN | TTOAP_LOCKED))
			return toa_fail(t->err, "layer %d: unknown flags", i);
	}
	return 0;
}

static int toap_check_anims(struct ttoap *t) {
	int f = 1;

	for (int a = 0; a < t->nanims; a++) {
		const struct ttoa_anim *an = &t->anims[a];

		if (!toa_name_ok(t->names, t->names_len, an->name))
			return toa_fail(t->err, "animation %d: invalid name", a);
		for (int b = 0; b < a; b++)
			if (!strcmp(t->names + t->anims[b].name, t->names + an->name))
				return toa_fail(t->err, "animation %d: repeated name", a);
		if (an->flags & ~TTOA_LOOP)
			return toa_fail(t->err, "animation %d: unknown flags", a);
		if (an->nframes == 0 || an->first != f || an->nframes > t->nframes - f)
			return toa_fail(t->err, "animation %d: frames out of place", a);
		f += an->nframes;
	}
	if (f != t->nframes)
		return toa_fail(t->err, "frames outside the animations");
	return 0;
}

static int toap_check_frames(struct ttoap *t) {
	uint32_t seen[TTOAP_PALETTE_MAX] = {0}, pals = 0;

	for (int k = 0; k < t->nframes; k++) {
		const struct ttoap_frame *fr = &t->frames[k];

		if ((fr->duration == 0) != (k == 0))
			return toa_fail(t->err, "frame %d: invalid duration", k);
		if (k == 0 && fr->npal)
			return toa_fail(t->err, "the base changes palette entries");
		if (fr->pal_first != pals || fr->npal > t->npalchg - pals)
			return toa_fail(t->err, "frame %d: changes out of place", k);
		for (uint32_t i = pals; i < pals + fr->npal; i++) {
			const struct ttoa_palchg *c = &t->palchg[i];

			if (c->entry == 0 || c->entry >= t->npal || c->reserved ||
			    seen[c->entry] == (uint32_t)k + 1 ||
			    !toa_color_ok(t->names, t->names_len, &c->color))
				return toa_fail(t->err, "palette change %u: invalid", i);
			seen[c->entry] = (uint32_t)k + 1;
		}
		pals += fr->npal;
	}
	if (pals != t->npalchg)
		return toa_fail(t->err, "changes outside the frames");
	return 0;
}

static int toap_check_cels(struct ttoap *t) {
	size_t n = (size_t)t->nframes * (size_t)t->nlayers;

	for (size_t i = 0; i < n; i++)
		if (t->cels[i] > t->nmaps)
			return toa_fail(t->err, "cel %zu: no such map", i);
	return 0;
}

static int toap_check_maps(struct ttoap *t) {
	size_t n = (size_t)t->nmaps * (size_t)t->cols * (size_t)t->rows;

	for (size_t i = 0; i < n; i++) {
		uint32_t v = t->maps[i], tile = v & TTOAP_CELL_TILE;

		if (tile == 0 ? v != 0 : tile > t->ntiles)
			return toa_fail(t->err, "map cell %zu: invalid value", i);
	}
	return 0;
}

static int toap_check_tiles(struct ttoap *t) {
	size_t n = (size_t)t->ntiles * 64;

	for (size_t i = 0; i < n; i++)
		if (t->tiles[i] >= t->npal)
			return toa_fail(t->err, "tile %zu: pixel out of the palette",
			                i / 64 + 1);
	return 0;
}

static int toap_check_ramps(struct ttoap *t) {
	uint32_t at = 0;

	for (int r = 0; r < t->nramps; r++) {
		const struct ttoap_ramp *rp = &t->ramps[r];

		if (!toap_text_ok(t, rp->name, TTOAP_LABEL_MAX))
			return toa_fail(t->err, "ramp %d: invalid name", r);
		if (rp->first != at || rp->n == 0 || rp->n > TTOAP_PALETTE_MAX ||
		    rp->n > t->nramp_entries - at)
			return toa_fail(t->err, "ramp %d: entries out of place", r);
		at += rp->n;
	}
	if (at != t->nramp_entries)
		return toa_fail(t->err, "ramp entries outside the ramps");
	for (uint32_t i = 0; i < t->nramp_entries; i++)
		if (t->ramp_entries[i] == 0 || t->ramp_entries[i] >= t->npal)
			return toa_fail(t->err, "ramp entry %u: not a palette color", i);
	return 0;
}

static int toap_check_refs(struct ttoap *t) {
	for (int r = 0; r < t->nrefs; r++)
		if (!toap_text_ok(t, t->refs[r], TTOAP_TEXT_MAX))
			return toa_fail(t->err, "reference %d: invalid path", r);
	return 0;
}

static int toap_check(const uint8_t *p, size_t len, struct ttoap *t) {
	struct toap_header h;
	uint64_t off[NQ], sl[NQ], size;
	const char *e;

	if ((uintptr_t)p % 8)
		return toa_fail(t->err, "buffer not aligned to 8 bytes");
	if (len < sizeof(h))
		return toa_fail(t->err, "file too short");
	memcpy(&h, p, sizeof(h));
	if (memcmp(h.magic, "TOAP", 4) != 0)
		return toa_fail(t->err, "not a toap file");
	if (h.format != TTOAP_FORMAT)
		return toa_fail(t->err, "format %d not supported", h.format);
	if (h.reserved || h.reserved2)
		return toa_fail(t->err, "reserved fields not zero");
	t->width = h.width;
	t->height = h.height;
	t->cols = (h.width + 7) / 8;
	t->rows = (h.height + 7) / 8;
	t->npal = h.npal;
	t->nlayers = h.nlayers;
	t->nanims = h.nanims;
	t->nframes = h.nframes;
	t->nramps = h.nramps;
	t->nrefs = h.nrefs;
	t->npalchg = h.npalchg;
	t->nmaps = h.nmaps;
	t->ntiles = h.ntiles;
	t->nramp_entries = h.nramp_entries;
	t->names_len = h.names_len;
	t->text_len = h.text_len;
	if ((e = toap_limits(t)))
		return toa_fail(t->err, "%s", e);
	size = toap_layout(t, off, sl);
	if (size != len)
		return toa_fail(t->err, "%zu bytes, %llu expected", len,
		                (unsigned long long)size);
	for (int i = 0; i < NQ; i++)
		for (size_t j = off[i] + sl[i]; j < off[i] + toa_pad8(sl[i]); j++)
			if (p[j])
				return toa_fail(t->err, "padding not zero");
	t->palette = (const void *)(p + off[Q_PALETTE]);
	t->layers = (const void *)(p + off[Q_LAYERS]);
	t->anims = (const void *)(p + off[Q_ANIMS]);
	t->frames = (const void *)(p + off[Q_FRAMES]);
	t->palchg = (const void *)(p + off[Q_PALCHG]);
	t->cels = (const void *)(p + off[Q_CELS]);
	t->maps = (const void *)(p + off[Q_MAPS]);
	t->tiles = p + off[Q_TILES];
	t->ramps = (const void *)(p + off[Q_RAMPS]);
	t->ramp_entries = p + off[Q_RAMP_ENTRIES];
	t->refs = (const void *)(p + off[Q_REFS]);
	t->names = (const char *)(p + off[Q_NAMES]);
	t->text = (const char *)(p + off[Q_TEXT]);
	if (toa_check_names(t->names, t->names_len, t->err) < 0 ||
	    toap_check_text(t) < 0 || toap_check_palette(t) < 0 ||
	    toap_check_layers(t) < 0 || toap_check_anims(t) < 0 ||
	    toap_check_frames(t) < 0 || toap_check_cels(t) < 0 ||
	    toap_check_maps(t) < 0 || toap_check_tiles(t) < 0 ||
	    toap_check_ramps(t) < 0 || toap_check_refs(t) < 0)
		return -1;
	return 0;
}

TTOA_API int ttoap_open(const void *buf, size_t len, struct ttoap *p) {
	char err[sizeof(p->err)];

	memset(p, 0, sizeof(*p));
	if (toap_check(buf, len, p) == 0)
		return 0;
	memcpy(err, p->err, sizeof(err));
	memset(p, 0, sizeof(*p));
	memcpy(p->err, err, sizeof(err));
	return -1;
}

TTOA_API size_t ttoap_size(const struct ttoap *p) {
	struct ttoap c = *p;
	uint64_t off[NQ], len[NQ], size;

	c.cols = (p->width + 7) / 8;
	c.rows = (p->height + 7) / 8;
	if (toap_limits(&c))
		return 0;
	size = toap_layout(&c, off, len);
	return size > SIZE_MAX ? 0 : (size_t)size;
}

TTOA_API int ttoap_write(struct ttoap *p, void *buf, size_t len) {
	struct ttoap c = *p, back;
	uint64_t off[NQ], sl[NQ], size;
	uint8_t *out = buf;
	const char *e;

	c.cols = (p->width + 7) / 8;
	c.rows = (p->height + 7) / 8;
	if ((e = toap_limits(&c)))
		return toa_fail(p->err, "%s", e);
	size = toap_layout(&c, off, sl);
	if ((uintptr_t)out % 8)
		return toa_fail(p->err, "buffer not aligned to 8 bytes");
	if (len < size)
		return toa_fail(p->err, "buffer of %zu bytes, %llu needed", len,
		                (unsigned long long)size);

	const void *src[NQ] = {
	    [Q_PALETTE] = p->palette, [Q_LAYERS] = p->layers,
	    [Q_ANIMS] = p->anims,     [Q_FRAMES] = p->frames,
	    [Q_PALCHG] = p->palchg,   [Q_CELS] = p->cels,
	    [Q_MAPS] = p->maps,       [Q_TILES] = p->tiles,
	    [Q_RAMPS] = p->ramps,     [Q_RAMP_ENTRIES] = p->ramp_entries,
	    [Q_REFS] = p->refs,       [Q_NAMES] = p->names,
	    [Q_TEXT] = p->text,
	};
	struct toap_header h = {
	    .magic = {'T', 'O', 'A', 'P'},
	    .format = TTOAP_FORMAT,
	    .npal = (uint16_t)p->npal,
	    .width = (uint16_t)p->width,
	    .height = (uint16_t)p->height,
	    .nlayers = (uint16_t)p->nlayers,
	    .nanims = (uint16_t)p->nanims,
	    .nframes = (uint16_t)p->nframes,
	    .nramps = (uint16_t)p->nramps,
	    .nrefs = (uint16_t)p->nrefs,
	    .names_len = (uint16_t)p->names_len,
	    .npalchg = p->npalchg,
	    .nmaps = p->nmaps,
	    .ntiles = p->ntiles,
	    .nramp_entries = p->nramp_entries,
	    .text_len = (uint32_t)p->text_len,
	};

	for (int i = 0; i < NQ; i++)
		if (sl[i] && !src[i])
			return toa_fail(p->err, "section %d missing", i);
	memset(out, 0, (size_t)size);
	memcpy(out, &h, sizeof(h));
	for (int i = 0; i < NQ; i++)
		if (sl[i])
			memcpy(out + off[i], src[i], (size_t)sl[i]);
	if (ttoap_open(out, (size_t)size, &back) < 0) {
		memcpy(p->err, back.err, sizeof(p->err));
		return -1;
	}
	return 0;
}
