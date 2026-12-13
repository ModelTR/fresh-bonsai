/**
 * @file utility.h
 * @author ModelTR(mxtian_ran@163.com)
 * @brief
 * @version 0.1
 * @date 2026-12-05
 *
 * @copyright MIT License
 *
 */

#pragma once

#include "xoshiro256plusplus.h"
#include <assert.h>
#include <corecrt.h>
#include <minwindef.h>
#include <profileapi.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <synchapi.h>
#include <winnt.h>
_Static_assert(sizeof(int16_t) == 2, "int16_t must be 2 bytes");

#define X16_SHIFT 0U
#define Y16_SHIFT 16U
#define Z16_SHIFT 32U
#define U16_SHIFT 48U
#define U16_MASK 0x7U

#define DX_SHIFT 51U
#define DY_SHIFT 54U
#define SMALL_MASK 0x7U /* 3 bit */

/* bit 63 as occupied marker */
#define COORD16_OCCUPIED ((uint64_t)1U << 63)

static inline uint16_t s16_to_bits(int16_t v) {
	uint16_t u;
	memcpy(&u, &v, sizeof u);
	return u;
}

static inline int16_t bits_to_s16(uint16_t u) {
	int16_t v;
	memcpy(&v, &u, sizeof v);
	return v;
}

static inline uint64_t pack(int16_t x, int16_t y, int16_t life, uint8_t type,
							int dx, int dy) {
	assert(type <= 4);
	assert(dx >= -3 && dx <= 3);
	assert(dy >= -3 && dy <= 3);

	uint64_t code =
		(uint64_t)s16_to_bits(x) | ((uint64_t)s16_to_bits(y) << Y16_SHIFT) |
		((uint64_t)s16_to_bits(life) << Z16_SHIFT) |
		((uint64_t)type << U16_SHIFT) | ((uint64_t)(dx + 3) << DX_SHIFT) |
		((uint64_t)(dy + 3) << DY_SHIFT);

	return code | COORD16_OCCUPIED;
}

/* 严格语义：有且仅有 0 表示空 */
static inline bool is_empty(uint64_t code) { return code == 0; }

static inline void unpack(uint64_t code, int16_t *x, int16_t *y, int16_t *life,
						  uint8_t *type, int *dx, int *dy) {
	assert(!is_empty(code));

	uint64_t dxc = (code >> DX_SHIFT) & SMALL_MASK;
	uint64_t dyc = (code >> DY_SHIFT) & SMALL_MASK;

	assert(dxc <= 6 && dyc <= 6);

	*x = bits_to_s16((uint16_t)(code >> X16_SHIFT));
	*y = bits_to_s16((uint16_t)(code >> Y16_SHIFT));
	*life = bits_to_s16((uint16_t)(code >> Z16_SHIFT));
	*type = (uint8_t)((code >> U16_SHIFT) & U16_MASK);

	*dx = (int)dxc - 3;
	*dy = (int)dyc - 3;
}

static int randbl(const int bound) {
	return (int)(xoshiro256plusplus_next() % (uint64_t)bound);
}

static void roll(int *dice, int mod) { *dice = randbl(mod); }

static LARGE_INTEGER g_qpc_freq;
static INIT_ONCE g_qpc_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK qpc_init(PINIT_ONCE once, PVOID param, PVOID *ctx) {
	(void)once;
	(void)param;
	(void)ctx;
	QueryPerformanceFrequency(&g_qpc_freq);
	return TRUE;
}

double fnow(void) {
	InitOnceExecuteOnce(&g_qpc_once, qpc_init, NULL, NULL);

	LARGE_INTEGER counter;
	QueryPerformanceCounter(&counter);
	return (double)counter.QuadPart / (double)g_qpc_freq.QuadPart;
}