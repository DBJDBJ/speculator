# Standalone debug build for this POC -- no dependency on the repo's own
# Makefile or on anything under include/src, matching
# architecture/feasible/application/to_dom_direct/Makefile's pattern.
# gcc-15 for the same reason the repo root Makefile pins it: this needs a
# C23 compiler, not whatever `gcc` happens to alias to.
# bump_t.c/.h live one level up (corelib/bumper) -- this poc/ folder only
# holds the demo (tab_array_t, main) layered on top of it.
CC     := gcc-15
CFLAGS := -std=c23 -g -O0 -Wall -Wextra -pedantic-errors -fsanitize=address,undefined
LDLIBS := -fsanitize=address,undefined

SRCS := main.c ../bump_t.c tab_array_t.c
TARGET := tabs

$(TARGET): $(SRCS) ../bump_t.h tab_array_t.h Makefile
	$(CC) $(CFLAGS) $(SRCS) $(LDLIBS) -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: run clean
