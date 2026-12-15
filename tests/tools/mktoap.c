#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/toa.h>

static void *slurp(const char *path, size_t *len) {
	FILE *f = fopen(path, "rb");
	char *buf = NULL;
	long n;

	if (!f)
		return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 &&
	    fseek(f, 0, SEEK_SET) == 0 &&
	    (buf = aligned_alloc(8, ((size_t)n + 8) & ~(size_t)7)) &&
	    fread(buf, 1, (size_t)n, f) == (size_t)n)
		*len = (size_t)n;
	else {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	return buf;
}

static void cells_of(const uint16_t *map, size_t n, uint32_t *out) {
	for (size_t i = 0; i < n; i++)
		out[i] = (map[i] & TTOA_CELL_TILE) |
		         (map[i] & TTOA_CELL_HFLIP ? TTOAP_CELL_HFLIP : 0) |
		         (map[i] & TTOA_CELL_VFLIP ? TTOAP_CELL_VFLIP : 0);
}

int main(int argc, char **argv) {
	static const char text[] = "Layer";
	static const struct ttoap_layer layer = {0, 0};
	struct ttoa t;
	struct ttoa_color pal[256];
	size_t len = 0, cells, size;
	void *in, *out;
	FILE *f;
	int nframes = 1, k = 1, entries;
	uint32_t npal = 0;

	if (argc != 3) {
		fprintf(stderr, "usage: mktoap <file.toa> <file.toap>\n");
		return 2;
	}
	if (!(in = slurp(argv[1], &len)) || ttoa_open(in, len, &t) < 0) {
		fprintf(stderr, "mktoap: %s: %s\n", argv[1], in ? t.err : "unreadable");
		return 1;
	}
	entries = 1 << t.bpp;
	cells = (size_t)t.cols * (size_t)t.rows;
	for (int a = 0; a < t.nanims; a++)
		nframes += t.anims[a].nframes;

	uint32_t *maps = calloc((size_t)nframes * cells, sizeof(*maps));
	uint32_t *cels = calloc((size_t)nframes, sizeof(*cels));
	struct ttoap_frame *frames = calloc((size_t)nframes, sizeof(*frames));
	struct ttoa_palchg *palchg =
	    calloc((size_t)nframes * (size_t)entries, sizeof(*palchg));
	struct ttoa_anim *anims = calloc((size_t)t.nanims + 1, sizeof(*anims));
	uint8_t *tiles = calloc((size_t)t.ntiles * 64 + 1, 1);
	uint16_t *map = malloc(cells * sizeof(*map));

	if (!maps || !cels || !frames || !palchg || !anims || !tiles || !map) {
		fprintf(stderr, "mktoap: out of memory\n");
		return 1;
	}
	for (int i = 0; i < t.ntiles; i++)
		for (int p = 0; p < 64; p++)
			tiles[(size_t)i * 64 + (size_t)p] =
			    (uint8_t)ttoa_pixel(ttoa_tile(&t, i + 1), t.bpp, p % 8, p / 8);
	cells_of(t.map, cells, maps);
	cels[0] = 1;
	for (int a = 0; a < t.nanims; a++) {
		const struct ttoa_anim *an = &t.anims[a];

		anims[a] =
		    (struct ttoa_anim){an->name, an->flags, (uint16_t)k, an->nframes};
		memcpy(map, t.map, cells * sizeof(*map));
		memcpy(pal, t.palette, (size_t)entries * sizeof(*pal));
		for (int j = 0; j < an->nframes; j++, k++) {
			uint32_t first = npal;

			ttoa_step(&t, an->first + j, map, pal);
			for (int e = 1; e < entries; e++)
				if (memcmp(&pal[e], &t.palette[e], sizeof(pal[e])))
					palchg[npal++] =
					    (struct ttoa_palchg){(uint16_t)e, 0, pal[e]};
			frames[k] = (struct ttoap_frame){t.frames[an->first + j].duration,
			                                 (uint16_t)(npal - first), first};
			cells_of(map, cells, maps + (size_t)k * cells);
			cels[k] = (uint32_t)k + 1;
		}
	}

	struct ttoap p = {
	    .width = t.width,
	    .height = t.height,
	    .npal = entries,
	    .nlayers = 1,
	    .nanims = t.nanims,
	    .nframes = nframes,
	    .npalchg = npal,
	    .nmaps = (uint32_t)nframes,
	    .ntiles = (uint32_t)t.ntiles,
	    .names_len = t.names_len,
	    .text_len = sizeof(text),
	    .palette = t.palette,
	    .layers = &layer,
	    .anims = anims,
	    .frames = frames,
	    .palchg = palchg,
	    .cels = cels,
	    .maps = maps,
	    .tiles = tiles,
	    .names = t.names,
	    .text = text,
	};
	size = ttoap_size(&p);
	if (!size || !(out = aligned_alloc(8, (size + 7) & ~(size_t)7)) ||
	    ttoap_write(&p, out, size) < 0) {
		fprintf(stderr, "mktoap: %s\n", size ? p.err : "out of the limits");
		return 1;
	}
	if (!(f = fopen(argv[2], "wb")) || fwrite(out, 1, size, f) != size ||
	    fclose(f) != 0) {
		perror("mktoap write error");
		return 1;
	}
	return 0;
}
