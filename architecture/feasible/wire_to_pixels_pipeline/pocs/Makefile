CC     := gcc-15
CFLAGS := -std=c23 -g -O0 -Wall -Wextra -Wswitch-enum

dom_parse: dom_parse.c dom_node.h Makefile
	$(CC) $(CFLAGS) $< -o $@

run: dom_parse
	./dom_parse < simple/sample.html

clean:
	rm -f dom_parse

.PHONY: run clean
