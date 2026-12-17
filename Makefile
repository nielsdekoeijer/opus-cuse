CC ?= cc
PKG_CONFIG ?= pkg-config
BEAR ?= bear
CFLAGS ?= -O2 -Wall -Wextra

opus-cuse: src/main.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(shell $(PKG_CONFIG) --cflags fuse3 opusfile opus ogg) $(LDFLAGS) -o $@ $< $(shell $(PKG_CONFIG) --libs fuse3 opusfile opus ogg)

.PHONY: clean compile-commands
compile-commands:
	$(BEAR) -- $(MAKE) -B opus-cuse

clean:
	rm -f opus-cuse
