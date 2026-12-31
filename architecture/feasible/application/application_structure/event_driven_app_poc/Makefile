CC      := gcc-15
CFLAGS  := -std=c23 -Wall -Wextra -Werror -O2
LDLIBS  := $(shell pkg-config --libs sdl2)
CPPFLAGS := $(shell pkg-config --cflags sdl2)

TARGET  := app
SRCS    := main.c app.c

.PHONY: all run clean

all: $(TARGET)

$(TARGET): $(SRCS) app.h dbj_defer.h
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $(TARGET) $(SRCS) $(LDLIBS)

run: all
	./$(TARGET)

clean:
	rm -f $(TARGET)
