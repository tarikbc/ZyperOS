# SPDX-License-Identifier: GPL-3.0-only
CHECKS += check-safemove

.PHONY: check-safemove
#| check-safemove: src/safemove.h, which writes a rename on a card out before
#|                 the caller says done, and src/leftover.h, which keeps a leftover
#|                 that may be its file's own data
check-safemove:
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined \
	      -fno-sanitize-recover=undefined -o build-native/safemove-check tools/safemove-check.c \
	      src/pathat.c
	build-native/safemove-check
