CC     := gcc-15
CFLAGS := -std=c23 -g -O0 -Wall -Wextra -Wswitch-enum

html_nodes: html_nodes.c Makefile
	$(CC) $(CFLAGS) $< -o $@

run: html_nodes
	./html_nodes < sample.html

clean:
	rm -f html_nodes

.PHONY: run clean
