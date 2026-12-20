# efserver - Linux build
CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c99

efserver: efserver.c protocol.h
	$(CC) $(CFLAGS) -o efserver efserver.c

clean:
	rm -f efserver

.PHONY: clean
