CC = gcc-15
# -std=c23 is strict ISO C, which hides glibc's POSIX/BSD extensions
# (strncasecmp, strdup, ...) used throughout src/ -- restore them here,
# once, rather than in every .c file that happens to need one.
CPPFLAGS += -Iinclude -Icorelib -Icorelib/mem -Icachelib -D_DEFAULT_SOURCE

# BUILD selects the compile mode: debug (-O0, assert() and the
# NDEBUG-guarded checks in src/ stay live) or release (-O2, NDEBUG
# defined, those checks compiled out). There is no default -- pick one
# explicitly with `make debug`, `make release`, or `make BUILD=debug|
# release <target>` directly. Object files land in build/$(BUILD) so
# switching modes never links stale objects built under the other one.
BUILD ?=
# Targets that don't compile anything: bare `make <one of these>`
# needs no BUILD choice. run is here too -- it defaults to debug on
# its own, below, rather than erroring.
BUILD_FREE_GOALS := clean compiledb corelib-test cache cache-test debug release run
GOALS := $(if $(MAKECMDGOALS),$(MAKECMDGOALS),all)
ifeq ($(BUILD),release)
CFLAGS ?= -O2
CPPFLAGS += -DNDEBUG
else ifeq ($(BUILD),debug)
CFLAGS ?= -g -O0
else ifneq ($(filter-out $(BUILD_FREE_GOALS),$(GOALS)),)
$(error BUILD must be debug or release -- run `make debug` or `make release`)
endif
CFLAGS += -std=c23 -Wall -pthread
LDLIBS += -lSDL2 -lSDL2_gfx -lSDL2_image -lSDL2_ttf -lm -lcurl -lfontconfig -pthread

SRC_DIR := src
OBJ_DIR ?= build/$(BUILD)
BIN_DIR := bin
# Debug and release are named differently so one never overwrites the
# other in bin/, and so it's obvious which one you just ran.
ifeq ($(BUILD),release)
TARGET_NAME ?= speculator
else
TARGET_NAME ?= speculator_dbg
endif
TARGET := $(BIN_DIR)/$(TARGET_NAME)
# bin/speculator.ini is tracked in place, not generated: dbj_config.c and
# corelib/dbj_log.h resolve it, and speculator.log, beside the running
# executable, not the caller's cwd. Nothing here builds or touches it.

SRCS := $(sort $(shell find $(SRC_DIR) -name '*.c'))
OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(SRCS))
# The heap behind DBJ_MALLOC etc. (corelib/mem/dbj_alloc.h).
OBJS += $(OBJ_DIR)/corelib/mem/dbj_alloc.o $(OBJ_DIR)/corelib/third_party/tlsf/tlsf.o
DEPS := $(OBJS:.o=.d)

# The cache: a static library behind cachelib/cache.h, replaceable by
# another one with the same functions --
# architecture/feasible/application/cache_storage/cache_storage.md.
CACHE_LIB := $(OBJ_DIR)/libspeculator_cache.a
CACHE_OBJS := $(OBJ_DIR)/cachelib/sqlite/cache_sqlite.o $(OBJ_DIR)/cachelib/sqlite/http_cache.o
CACHE_LDLIBS := -lsqlite3
DEPS += $(CACHE_OBJS:.o=.d)

CPPFLAGS += -I$(OBJ_DIR)

# VERSION holds the released semver (major.minor.patch) as plain text.
# Every build bumps its patch digit and regenerates dbj_version_gen.h
# from the result, so SPECULATOR_SEMVER_STR (src/main.c) always reflects
# how many times this tree has been built since VERSION was last hand-edited.
VERSION_FILE := VERSION
VERSION_HEADER := $(OBJ_DIR)/dbj_version_gen.h

all: bump-version $(TARGET)

debug:
	@$(MAKE) --no-print-directory BUILD=debug all

release:
	@$(MAKE) --no-print-directory BUILD=release all

$(TARGET): $(OBJS) $(CACHE_LIB) Makefile
	@mkdir -p $(BIN_DIR)
	@$(CC) $(LDFLAGS) $(OBJS) $(CACHE_LIB) $(LDLIBS) $(CACHE_LDLIBS) -o $@

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c Makefile
	@mkdir -p $(dir $@)
	@$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(OBJ_DIR)/corelib/%.o: corelib/%.c Makefile
	@mkdir -p $(dir $@)
	@$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

bump-version:
	@mkdir -p $(OBJ_DIR)
	@ver=$$(cat $(VERSION_FILE)); \
	major=$$(echo $$ver | cut -d. -f1); \
	minor=$$(echo $$ver | cut -d. -f2); \
	patch=$$(echo $$ver | cut -d. -f3); \
	patch=$$((patch + 1)); \
	newver="$$major.$$minor.$$patch"; \
	echo "$$newver" > $(VERSION_FILE); \
	printf '#define SPECULATOR_SEMVER_STR_LITERAL "%s"\n' "$$newver" > $(VERSION_HEADER)

ifeq ($(BUILD),)
run:
	@$(MAKE) --no-print-directory BUILD=debug run
else
run: all
	@./$(TARGET) > /dev/null 2>&1 &
endif

# corelib/Makefile requires DBJ_BUILDS set with no fallback (see its own
# comment); this is where this project points it, so corelib_smoke_test
# and its copied .ini land in the same bin/ as the browser binaries.
corelib-test:
	@$(MAKE) -C corelib DBJ_BUILDS=$(CURDIR)/$(BIN_DIR)

$(OBJ_DIR)/cachelib/%.o: cachelib/%.c Makefile
	@mkdir -p $(dir $@)
	@$(CC) $(CPPFLAGS) $(CFLAGS) -Wextra -Wswitch-enum -MMD -MP -c $< -o $@

$(CACHE_LIB): $(CACHE_OBJS)
	@$(AR) rcs $@ $^

cache: $(CACHE_LIB)

# Each run gets a new folder under build/, left there for a look afterwards.
cache-test: $(CACHE_LIB)
	@$(CC) $(CPPFLAGS) $(CFLAGS) -Wextra -Wswitch-enum $(LDFLAGS) cachelib/test_cache.c $(CACHE_LIB) $(CACHE_LDLIBS) -o $(OBJ_DIR)/test_cache
	@$(abspath $(OBJ_DIR))/test_cache $$(mktemp -d $(abspath $(OBJ_DIR))/cache_test.XXXXXX)/cache

clean:
	@rm -f $(BIN_DIR)/speculator $(BIN_DIR)/speculator_dbg $(BIN_DIR)/corelib_smoke_test

# Regenerates compile_commands.json (needs `bear`: apt install bear) so
# editor tooling (cpptools, clangd, ...) sees each file's real compile
# flags instead of guessing them. Goes stale whenever a .c file is
# added/removed or these flags change -- rerun this after that.
compiledb: clean
	rm -rf build
	bear -- $(MAKE) all

-include $(DEPS)

.PHONY: all debug release run clean bump-version compiledb corelib-test cache cache-test
