/* A keyboard plugged into the handheld, typing in the on-screen keyboard
 * (platform.h's plat_text), without a screen: what of its text is kept
 * (src/kbtype.h) and what its keys are while it types
 * (src/device/keytext.h's keymap_text_button).
 *
 * The field holds bytes and Backspace takes one off, so only printable ASCII
 * goes in, what the on-screen keyboard's own keys type: a character of more
 * than one byte is dropped whole, never half of it. The queue keeps its order
 * across takes of any size and never runs past its room. And while it types,
 * a keyboard's letters are no button: "x" is text, not A. Enter, Backspace,
 * Escape and the two arrows are START, B, MENU, L1 and R1, the keyboard's
 * done, delete, cancel and cursor.
 *
 * Built with the address sanitizer, so a write past the queue fails here. */
#include "../src/kbtype.h"
#include "../src/device/keymap.h"
#include "../src/device/keytext.h"

#include <stdio.h>
#include <string.h>

static int fails;

static void check(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

int main(void)
{
	char q[8], out[64];
	int n = 0, got;

	/* Printable ASCII alone, in order */
	memset(q, 'Z', sizeof q);
	got = kbtype_add(q, (int)sizeof q, &n, "ab c");
	check(got == 4 && n == 4 && !strcmp(q, "ab c"), "\"ab c\" kept as it was typed, space and all");
	got = kbtype_add(q, (int)sizeof q, &n, "\t\n\x7f");
	check(got == 0 && n == 4 && !strcmp(q, "ab c"), "a tab, a new line and DEL are no text");
	/* "é" is two bytes (0xc3 0xa9), "€" three: each dropped whole */
	got = kbtype_add(q, (int)sizeof q, &n, "\xc3\xa9" "d" "\xe2\x82\xac");
	check(got == 1 && n == 5 && !strcmp(q, "ab cd"), "a character of two or three bytes dropped whole, the ASCII beside it kept");

	/* Its room: cap - 1, ended by a 0, the rest not taken */
	got = kbtype_add(q, (int)sizeof q, &n, "efghij");
	check(got == 2 && n == 7 && !strcmp(q, "ab cdef"), "a full queue takes what fits and no more");
	got = kbtype_add(q, (int)sizeof q, &n, "k");
	check(got == 0 && n == 7, "nothing more once it is full");

	/* Takes of any size, oldest first, the rest kept */
	got = kbtype_take(q, &n, out, 4);
	check(got == 3 && !strcmp(out, "ab ") && n == 4 && !strcmp(q, "cdef"), "a take of three: the oldest three, the other four kept");
	check(q[5] == 0 && q[6] == 0 && q[7] == 0, "the moved text's old place wiped");
	got = kbtype_add(q, (int)sizeof q, &n, "gh");
	check(got == 2 && n == 6 && !strcmp(q, "cdefgh"), "typing goes on behind what is kept");
	got = kbtype_take(q, &n, out, (int)sizeof out);
	check(got == 6 && !strcmp(out, "cdefgh") && n == 0 && q[0] == 0, "the rest in one take, the queue empty after");
	got = kbtype_take(q, &n, out, (int)sizeof out);
	check(got == 0 && out[0] == 0, "an empty queue gives nothing, and an empty text");

	/* Bad arguments give nothing and write nothing past */
	n = 0;
	check(kbtype_add(q, 0, &n, "a") == 0 && kbtype_add(NULL, 8, &n, "a") == 0 &&
	      kbtype_add(q, 8, &n, NULL) == 0, "no queue, no room or no text: nothing added");
	n = 9;
	check(kbtype_add(q, (int)sizeof q, &n, "a") == 0 && n == 9, "a count past the room: nothing added");
	n = 0;
	check(kbtype_take(q, &n, out, 0) == 0, "no room to take into: nothing taken");

	/* The wipe */
	memset(out, 'p', sizeof out);
	kbtype_wipe(out, sizeof out);
	{
		size_t i, zero = 1;

		for (i = 0; i < sizeof out; i++) zero &= out[i] == 0;
		check((int)zero, "the wipe leaves only zeros");
	}

	/* The keys while it types */
	check(keymap_button(SDL_SCANCODE_X) == IN_ACCEPT && keymap_text_button(SDL_SCANCODE_X) == IN_NONE,
	      "X is A on the shelf and no button while it types");
	check(keymap_text_button(SDL_SCANCODE_Z) == IN_NONE && keymap_text_button(SDL_SCANCODE_M) == IN_NONE &&
	      keymap_text_button(SDL_SCANCODE_P) == IN_NONE && keymap_text_button(SDL_SCANCODE_1) == IN_NONE &&
	      keymap_text_button(SDL_SCANCODE_SPACE) == IN_NONE && keymap_text_button(SDL_SCANCODE_EQUALS) == IN_NONE,
	      "B, MENU, POWER, a digit, space and the volume's key are text too, never a button");
	check(keymap_text_button(SDL_SCANCODE_RETURN) == IN_START && keymap_text_button(SDL_SCANCODE_KP_ENTER) == IN_START,
	      "Enter is done (START)");
	check(keymap_text_button(SDL_SCANCODE_BACKSPACE) == IN_BACK, "Backspace deletes (B)");
	check(keymap_text_button(SDL_SCANCODE_ESCAPE) == IN_MENU, "Escape cancels (MENU)");
	check(keymap_text_button(SDL_SCANCODE_LEFT) == IN_L1 && keymap_text_button(SDL_SCANCODE_RIGHT) == IN_R1,
	      "Left and Right move the cursor (L1, R1)");
	check(keymap_text_button(SDL_SCANCODE_UP) == IN_NONE && keymap_text_button(SDL_SCANCODE_DOWN) == IN_NONE,
	      "Up and Down do nothing while it types");

	if (fails) {
		printf("kbtype-check: %d failed\n", fails);
		return 1;
	}
	printf("kbtype-check: a keyboard's text kept whole, in order and in its room; its letters no button\n");
	return 0;
}
