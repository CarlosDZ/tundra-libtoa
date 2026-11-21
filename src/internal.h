#ifndef TTOA_INTERNAL_H
#define TTOA_INTERNAL_H

#define TTOA_API __attribute__((visibility("default")))

static inline int name_char(char c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
	       (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
}

#endif
