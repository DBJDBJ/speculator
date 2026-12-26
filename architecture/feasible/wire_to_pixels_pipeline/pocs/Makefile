CC     := gcc-15
CFLAGS := -std=c23 -g -O0 -Wall -Wextra -Wswitch-enum

html_nodes: html_nodes.c xml_nodes.c Makefile
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -f html_nodes

.PHONY: clean
