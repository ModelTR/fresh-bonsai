#pragma once

#ifndef CBONSAI_XOSHIRO256PLUSPLUS_H
#define CBONSAI_XOSHIRO256PLUSPLUS_H

#include <stdint.h>

/*
 * xoshiro256++ 1.0 — https://prng.di.unimi.it/xoshiro256plusplus
 *
 * Written in 2019 by David Blackman and Sebastiano Vigna (vigna@acm.org).
 * Public domain (CC0 1.0); see xoshiro256plusplus.c for the notice.
 *
 * The state is process-wide and file-static in the reference design; seed it
 * once with xoshiro256plusplus_seed() before calling next().
 */
void xoshiro256plusplus_seed(uint64_t seed);
uint64_t xoshiro256plusplus_next(void);

/* Reference jump functions, for 2^128 / 2^192 non-overlapping subsequences. */
void xoshiro256plusplus_jump(void);
void xoshiro256plusplus_long_jump(void);

#endif /* CBONSAI_XOSHIRO256PLUSPLUS_H */
