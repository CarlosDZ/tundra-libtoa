#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <tundra/toa.h>
#include <unistd.h>

#define EXIT_OK 0
#define EXIT_FAIL 1
#define EXIT_USAGE 2

#define FILE_MAX (256u << 20)
#define SHOW_MAX (48u << 20)
#define SHOW_CHUNK 49152
#define SHOW_CELLS 1024

struct loader {
	char dir[PATH_MAX];
	int err;
};

static void usage(FILE *f) {
	fprintf(f, "usage: toa build <file.toas|file.toap> [-o <file.toa>]\n"
	           "       toa info <file.toa>\n"
	           "       toa show <file> [animation] [columns rows]\n"
	           "       toa --version\n");
}

static void *read_file(const char *path, size_t *len) {
	int fd = open(path, O_RDONLY | O_CLOEXEC), e;
	struct stat st;
	char *buf = NULL;
	size_t n = 0;

	if (fd < 0)
		return NULL;
	if (fstat(fd, &st) < 0)
		goto fail;
	if (!S_ISREG(st.st_mode) || (uint64_t)st.st_size > FILE_MAX) {
		errno = S_ISREG(st.st_mode) ? EFBIG : EINVAL;
		goto fail;
	}
	if (!(buf = aligned_alloc(8, ((size_t)st.st_size + 8) & ~(size_t)7)))
		goto fail;
	while (n < (size_t)st.st_size) {
		ssize_t r = read(fd, buf + n, (size_t)st.st_size - n);

		if (r < 0 && errno == EINTR)
			continue;
		if (r < 0)
			goto fail;
		if (r == 0)
			break;
		n += (size_t)r;
	}
	close(fd);
	*len = n;
	return buf;
fail:
	e = errno;
	free(buf);
	close(fd);
	errno = e;
	return NULL;
}

static void *load(void *ctx, const char *path, size_t *len) {
	struct loader *l = ctx;
	char full[PATH_MAX];
	void *data;

	if (path[0] != '/' && snprintf(full, sizeof(full), "%s/%s", l->dir, path) >=
	                          (int)sizeof(full)) {
		l->err = ENAMETOOLONG;
		return NULL;
	}
	if (!(data = read_file(path[0] == '/' ? path : full, len)) && !l->err)
		l->err = errno;
	return data;
}

static int write_all(int fd, const char *p, size_t n) {
	while (n) {
		ssize_t r = write(fd, p, n);

		if (r < 0 && errno == EINTR)
			continue;
		if (r < 0)
			return -1;
		p += r;
		n -= (size_t)r;
	}
	return 0;
}

static int save(const char *path, const void *data, size_t len) {
	char tmp[PATH_MAX];
	int fd, e;

	if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666)) < 0)
		return -1;
	if (write_all(fd, data, len) < 0) {
		e = errno;
		close(fd);
		unlink(tmp);
		errno = e;
		return -1;
	}
	if (close(fd) < 0 || rename(tmp, path) < 0) {
		e = errno;
		unlink(tmp);
		errno = e;
		return -1;
	}
	return 0;
}

static int build(const char *src, const char *out) {
	struct loader l = {.err = 0};
	char target[PATH_MAX], err[TTOA_ERR_MAX];
	const char *slash = strrchr(src, '/');
	size_t len, toa_len, n = strlen(src);
	void *toa;
	char *text;
	int r;

	if (slash)
		snprintf(l.dir, sizeof(l.dir), "%.*s",
		         (int)(slash - src + !(slash - src)), src);
	else
		strcpy(l.dir, ".");
	if (out)
		r = snprintf(target, sizeof(target), "%s", out);
	else if (n > 5 &&
	         (!strcmp(src + n - 5, ".toas") || !strcmp(src + n - 5, ".toap")))
		r = snprintf(target, sizeof(target), "%.*s", (int)(n - 1), src);
	else
		r = snprintf(target, sizeof(target), "%s.toa", src);
	if (r >= (int)sizeof(target)) {
		fprintf(stderr, "%s: name too long\n", src);
		return EXIT_USAGE;
	}
	if (!(text = read_file(src, &len))) {
		fprintf(stderr, "cannot read %s: %s\n", src, strerror(errno));
		return EXIT_FAIL;
	}
	if (len >= 4 && !memcmp(text, "TOAP", 4)) {
		struct ttoap p;

		if ((r = ttoap_open(text, len, &p)) < 0)
			memcpy(err, p.err, sizeof(err));
		else
			r = ttoap_build(&p, &toa, &toa_len, err);
	} else {
		r = ttoa_compile(text, len, load, &l, &toa, &toa_len, err);
	}
	free(text);
	if (r < 0) {
		if (l.err)
			fprintf(stderr, "%s: %s: %s\n", src, err, strerror(l.err));
		else
			fprintf(stderr, "%s: %s\n", src, err);
		return l.err ? EXIT_FAIL : EXIT_USAGE;
	}
	r = save(target, toa, toa_len);
	free(toa);
	if (r < 0) {
		fprintf(stderr, "cannot write %s: %s\n", target, strerror(errno));
		return EXIT_FAIL;
	}
	return EXIT_OK;
}

static void print_color(const struct ttoa *t, const struct ttoa_color *c) {
	static const struct ttoa_color clear;

	if (!memcmp(c, &clear, sizeof(clear))) {
		printf("clear\n");
		return;
	}
	if (c->kind == TTOA_FIXED)
		printf("%02x%02x%02x", c->r, c->g, c->b);
	else if (c->kind == TTOA_TERMINAL)
		printf("color%u, else %02x%02x%02x", c->ref, c->r, c->g, c->b);
	else
		printf("%s, else %02x%02x%02x", t->names + c->ref, c->r, c->g, c->b);
	if (c->alpha != 255)
		printf(", alpha %u", c->alpha);
	printf("\n");
}

static int info(const char *path) {
	static const struct ttoa_color clear;
	struct ttoa t;
	size_t len;
	void *buf = read_file(path, &len);
	int last = 0;

	if (!buf) {
		fprintf(stderr, "cannot read %s: %s\n", path, strerror(errno));
		return EXIT_FAIL;
	}
	if (ttoa_open(buf, len, &t) < 0) {
		fprintf(stderr, "%s: %s\n", path, t.err);
		free(buf);
		return EXIT_USAGE;
	}
	printf("size: %dx%d, %dx%d cells\n", t.width, t.height, t.cols, t.rows);
	printf("bytes: %zu\n", len);
	printf("bits per pixel: %d\n", t.bpp);
	printf("tiles: %d\n", t.ntiles);
	for (int e = 1; e < 1 << t.bpp; e++)
		if (memcmp(&t.palette[e], &clear, sizeof(clear)))
			last = e;
	printf("palette:\n");
	for (int e = 0; e <= last; e++) {
		printf("  %d ", e);
		print_color(&t, &t.palette[e]);
	}
	if (t.nanims)
		printf("animations:\n");
	for (int a = 0; a < t.nanims; a++) {
		const struct ttoa_anim *an = &t.anims[a];

		printf("  %s:", t.names + an->name);
		for (int k = 0; k < an->nframes; k++)
			printf(" %u", t.frames[an->first + k].duration);
		printf(" ms%s\n", an->flags & TTOA_LOOP ? ", loop" : "");
	}
	free(buf);
	if (fflush(stdout) == EOF) {
		perror("write error");
		return EXIT_FAIL;
	}
	return EXIT_OK;
}

static const char b64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static size_t encode(const unsigned char *in, size_t n, char *out) {
	size_t o = 0;

	for (size_t i = 0; i < n; i += 3) {
		uint32_t v = (uint32_t)in[i] << 16;

		if (i + 1 < n)
			v |= (uint32_t)in[i + 1] << 8;
		if (i + 2 < n)
			v |= in[i + 2];
		out[o++] = b64[v >> 18 & 63];
		out[o++] = b64[v >> 12 & 63];
		out[o++] = i + 1 < n ? b64[v >> 6 & 63] : '=';
		out[o++] = i + 2 < n ? b64[v & 63] : '=';
	}
	return o;
}

static const char *kind_of(const unsigned char *p, size_t n) {
	if (n >= 3 && !memcmp(p, "TOA", 3))
		return "toa";
	if (n >= 8 && !memcmp(p, "\x89PNG\r\n\x1a\n", 8))
		return "png";
	if (n >= 3 && !memcmp(p, "\xff\xd8\xff", 3))
		return "jpeg";
	return NULL;
}

static int number(const char *s, long *out) {
	char *end;
	long v;

	if (!*s || *s < '0' || *s > '9')
		return -1;
	v = strtol(s, &end, 10);
	if (*end || v < 1 || v > SHOW_CELLS)
		return -1;
	*out = v;
	return 0;
}

static int name_ok(const char *s) {
	size_t n = strlen(s);

	if (!n || n > TTOA_NAME_MAX)
		return 0;
	for (size_t i = 0; i < n; i++)
		if (s[i] <= ' ' || s[i] == ';' || s[i] == 0x7f)
			return 0;
	return 1;
}

static int show(int argc, char **argv) {
	const char *path = argv[2], *anim = NULL, *term = getenv("TERM");
	long cols = 0, rows = 0;
	unsigned char *data;
	size_t len;
	int k = 3;

	if (k < argc && number(argv[k], &cols) < 0) {
		if (!name_ok(argv[k])) {
			usage(stderr);
			return EXIT_USAGE;
		}
		anim = argv[k++];
	}
	if (k < argc && (argc - k != 2 || number(argv[k], &cols) < 0 ||
	                 number(argv[k + 1], &rows) < 0)) {
		usage(stderr);
		return EXIT_USAGE;
	}
	if (!term || strncmp(term, "frost", 5)) {
		fprintf(stderr, "toa: this terminal does not show graphics\n");
		return EXIT_FAIL;
	}
	if (!(data = read_file(path, &len))) {
		fprintf(stderr, "cannot read %s: %s\n", path, strerror(errno));
		return EXIT_FAIL;
	}
	const char *kind = len <= SHOW_MAX ? kind_of(data, len) : NULL;
	if (!kind) {
		fprintf(stderr, "%s: not a .toa, a PNG or a JPEG\n", path);
		free(data);
		return EXIT_USAGE;
	}
	if (!cols) {
		cols = !strcmp(kind, "toa") ? 8 : 40;
		rows = !strcmp(kind, "toa") ? 4 : 20;
	}
	char *line = malloc(SHOW_CHUNK / 3 * 4 + 64);
	unsigned id = 1 + (unsigned)getpid() % 65535;
	int r = line ? 0 : -1;

	for (size_t at = 0; r == 0 && at < len; at += SHOW_CHUNK) {
		size_t n = len - at < SHOW_CHUNK ? len - at : SHOW_CHUNK;
		int last = at + n == len;
		int head = snprintf(line, 64, "\033_frost image %u %s ", id,
		                    last ? "data" : "part");
		size_t m = (size_t)head + encode(data + at, n, line + head);
		line[m++] = '\033';
		line[m++] = '\\';
		r = write_all(1, line, m);
	}
	if (r == 0) {
		int m = snprintf(
		    line, 160,
		    "\033_frost layer %u above; draw %u 0 0 %ld %ld%s%s\033\\", id, id,
		    cols, rows, anim ? " anim " : "", anim ? anim : "");
		r = write_all(1, line, (size_t)m);
	}
	for (long i = 0; r == 0 && i < rows; i++)
		r = write_all(1, "\n", 1);
	free(line);
	free(data);
	if (r < 0) {
		perror("write error");
		return EXIT_FAIL;
	}
	return EXIT_OK;
}

int main(int argc, char **argv) {
	if (argc == 2 && !strcmp(argv[1], "--version")) {
		printf("toa %s\n", ttoa_version());
		return EXIT_OK;
	}
	if (argc == 2 && (!strcmp(argv[1], "--help") || !strcmp(argv[1], "-h"))) {
		usage(stdout);
		return EXIT_OK;
	}
	if (argc == 3 && !strcmp(argv[1], "build"))
		return build(argv[2], NULL);
	if (argc == 5 && !strcmp(argv[1], "build") && !strcmp(argv[3], "-o"))
		return build(argv[2], argv[4]);
	if (argc == 3 && !strcmp(argv[1], "info"))
		return info(argv[2]);
	if (argc >= 3 && argc <= 6 && !strcmp(argv[1], "show"))
		return show(argc, argv);
	usage(stderr);
	return EXIT_USAGE;
}
