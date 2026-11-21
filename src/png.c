#include "internal.h"

#include <stdlib.h>

#define WUFFS_IMPLEMENTATION
#define WUFFS_CONFIG__STATIC_FUNCTIONS
#define WUFFS_CONFIG__MODULES
#define WUFFS_CONFIG__MODULE__BASE
#define WUFFS_CONFIG__MODULE__ADLER32
#define WUFFS_CONFIG__MODULE__CRC32
#define WUFFS_CONFIG__MODULE__DEFLATE
#define WUFFS_CONFIG__MODULE__ZLIB
#define WUFFS_CONFIG__MODULE__PNG
#include <wuffs-v0.4.c>

#define PNG_SIDE_MAX 16384
#define PNG_PIXELS_MAX (16u << 20)

static const char *status(wuffs_base__status st) {
	return st.repr[0] == '#' ? st.repr + 1 : st.repr;
}

const char *toa_png_decode(const uint8_t *data, size_t len, uint8_t **rgba,
                           uint32_t *w, uint32_t *h) {
	wuffs_png__decoder *dec = wuffs_png__decoder__alloc();
	wuffs_base__io_buffer src =
	    wuffs_base__ptr_u8__reader((uint8_t *)data, len, true);
	wuffs_base__image_config ic = {0};
	wuffs_base__pixel_buffer pb = {0};
	wuffs_base__status st;
	uint8_t *px = NULL, *work = NULL;
	const char *e = NULL;
	uint64_t wl;
	size_t size;

	*rgba = NULL;
	if (!dec)
		return "out of memory";
	st = wuffs_png__decoder__decode_image_config(dec, &ic, &src);
	if (!wuffs_base__status__is_ok(&st)) {
		e = status(st);
		goto out;
	}
	*w = wuffs_base__pixel_config__width(&ic.pixcfg);
	*h = wuffs_base__pixel_config__height(&ic.pixcfg);
	if (*w == 0 || *h == 0 || *w > PNG_SIDE_MAX || *h > PNG_SIDE_MAX ||
	    (uint64_t)*w * *h > PNG_PIXELS_MAX) {
		e = "too big";
		goto out;
	}
	wuffs_base__pixel_config__set(&ic.pixcfg,
	                              WUFFS_BASE__PIXEL_FORMAT__RGBA_NONPREMUL,
	                              WUFFS_BASE__PIXEL_SUBSAMPLING__NONE, *w, *h);
	size = (size_t)*w * *h * 4;
	wl = wuffs_png__decoder__workbuf_len(dec).max_incl;
	px = malloc(size);
	work = malloc(wl ? (size_t)wl : 1);
	if (!px || !work) {
		e = "out of memory";
		goto out;
	}
	st = wuffs_base__pixel_buffer__set_from_slice(
	    &pb, &ic.pixcfg, wuffs_base__make_slice_u8(px, size));
	if (wuffs_base__status__is_ok(&st))
		st = wuffs_png__decoder__decode_frame(
		    dec, &pb, &src, WUFFS_BASE__PIXEL_BLEND__SRC,
		    wuffs_base__make_slice_u8(work, (size_t)wl), NULL);
	if (!wuffs_base__status__is_ok(&st)) {
		e = status(st);
		goto out;
	}
	*rgba = px;
	px = NULL;
out:
	free(px);
	free(work);
	free(dec);
	return e;
}
