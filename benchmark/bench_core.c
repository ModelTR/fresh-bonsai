/**
 * @file bench_core.c
 * @author ModelTR(mxtian_ran@163.com)
 * @brief benchkit micro-benchmarks for the headless part of fresh-bonsai.
 * @version 0.1
 * @date 2026-11-30
 *
 * @copyright MIT License
 *
 * Covers the pieces that do not need a curses screen:
 *   - xoshiro256++ PRNG (next / seed / jump / long_jump)
 *   - random_below(), the modulo wrapper used by every growth decision
 *   - set_deltas() for each branch type
 *   - choose_str(), including its malloc/free traffic
 *
 * Every benchmark runs its workload exactly n times, as b63 requires.
 */

#include "b63/b63.h"
#include "b63/register.h"
#include "benchkit.h"

#include "fresh_bonsai.h"
/** 
 *  @brief Default counters:
 *  - wall time,
 *  - CPU time,
 *  - heap volume/count,
 *  - perf_event family on Linux (cycles, instructions, cache, branches).
 */
#if defined(BENCHKIT_CACHE_BRANCH)
#define FB_BENCH_COUNTERS BENCHKIT_DEFAULT_COUNTERS BENCHKIT_PMU_COUNTERS
#else
#define FB_BENCH_COUNTERS BENCHKIT_DEFAULT_COUNTERS
#endif

#include "common.h"
#include "gen_tree.h"
#include "xoshiro256plusplus.h"

#include <stdint.h>
#include <stdlib.h>

#define BENCH_SEED 12345ULL

static Context g_ctx;
#define g_conf (g_ctx.conf)
static uint64_t g_grid[TREE_CANVAS_ROW * TREE_CANVAS_COLUMN];

static void core_configure(void) {
	static char *leaves[] = {"&", "#", "%%", "@", "$"};
	init_conf(&g_conf);
	g_conf.live = 0;
	g_conf.seed = (int)BENCH_SEED;
	g_conf.colors[0] = 2;
	g_conf.colors[1] = 3;
	g_conf.colors[2] = 10;
	g_conf.colors[3] = 11;
	g_conf.leaves_sz = 5;
	for (int i = 0; i < g_conf.leaves_sz; ++i) {
		strncpy(g_conf.leaves[i], leaves[i], sizeof(g_conf.leaves[i]) - 1);
		g_conf.leaves[i][sizeof(g_conf.leaves[i]) - 1] = '\0';
	}
	g_ctx.lggrid = g_grid;
	g_ctx.quene = NULL;
	g_conf.render_step = 0;
	xoshiro256plusplus_seed(BENCH_SEED);
}
/** 
 *  @brief PRNG part
 */


B63_BASELINE(prng_next, n) {
	uint64_t acc = 0;
	for (int64_t i = 0; i < n; ++i)
		acc += xoshiro256plusplus_next();
	B63_KEEP(acc);
}

B63_BENCHMARK(prng_seed, n) {
	uint64_t acc = 0;
	for (int64_t i = 0; i < n; ++i) {
		xoshiro256plusplus_seed(BENCH_SEED + (uint64_t)i);
		acc += xoshiro256plusplus_next();
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(prng_jump, n) {
	uint64_t acc = 0;
	for (int64_t i = 0; i < n; ++i) {
		xoshiro256plusplus_jump();
		acc += xoshiro256plusplus_next();
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(prng_long_jump, n) {
	uint64_t acc = 0;
	for (int64_t i = 0; i < n; ++i) {
		xoshiro256plusplus_long_jump();
		acc += xoshiro256plusplus_next();
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(random_below_7, n) {
	int64_t acc = 0;
	for (int64_t i = 0; i < n; ++i)
		acc += random_below(7);
	B63_KEEP(acc);
}

B63_BENCHMARK(random_below_256, n) {
	int64_t acc = 0;
	for (int64_t i = 0; i < n; ++i)
		acc += random_below(256);
	B63_KEEP(acc);
}

/** 
 *  @brief Growth decisions part
 */

B63_BENCHMARK(deltas_trunk, n) {
	int64_t acc = 0;
	int dx = 0;
	int dy = 0;
	for (int64_t i = 0; i < n; ++i) {
		set_deltas(TRUNK, 16, 8, g_conf.multiplier, &dx, &dy);
		acc += dx + dy;
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(deltas_shoot_left, n) {
	int64_t acc = 0;
	int dx = 0;
	int dy = 0;
	for (int64_t i = 0; i < n; ++i) {
		set_deltas(SHOOT_LEFT, 16, 8, g_conf.multiplier, &dx, &dy);
		acc += dx + dy;
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(deltas_shoot_right, n) {
	int64_t acc = 0;
	int dx = 0;
	int dy = 0;
	for (int64_t i = 0; i < n; ++i) {
		set_deltas(SHOOT_RIGHT, 16, 8, g_conf.multiplier, &dx, &dy);
		acc += dx + dy;
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(deltas_dying, n) {
	int64_t acc = 0;
	int dx = 0;
	int dy = 0;
	for (int64_t i = 0; i < n; ++i) {
		set_deltas(DYING, 2, 30, g_conf.multiplier, &dx, &dy);
		acc += dx + dy;
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(deltas_dead, n) {
	int64_t acc = 0;
	int dx = 0;
	int dy = 0;
	for (int64_t i = 0; i < n; ++i) {
		set_deltas(DEAD, 1, 31, g_conf.multiplier, &dx, &dy);
		acc += dx + dy;
	}
	B63_KEEP(acc);
}

/** 
 *  @brief Branch glyph selection part (malloc + strcpy + PRNG)
 */

B63_BENCHMARK(choose_str_trunk, n) {
	int64_t acc = 0;
	for (int64_t i = 0; i < n; ++i) {
		const char *s = choose_str(&g_conf, TRUNK, 16, 1, 0);
		acc += (int64_t)(unsigned char)s[0];
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(choose_str_dying, n) {
	int64_t acc = 0;
	for (int64_t i = 0; i < n; ++i) {
		const char *s = choose_str(&g_conf, DYING, 2, 0, 1);
		acc += (int64_t)(unsigned char)s[0];
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(choose_str_dead, n) {
	int64_t acc = 0;
	for (int64_t i = 0; i < n; ++i) {
		const char *s = choose_str(&g_conf, DEAD, 1, 0, 0);
		acc += (int64_t)(unsigned char)s[0];
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(whole_program_, n) {
	int64_t acc = 0;
	for (int64_t i = 0; i < n; ++i) {
		xoshiro256plusplus_seed(BENCH_SEED);
		g_conf.life_start = TREE_CANVAS_ROW;
		/* run() is the interactive UI entry point and blocks on input; the
		 * growth path is what whole-program timing needs to cover. */
		(void)grow_tree(&g_ctx, 0);
		acc += g_ctx.counters.branches + g_ctx.counters.growth_steps;
	}
	B63_KEEP(acc);
}

int main(int argc, char **argv) {
	core_configure();
	B63_RUN_WITH(FB_BENCH_COUNTERS, argc, argv);
	return 0;
}
