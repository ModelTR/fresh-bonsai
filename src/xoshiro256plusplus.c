/*
 * xoshiro256++ 1.0
 *
 * Written in 2019 by David Blackman and Sebastiano Vigna (vigna@acm.org)
 *
 * To the extent possible under law, the author has dedicated all copyright
 * and related and neighboring rights to this software to the public domain
 * worldwide.
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 *
 * Source: https://prng.di.unimi.it/xoshiro256plusplus.c
 *
 * The generator itself is kept verbatim apart from the namespace prefix
 * (next -> xoshiro256plusplus_next).  The reference code expects the embedder
 * to seed the state; xoshiro256plusplus_seed() does so with SplitMix64, as
 * recommended on the reference page.
 *
 * The state is thread-local: every thread owns an independent stream, so
 * concurrent next()/jump() calls from different threads never race.  A thread
 * that has not been seeded yet seeds itself on first use from its own
 * thread-local address and the current time; call xoshiro256plusplus_seed()
 * at the start of a thread to make that thread's stream reproducible.
 */
#include "include/xoshiro256plusplus.h"

#include <stdint.h>
#include <time.h>

/* One independent 256-bit state per thread. */
#if defined(_MSC_VER)
#  define XOSHIRO256PP_THREAD_LOCAL __declspec(thread)
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#  define XOSHIRO256PP_THREAD_LOCAL _Thread_local
#else
#  define XOSHIRO256PP_THREAD_LOCAL __thread
#endif

static inline uint64_t rotl(const uint64_t x, int k) {
	return (x << k) | (x >> (64 - k));
}

static XOSHIRO256PP_THREAD_LOCAL uint64_t s[4];

/* 0 until this thread is seeded.  xoshiro256++ never reaches the all-zero
 * state, so plain zero-initialised storage is not a valid stream. */
static XOSHIRO256PP_THREAD_LOCAL int seeded;

/* SplitMix64, as suggested by the reference page: use a 64-bit seed to fill
 * the 256-bit state so it is never all-zero. */
static uint64_t splitmix64_next(uint64_t *state) {
	uint64_t z = (*state += UINT64_C(0x9e3779b97f4a7c15));
	z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
	z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
	return z ^ (z >> 31);
}

static void seed_state(uint64_t seed) {
	uint64_t state = seed;
	for (int i = 0; i < 4; i++)
		s[i] = splitmix64_next(&state);
	seeded = 1;
}

/* The all-zero state is absorbing (it would return 0 forever), so a thread
 * that never calls seed() must be given a non-zero one.  The thread-local
 * address differs between threads; mixing in the clock also separates the
 * first thread of successive runs when that address happens to repeat. */
static void ensure_seeded(void) {
	if (!seeded) {
		uint64_t entropy = (uint64_t)(uintptr_t)&s;
		entropy ^= (uint64_t)time(NULL);
		seed_state(entropy);
	}
}

uint64_t xoshiro256plusplus_next(void) {
	ensure_seeded();

	const uint64_t result = rotl(s[0] + s[3], 23) + s[0];

	const uint64_t t = s[1] << 17;

	s[2] ^= s[0];
	s[3] ^= s[1];
	s[1] ^= s[2];
	s[0] ^= s[3];

	s[2] ^= t;

	s[3] = rotl(s[3], 45);

	return result;
}

/* Equivalent to 2^128 calls to next(); used for parallel subsequences. */
void xoshiro256plusplus_jump(void) {
	static const uint64_t JUMP[] = {
		0x180ec6d33cfd0aba, 0xd5a61266f0c9392c,
		0xa9582618e03fc9aa, 0x39abdc4529b1661c
	};

	ensure_seeded();

	uint64_t s0 = 0;
	uint64_t s1 = 0;
	uint64_t s2 = 0;
	uint64_t s3 = 0;
	for (int i = 0; i < (int) (sizeof JUMP / sizeof *JUMP); i++)
		for (int b = 0; b < 64; b++) {
			if (JUMP[i] & UINT64_C(1) << b) {
				s0 ^= s[0];
				s1 ^= s[1];
				s2 ^= s[2];
				s3 ^= s[3];
			}
			xoshiro256plusplus_next();
		}

	s[0] = s0;
	s[1] = s1;
	s[2] = s2;
	s[3] = s3;
}

/* Equivalent to 2^192 calls to next(). */
void xoshiro256plusplus_long_jump(void) {
	static const uint64_t LONG_JUMP[] = {
		0x76e15d3efefdcbbf, 0xc5004e441c522fb3,
		0x77710069854ee241, 0x39109bb02acbe635
	};

	ensure_seeded();

	uint64_t s0 = 0;
	uint64_t s1 = 0;
	uint64_t s2 = 0;
	uint64_t s3 = 0;
	for (int i = 0; i < (int) (sizeof LONG_JUMP / sizeof *LONG_JUMP); i++)
		for (int b = 0; b < 64; b++) {
			if (LONG_JUMP[i] & UINT64_C(1) << b) {
				s0 ^= s[0];
				s1 ^= s[1];
				s2 ^= s[2];
				s3 ^= s[3];
			}
			xoshiro256plusplus_next();
		}

	s[0] = s0;
	s[1] = s1;
	s[2] = s2;
	s[3] = s3;
}

void xoshiro256plusplus_seed(uint64_t seed) { seed_state(seed); }
