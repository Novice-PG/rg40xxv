/*
 * fake-rng.c — LD_PRELOAD shim for boot-time plymouthd (initrd).
 *
 * label-pango first use -> fontconfig FcInit -> expat parses fonts.conf
 * -> expat's hash salt calls getrandom/getentropy/arc4random, which block
 * until the kernel crng is seeded (7.1-7.3s on this H700 — no arch RNG).
 * That cost plymouthd a 4.67s stall at 03.02-07.49 (black+noise on screen).
 * plymouthd needs no cryptographic entropy (it only salts XML hash tables
 * and paints a splash), so hand back deterministic bytes instantly.
 * Only plymouthd is preloaded; the rest of the system keeps real entropy.
 */
#include <stddef.h>
#include <sys/types.h>

static void fill(void *buf, size_t n, unsigned char seed)
{
	unsigned char *p = buf;
	size_t i;
	for (i = 0; i < n; i++)
		p[i] = (unsigned char)(seed ^ (unsigned char)(i * 31));
}

ssize_t getrandom(void *buf, size_t buflen, unsigned int flags)
{
	(void)flags;
	fill(buf, buflen, 0xA5);
	return (ssize_t)buflen;
}

int getentropy(void *buf, size_t buflen)
{
	fill(buf, buflen, 0x5A);
	return 0;
}

unsigned int arc4random(void)
{
	return 0x12345678u;
}

void arc4random_buf(void *buf, size_t buflen)
{
	fill(buf, buflen, 0x3C);
}

unsigned int arc4random_uniform(unsigned int upper_bound)
{
	return upper_bound ? (0x12345678u % upper_bound) : 0u;
}
