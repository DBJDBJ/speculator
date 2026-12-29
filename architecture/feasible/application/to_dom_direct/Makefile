CC       := gcc-15
# dom_node.h now pulls in CSS/parser.h and html/html_element.h, Speculator's
# own headers (repo root's include/), plus corelib's dbj_result.h and SDL2.
REPO_ROOT := ../../..
CPPFLAGS := -I$(REPO_ROOT)/include -I$(REPO_ROOT)/corelib $(shell pkg-config --cflags sdl2 SDL2_gfx)
CFLAGS   := -std=c23 -g -O0 -Wall -Wextra -Wswitch-enum $(CPPFLAGS)
LDLIBS   := $(shell pkg-config --libs sdl2 SDL2_gfx)

# html_element_from_name() is declared in html/html_element.h but defined in
# src/html/html_element.c -- that file depends on nothing else in src/, so
# it is compiled in here rather than pulling in the repo's whole build.
HTML_ELEMENT_SRC := $(REPO_ROOT)/src/html/html_element.c

dom_parse: dom_parse.c dom_node.h $(HTML_ELEMENT_SRC) Makefile
	$(CC) $(CFLAGS) dom_parse.c $(HTML_ELEMENT_SRC) -o $@ $(LDLIBS)

run: dom_parse
	./dom_parse < sample.html

clean:
	rm -f dom_parse

.PHONY: run clean
