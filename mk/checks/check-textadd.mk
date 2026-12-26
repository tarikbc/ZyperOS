CHECKS += check-textadd
#| text added to a buffer (src/textadd.h): what does not fit is cut and said,
#| nothing is written past the buffer, under the address sanitizer; and no
#| `at += snprintf` in src/ or diatom/src/

check-textadd:
	@mkdir -p build-native
	@$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
	      -o build-native/textadd-check tools/textadd-check.c
	@./build-native/textadd-check
	@python3 tools/textadd-check.py
