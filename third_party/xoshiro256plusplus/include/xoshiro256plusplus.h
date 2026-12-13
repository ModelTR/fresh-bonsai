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
 * The state is thread-local: each thread owns an independent stream, so
 * concurrent calls from different threads do not interfere.  Seed a thread
 * with xoshiro256plusplus_seed() before using it for a reproducible stream;
 * otherwise that thread seeds itself on first use.
 */
void xoshiro256plusplus_seed(uint64_t seed);
uint64_t xoshiro256plusplus_next(void);

/* Reference jump functions, for 2^128 / 2^192 non-overlapping subsequences.
 * They advance the state of the calling thread only. */
void xoshiro256plusplus_jump(void);
void xoshiro256plusplus_long_jump(void);

#endif /* CBONSAI_XOSHIRO256PLUSPLUS_H */
