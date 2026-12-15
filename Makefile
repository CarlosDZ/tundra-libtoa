CC = gcc
VERSION = $(shell grep '^version=' metapkg | cut -d= -f2)

SOMAJOR = 0
LIB = libtundra-toa.so
SONAME = $(LIB).$(SOMAJOR)

TUNDRA_STD  = -std=c11
TUNDRA_DEFS = -D_GNU_SOURCE -DTTOA_VERSION=\"$(VERSION)\"
TUNDRA_INC  = -Iinclude -Isrc
TUNDRA_PIC  = -fPIC -fvisibility=hidden
TUNDRA_SO   = -shared -Wl,-soname,$(SONAME)
TUNDRA_LIBS = -ltundra-conf

CONF_DEV ?= $(wildcard ../tundra-libconf)
ifneq ($(CONF_DEV),)
CONF_BUILD   = $(abspath $(CONF_DEV))/build
TUNDRA_INC  += -I$(CONF_DEV)/include
TUNDRA_LIBS := -L$(CONF_BUILD) $(TUNDRA_LIBS)
TEST_RPATH  += -Wl,-rpath,$(CONF_BUILD)
TEST_ENV     = LD_LIBRARY_PATH=$(CONF_BUILD)
endif

CFLAGS ?= -Wall -Wextra -O2

BUILD = build
SRCS = $(wildcard src/*.c)
HDRS = $(wildcard src/*.h include/tundra/*.h)
OBJS = $(SRCS:src/%.c=$(BUILD)/%.o)
DEPS = $(OBJS:.o=.d)

TARGET = $(BUILD)/$(SONAME)
CLI = $(BUILD)/toa

all: $(TARGET) $(CLI)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(TUNDRA_SO) -o $@ $(OBJS) $(TUNDRA_LIBS)
	ln -sf $(SONAME) $(BUILD)/$(LIB)

$(BUILD)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_PIC) $(TUNDRA_INC) $(TUNDRA_DEFS) -MMD -MP -c $< -o $@

-include $(DEPS)

$(CLI): cli/toa.c include/tundra/toa.h $(TARGET)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Iinclude -D_GNU_SOURCE \
		-o $@ cli/toa.c -L$(BUILD) -ltundra-toa $(TUNDRA_LIBS)

$(OBJS): Makefile metapkg

clean:
	rm -rf $(BUILD)

TEST_BUILD = $(BUILD)/test
UNIT_FLAGS = -g -fsanitize=address,undefined -fno-omit-frame-pointer
UNIT_TESTS = $(patsubst tests/unit/%.c,$(TEST_BUILD)/unit/%,$(wildcard tests/unit/*.c))

$(TEST_BUILD)/unit/%: tests/unit/%.c tests/unit/test.h $(SRCS) $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_INC) -Itests/unit \
		-D_GNU_SOURCE -DTTOA_VERSION=\"$(VERSION)-test\" -o $@ $< \
		$(TUNDRA_LIBS) $(TEST_RPATH)

check-unit: $(UNIT_TESTS)
	@rc=0; for t in $(UNIT_TESTS); do echo "# $$t"; $$t || rc=1; done; exit $$rc

$(TEST_BUILD)/abi/t-link: tests/abi/t-link.c tests/unit/test.h $(TARGET)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) -Iinclude -Itests/unit -o $@ $< \
		-L$(BUILD) -Wl,-rpath,$(CURDIR)/$(BUILD) -ltundra-toa \
		$(TUNDRA_LIBS) $(TEST_RPATH)

$(TEST_BUILD)/tools/mkpng: tests/tools/mkpng.c tests/unit/png-encode.h
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) -Itests/unit -o $@ $<

$(TEST_BUILD)/tools/mktoap: tests/tools/mktoap.c include/tundra/toa.h $(TARGET)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) -Iinclude -o $@ $< \
		-L$(BUILD) -Wl,-rpath,$(CURDIR)/$(BUILD) -ltundra-toa \
		$(TUNDRA_LIBS) $(TEST_RPATH)

CLI_ENV = LD_LIBRARY_PATH=$(CURDIR)/$(BUILD)$(if $(CONF_BUILD),:$(CONF_BUILD))

check: check-unit $(TEST_BUILD)/abi/t-link $(CLI) $(TEST_BUILD)/tools/mkpng \
		$(TEST_BUILD)/tools/mktoap
	@echo "# $(TEST_BUILD)/abi/t-link"; $(TEST_ENV) $(TEST_BUILD)/abi/t-link $(VERSION)
	@sh tests/abi/symbols.sh $(TARGET)
	@echo "# tests/cli/t-toa.sh"; $(CLI_ENV) sh tests/cli/t-toa.sh $(VERSION)

FUZZ_CC = clang
FUZZ_TIME = 60
FUZZ_BUILD = $(BUILD)/fuzz
FUZZ_FLAGS = -g -O1 -fno-omit-frame-pointer -fno-sanitize-recover=all \
             -fsanitize=fuzzer,address,undefined

$(FUZZ_BUILD)/fuzz-toap: tests/fuzz/fuzz-toap.c $(SRCS) $(HDRS)
	@mkdir -p $(dir $@)
	$(FUZZ_CC) $(TUNDRA_STD) $(CPPFLAGS) $(FUZZ_FLAGS) $(TUNDRA_INC) \
		-D_GNU_SOURCE -DTTOA_VERSION=\"$(VERSION)-fuzz\" -o $@ $< $(SRCS) \
		$(TUNDRA_LIBS) $(TEST_RPATH)

fuzz: $(FUZZ_BUILD)/fuzz-toap $(CLI) $(TEST_BUILD)/tools/mktoap
	@rm -rf $(FUZZ_BUILD)/corpus && mkdir -p $(FUZZ_BUILD)/corpus
	@$(CLI_ENV) $(CLI) build tests/fuzz/seed.toas -o $(FUZZ_BUILD)/seed.toa
	@$(TEST_BUILD)/tools/mktoap $(FUZZ_BUILD)/seed.toa \
		$(FUZZ_BUILD)/corpus/seed.toap
	$(FUZZ_BUILD)/fuzz-toap -max_total_time=$(FUZZ_TIME) -max_len=4096 \
		$(FUZZ_BUILD)/corpus

.PHONY: all install uninstall clean check check-unit fuzz

PREFIX ?= /usr
DESTDIR ?=
NAME = tundra-libtoa

install: $(TARGET) $(CLI)
	install -Dm755 $(CLI) $(DESTDIR)$(PREFIX)/bin/toa
	install -Dm755 $(TARGET) $(DESTDIR)$(PREFIX)/lib/$(SONAME)
	ln -sf $(SONAME) $(DESTDIR)$(PREFIX)/lib/$(LIB)
	install -Dm644 include/tundra/toa.h $(DESTDIR)$(PREFIX)/include/tundra/toa.h
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/$(NAME)/LICENSE

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/toa
	rm -f $(DESTDIR)$(PREFIX)/lib/$(SONAME) $(DESTDIR)$(PREFIX)/lib/$(LIB)
	rm -f $(DESTDIR)$(PREFIX)/include/tundra/toa.h
	rm -rf $(DESTDIR)$(PREFIX)/share/licenses/$(NAME)
