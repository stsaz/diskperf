/** diskperf
2022, Simon Zolin */

/** Protect against division by zero. */
#define FFINT_DIVSAFE(val, by) \
	((by) != 0 ? (val) / (by) : 0)


/** Get bits to shift by size suffix K, M, G, T */
static uint size_sfx(int suffix)
{
	switch (suffix | 0x20) {
	case 'k': return 10;
	case 'm': return 20;
	case 'g': return 30;
	case 't': return 40;
	}
	return 0;
}
