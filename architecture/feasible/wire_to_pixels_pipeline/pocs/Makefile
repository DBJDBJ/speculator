CC       := gcc-15
CPPFLAGS := -Ilib -Itlsf
CFLAGS   := -std=c23 -g -O0 -Wall -Wextra -Wswitch-enum
SRCS     := html_nodes.c tlsf/tlsf.c

html_nodes: $(SRCS) $(wildcard lib/*.h tlsf/*.h) Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SRCS) -o $@

run: html_nodes
	./html_nodes < sample.html

clean:
	rm -f html_nodes

.PHONY: run clean
