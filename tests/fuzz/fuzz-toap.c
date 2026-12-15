#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/toa.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	uint8_t *buf = malloc(size ? size : 1);
	void *toa = NULL;
	struct ttoap p;
	struct ttoa t;
	size_t len;
	char err[TTOA_ERR_MAX];

	memcpy(buf, data, size);
	if (ttoap_open(buf, size, &p) == 0 &&
	    ttoap_build(&p, &toa, &len, err) == 0) {
		if (ttoa_open(toa, len, &t) < 0)
			abort();
		free(toa);
	}
	free(buf);
	return 0;
}

