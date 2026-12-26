/* SPDX-License-Identifier: GPL-3.0-only */
/* Slow Down At's choices. See src/throttle.h. */
#include "throttle.h"

int throttle_count(int n)
{
	if (n <= 0 || n > THROTTLE_CHOICES) return THROTTLE_CHOICES;
	return n;
}

int throttle_choice(int tree_c, int step_c, int n, int i)
{
	const int k = throttle_count(n);

	if (tree_c <= 0 || i < 0 || i >= k) return 0;
	return step_c < 0 ? tree_c - (k - 1 - i) * THROTTLE_STEP_C : tree_c + i * THROTTLE_STEP_C;
}

int throttle_index(int tree_c, int step_c, int n, int c)
{
	int i;

	for (i = 0; i < throttle_count(n); i++)
		if (tree_c > 0 && throttle_choice(tree_c, step_c, n, i) == c) return i;
	return -1;
}

int throttle_valid(int tree_c, int step_c, int n, int def_c, int saved)
{
	if (tree_c <= 0) return 0;
	if (throttle_index(tree_c, step_c, n, saved) >= 0) return saved;
	return throttle_index(tree_c, step_c, n, def_c) >= 0 ? def_c : tree_c;
}

int throttle_step(int tree_c, int step_c, int n, int c, int d)
{
	const int k = throttle_count(n);
	int i = throttle_index(tree_c, step_c, n, c);

	if (tree_c <= 0) return 0;
	if (i < 0) i = throttle_index(tree_c, step_c, n, tree_c);
	i = (i + (d < 0 ? -1 : 1) + k) % k;
	return throttle_choice(tree_c, step_c, n, i);
}
