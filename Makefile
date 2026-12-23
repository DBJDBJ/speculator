CC = gcc-15
# -std=c23 is strict ISO C, which hides glibc's POSIX/BSD extensions
# (strncasecmp, strdup, ...) used throughout src/ -- restore them here,
# once, rather than in every .c file that happens to need one.
CPPFLAGS += -Iinclude -Icorelib -D_DEFAULT_SOURCE
CFLAGS ?= -g
CFLAGS += -std=c23 -Wall -pthread
LDLIBS += -lSDL2 -lSDL2_gfx -lSDL2_image -lSDL2_ttf -lm -lcurl -pthread

SRC_DIR := src
OBJ_DIR ?= build
TARGET ?= speculator

SRCS := $(sort $(shell find $(SRC_DIR) -name '*.c'))
OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

all: $(TARGET)

$(TARGET): $(OBJS) Makefile
	$(CC) $(LDFLAGS) $(OBJS) $(LDLIBS) -o $@

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

run: all
	./$(TARGET)

clean:
	rm -rf $(OBJ_DIR) $(TARGET)

-include $(DEPS)

.PHONY: all run clean
