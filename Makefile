CC = gcc
VERSION = $(shell grep '^version=' metapkg | cut -d= -f2)

PREFIX ?= /usr

TUNDRA_IP_PATH ?= /usr/bin/tundra-ip
TUNDRA_SUDO_PATH ?= /usr/bin/sudo
TUNDRA_ICELINK_PATH ?= $(PREFIX)/bin/icelink
TUNDRA_ICELINK_SHARE ?= $(PREFIX)/share/tundra-icelink

TUNDRA_STD  = -std=c11
TUNDRA_DEFS = -D_GNU_SOURCE -DTUNDRA_ICELINK_VERSION=\"$(VERSION)\" \
              -DTUNDRA_IP_PATH=\"$(TUNDRA_IP_PATH)\" \
              -DTUNDRA_SUDO_PATH=\"$(TUNDRA_SUDO_PATH)\" \
              -DTUNDRA_ICELINK_PATH=\"$(TUNDRA_ICELINK_PATH)\" \
              -DTUNDRA_ICELINK_SHARE=\"$(TUNDRA_ICELINK_SHARE)\"
TUNDRA_INC  = -Isrc

PKG_CONFIG ?= pkg-config

BLUEICE_DEV ?= $(wildcard ../tundra-libblueice)
DEV_BUILDS = $(foreach d,$(BLUEICE_DEV),$(abspath $(d))/build)
TUNDRA_INC += $(foreach d,$(BLUEICE_DEV),-I$(d)/include)
TUNDRA_INC += $(shell $(PKG_CONFIG) --cflags libseccomp)
TUNDRA_LIBS = $(DEV_BUILDS:%=-L%) $(DEV_BUILDS:%=-Wl,-rpath-link,%) \
              -ltundra-blueice $(shell $(PKG_CONFIG) --libs libseccomp)
TEST_RPATH = $(DEV_BUILDS:%=-Wl,-rpath,%)
empty :=
TEST_ENV = $(if $(DEV_BUILDS),LD_LIBRARY_PATH=$(subst $(empty) ,:,$(strip $(DEV_BUILDS))))

CFLAGS ?= -Wall -Wextra -O2

TOA_DEV ?= $(wildcard ../tundra-libtoa)
CONF_DEV ?= $(wildcard ../tundra-libconf)
TOA_LIBS = $(foreach d,$(TOA_DEV) $(CONF_DEV),$(abspath $(d))/build)
TOA ?= toa
ifneq ($(TOA_DEV),)
TOA = LD_LIBRARY_PATH=$(subst $(empty) ,:,$(strip $(TOA_LIBS))) \
      $(abspath $(TOA_DEV))/build/toa
endif

TARGET = icelink

BUILD = build
SRCS = $(wildcard src/*.c)
HDRS = $(wildcard src/*.h)
OBJS = $(SRCS:src/%.c=$(BUILD)/%.o)
DEPS = $(OBJS:.o=.d)

SHARE = $(BUILD)/share
DATA = $(SHARE)/worldmap.toa $(SHARE)/worldmap-small.toa $(SHARE)/countries

all: $(TARGET) $(DATA)

$(SHARE)/worldmap.toa: data/worldmap.toas data/worldmap.png
	@mkdir -p $(dir $@)
	$(TOA) build $< -o $@

$(SHARE)/worldmap-small.toa: data/worldmap-small.toas data/worldmap-small.png
	@mkdir -p $(dir $@)
	$(TOA) build $< -o $@

$(SHARE)/countries: data/countries
	@mkdir -p $(dir $@)
	cp $< $@

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(TUNDRA_LIBS)

$(BUILD)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-MMD -MP -c $< -o $@

-include $(DEPS)

$(OBJS): Makefile metapkg

clean:
	rm -rf $(BUILD) $(TARGET)

TEST_BUILD = $(BUILD)/test
UNIT_FLAGS = -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
             -fno-omit-frame-pointer
UNIT_TESTS = $(patsubst tests/unit/%.c,$(TEST_BUILD)/unit/%,$(wildcard tests/unit/*.c))
TEST_ICELINK = $(TEST_BUILD)/icelink
TEST_TOOLS = $(patsubst tests/tools/%.c,$(TEST_BUILD)/tools/%,$(wildcard tests/tools/*.c))

$(TEST_BUILD)/unit/%: tests/unit/%.c $(wildcard tests/unit/*.h) $(SRCS) $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_INC) -Itests/unit \
		$(TUNDRA_DEFS) -DICELINK_TEST -o $@ $< $(TUNDRA_LIBS) $(TEST_RPATH)

$(TEST_ICELINK): $(SRCS) $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-DICELINK_TEST -o $@ $(SRCS) $(TUNDRA_LIBS) $(TEST_RPATH)

TEST_PLAIN = $(TEST_BUILD)/plain/icelink
TEST_LIB = $(TEST_BUILD)/lib
TEST_SOS = $(foreach d,$(DEV_BUILDS),$(wildcard $(d)/lib*.so.*))

$(TEST_PLAIN): $(SRCS) $(HDRS) $(TEST_SOS) Makefile
	@mkdir -p $(dir $@) $(TEST_LIB)
	$(if $(TEST_SOS),cp $(TEST_SOS) $(TEST_LIB)/)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-DICELINK_TEST -o $@ $(SRCS) $(TUNDRA_LIBS) \
		-Wl,-rpath,$(abspath $(TEST_LIB)) $(TEST_RPATH)

$(TEST_BUILD)/tools/%: tests/tools/%.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_DEFS) -o $@ $<

check-unit: $(UNIT_TESTS)
	@rc=0; for t in $(UNIT_TESTS); do echo "# $$t"; $(TEST_ENV) $$t || rc=1; \
		done; exit $$rc

check: check-unit $(TARGET) $(DATA) $(TEST_ICELINK) $(TEST_PLAIN) $(TEST_TOOLS)
	@sh tests/tomes.sh
	@$(TEST_ENV) sh tests/sys/run.sh

.PHONY: all install uninstall clean check check-unit

DESTDIR ?=

install: $(TARGET) $(DATA)
	install -Dm755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/$(TARGET)
	install -Dm644 $(SHARE)/worldmap.toa $(DESTDIR)$(TUNDRA_ICELINK_SHARE)/worldmap.toa
	install -Dm644 $(SHARE)/worldmap-small.toa $(DESTDIR)$(TUNDRA_ICELINK_SHARE)/worldmap-small.toa
	install -Dm644 $(SHARE)/countries $(DESTDIR)$(TUNDRA_ICELINK_SHARE)/countries
	install -Dm644 -t $(DESTDIR)$(PREFIX)/share/tundra/tome data/tomes/*.tome
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/tundra-icelink/LICENSE

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(TARGET)
	rm -rf $(DESTDIR)$(TUNDRA_ICELINK_SHARE)
	rm -f $(patsubst data/tomes/%,$(DESTDIR)$(PREFIX)/share/tundra/tome/%,$(wildcard data/tomes/*.tome))
	rm -rf $(DESTDIR)$(PREFIX)/share/licenses/tundra-icelink
