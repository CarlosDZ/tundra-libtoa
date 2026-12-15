#ifndef TTOA_INTERNAL_H
#define TTOA_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#define TTOA_API __attribute__((visibility("default")))

struct ttoa_color;

int toa_fail(char *err, const char *fmt, ...);
int toa_name_ok(const char *names, size_t len, size_t off);
int toa_color_ok(const char *names, size_t len, const struct ttoa_color *c);
int toa_check_names(const char *names, size_t len, char *err);

static inline size_t toa_pad8(size_t n) { return (n + 7) & ~(size_t)7; }

const char *toa_png_decode(const uint8_t *data, size_t len, uint8_t **rgba,
                           uint32_t *w, uint32_t *h);

static inline int name_char(char c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
	       (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
}

#endif
