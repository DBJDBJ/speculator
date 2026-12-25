CFLAGS    := -std=c23 -Wall -Wextra -Wswitch -Werror -pthread -I. -Imem -Ithird_party/tau
# DBJ_BUILDS must be set in the environment and is where every folder's
# build output goes. Not optional and no fallback, as everywhere else in
# the repo. DBJ_CORELIB is not required here: this folder is corelib and
# compiles against itself with -I.
ifndef DBJ_BUILDS
$(error DBJ_BUILDS is not set -- point it at a build output folder)
endif
BUILD_DIR := $(subst \,/,$(DBJ_BUILDS))
TARGET    := $(BUILD_DIR)/corelib_smoke_test
INI_SRC   := corelib_smoke_test.ini
INI_OUT   := $(BUILD_DIR)/corelib_smoke_test.ini

# Windows/MinGW ships plain gcc.exe (gcc 15+); Linux distro's still default
# `gcc` to an older version, so pin the versioned binary there.
ifeq ($(OS),Windows_NT)
CC      := gcc
MKDIR   := if not exist $(subst /,\,$(BUILD_DIR)) mkdir $(subst /,\,$(BUILD_DIR))
COPY    := copy /Y $(subst /,\,$(INI_SRC)) $(subst /,\,$(INI_OUT))
else
CC      := gcc-15
MKDIR   := mkdir -p $(BUILD_DIR)
COPY    := cp $(INI_SRC) $(INI_OUT)
endif

.PHONY: all clean

all: $(TARGET)

$(BUILD_DIR):
	$(MKDIR)

# corelib_smoke_test.ini must live next to the built binary: the program
# looks for it beside its own executable path, not the caller's cwd.
$(INI_OUT): $(INI_SRC) | $(BUILD_DIR)
	$(COPY)

$(TARGET): corelib_smoke_test.c $(INI_OUT) dbj_defer.h dbj_result.h dbj_simple_log.h dbj_macros.h dbj_clintro.h dbj_str.h mem/dbj_arena.h mem/dbj_alloc.h mem/dbj_alloc.c dbj_required_compile_time.h third_party/tau/tau/tau.h third_party/inifile/inifile.h third_party/tlsf/tlsf.h third_party/tlsf/tlsf.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $(TARGET) corelib_smoke_test.c mem/dbj_alloc.c third_party/tlsf/tlsf.c

clean:
	rm -f $(TARGET) $(TARGET).exe $(INI_OUT)
