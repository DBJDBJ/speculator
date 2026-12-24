CC = gcc-15
# -std=c23 is strict ISO C, which hides glibc's POSIX/BSD extensions
# (strncasecmp, strdup, ...) used throughout src/ -- restore them here,
# once, rather than in every .c file that happens to need one.
CPPFLAGS += -Iinclude -Icorelib -Icorelib/mem -D_DEFAULT_SOURCE

# BUILD selects the compile mode: debug (default -- -O0, assert() and
# the NDEBUG-guarded checks in src/ stay live) or release (-O2, NDEBUG
# defined, those checks compiled out). Object files land in
# build/$(BUILD) so switching modes never links stale objects built
# under the other one.
BUILD ?= debug
ifeq ($(BUILD),release)
CFLAGS ?= -O2
CPPFLAGS += -DNDEBUG
else ifeq ($(BUILD),debug)
CFLAGS ?= -g -O0
else
$(error BUILD must be debug or release, got '$(BUILD)')
endif
CFLAGS += -std=c23 -Wall -pthread
LDLIBS += -lSDL2 -lSDL2_gfx -lSDL2_image -lSDL2_ttf -lm -lcurl -pthread

SRC_DIR := src
OBJ_DIR ?= build/$(BUILD)
TARGET ?= speculator

SRCS := $(sort $(shell find $(SRC_DIR) -name '*.c'))
OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(SRCS))
# The heap behind DBJ_MALLOC etc. (corelib/mem/dbj_alloc.h).
OBJS += $(OBJ_DIR)/corelib/mem/dbj_alloc.o $(OBJ_DIR)/corelib/third_party/tlsf/tlsf.o
DEPS := $(OBJS:.o=.d)

CPPFLAGS += -I$(OBJ_DIR)

# VERSION holds the released semver (major.minor.patch) as plain text.
# Every build bumps its patch digit and regenerates dbj_version_gen.h
# from the result, so SPECULATOR_SEMVER_STR (src/main.c) always reflects
# how many times this tree has been built since VERSION was last hand-edited.
VERSION_FILE := VERSION
VERSION_HEADER := $(OBJ_DIR)/dbj_version_gen.h

all: bump-version $(TARGET)

$(TARGET): $(OBJS) Makefile
	$(CC) $(LDFLAGS) $(OBJS) $(LDLIBS) -o $@

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(OBJ_DIR)/corelib/%.o: corelib/%.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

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

run: all
	./$(TARGET)

clean:
	rm -rf build $(TARGET)

# Regenerates compile_commands.json (needs `bear`: apt install bear) so
# editor tooling (cpptools, clangd, ...) sees each file's real compile
# flags instead of guessing them. Goes stale whenever a .c file is
# added/removed or these flags change -- rerun this after that.
compiledb: clean
	bear -- $(MAKE) all

-include $(DEPS)

.PHONY: all run clean bump-version compiledb
