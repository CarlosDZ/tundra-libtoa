#ifndef TTOA_INTERNAL_H
#define TTOA_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#define TTOA_API __attribute__((visibility("default")))

const char *toa_png_decode(const uint8_t *data, size_t len, uint8_t **rgba,
                           uint32_t *w, uint32_t *h);

static inline int name_char(char c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
	       (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
}

#endif
