/**
 * @file bench_ui.c
 * @author ModelTR(mxtian_ran@163.com)
 * @brief benchkit micro-benchmarks for the curses drawing and tree growth.
 * @version 0.1
 * @date 2026-11-30
 *
 * @copyright MIT License
 *
 * The application owns the real terminal, so these benchmarks create a private
 * curses SCREEN whose output goes to the null device and pin it to a fixed
 * 40x120 geometry.  Drawing still happens (window creation, waddch/wattron,
 * update_panels/doupdate); only the destination differs.  This keeps b63's own
 * report on stdout intact and makes the results independent of the caller's
 * terminal size.
 *
 * Requires a usable terminfo entry ($TERM, or the "xterm" fallback).
 */

#include "b63/b63.h"
#include "b63/register.h"
#include "benchkit.h"
#include <curses.h>

/** Default counters:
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

#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define BENCH_SEED 12345ULL
#define BENCH_ROWS 40
#define BENCH_COLS 120

#ifdef _WIN32
#define BENCH_NULL_DEVICE "NUL"
#else
#define BENCH_NULL_DEVICE "/dev/null"
#endif

static SCREEN *g_screen;
static FILE *g_null;
static Context g_ctx;
#define g_conf (g_ctx.conf)
#define g_objs (g_ctx.nobjs)
#define g_counters (g_ctx.counters)
static uint64_t g_grid[TREE_CANVAS_ROW * TREE_CANVAS_COLUMN];

static int ui_setup(void) {
	setlocale(LC_ALL, "");

	g_null = fopen(BENCH_NULL_DEVICE, "w+");
	if (g_null == NULL)
		return 0;

	const char *term = getenv("TERM");
	g_screen = newterm(term != NULL ? term : "xterm", g_null, g_null);
	if (g_screen == NULL)
		return 0;

	set_term(g_screen);
	resizeterm(BENCH_ROWS, BENCH_COLS);
	noecho();
	cbreak();
	nodelay(stdscr, TRUE);
	keypad(stdscr, TRUE);
	curs_set(0);

	if (has_colors()) {
		start_color();
		int bg = COLOR_BLACK;
		if (use_default_colors() != ERR)
			bg = -1;
		const int colors[4] = {2, 3, 10, 11};
		for (int id = 1; id <= 4; ++id)
			init_pair(id, colors[id - 1], bg);
		init_pair(5, 8, bg);
	}
	return 1;
}

static void ui_configure(void) {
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

	set_base_geometry(&g_conf);
	g_conf.growth_height = g_conf.base_origin_Y;

	/* Benchmarks grow into a caller-owned grid and have no renderer thread,
	 * so disable snapshot pushes (render_step 0) instead of filling the queue
	 * and spinning forever. */
	g_ctx.lggrid = g_grid;
	g_ctx.quene = NULL;
	g_conf.render_step = 0;
}

/// @brief Ensuring windows is existing
static void ensure_windows(void) {
	if (g_objs.tree_win == NULL)
		draw_wins(&g_ctx);
}

/**
 *  @brief  Whole frame: rebuild every window, draw the base, grow the tree.
 */ 

B63_BASELINE(frame_40x120, n) {
	int64_t acc = 0;
	for (int64_t i = 0; i < n; ++i) {
		xoshiro256plusplus_seed(BENCH_SEED);
		g_conf.life_start = TREE_CANVAS_ROW;
		draw_wins(&g_ctx);
		grow_tree(&g_ctx, 0);
		acc += g_counters.branches + g_counters.shoots;
	}
	B63_KEEP(acc);
}


/**
 *  @brief Window / base drawing in isolation.
 */ 


B63_BENCHMARK(draw_wins_only, n) {
	int64_t acc = 0;
	for (int64_t i = 0; i < n; ++i) {
		draw_wins(&g_ctx);
		acc += (int64_t)(intptr_t)g_objs.tree_win;
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(draw_base_only, n) {
	ensure_windows();
	int64_t acc = 0;
	for (int64_t i = 0; i < n; ++i) {
		B63_SUSPEND {
			if (g_objs.base_win != NULL)
				werase(g_objs.base_win);
		}
		draw_base(g_objs.base_win, g_conf.base_type);
		acc++;
	}
	B63_KEEP(acc);
}

B63_BENCHMARK(choose_color_trunk, n) {
	ensure_windows();
	int64_t acc = 0;
	for (int64_t i = 0; i < n; ++i) {
		acc += (int64_t)choose_color(TRUNK, 0, 0);
	}
	B63_KEEP(acc);
}

/**
 *  @brief Tree growth at several lifetimes (same window, only growth is measured)
 */

#define GROW_BENCHMARK(NAME, LIFE)                                             \
	B63_BENCHMARK(NAME, n) {                                                   \
		ensure_windows();                                                      \
		int64_t acc = 0;                                                       \
		g_conf.life_start = (LIFE);                                            \
		for (int64_t i = 0; i < n; ++i) {                                      \
			xoshiro256plusplus_seed(BENCH_SEED);                               \
			B63_SUSPEND { werase(g_objs.tree_win); }                           \
			grow_tree(&g_ctx, 0);                                              \
			acc += g_counters.branches;                                        \
		}                                                                      \
		B63_KEEP(acc);                                                         \
	}

GROW_BENCHMARK(grow_life_16, 16)
GROW_BENCHMARK(grow_life_24, 24)
GROW_BENCHMARK(grow_life_32, 32)
GROW_BENCHMARK(grow_life_48, 48)

int main(int argc, char **argv) {
	if (!ui_setup()) {
		fprintf(stderr,
				"bench-ui: cannot create an offscreen curses screen "
				"(TERM=%s).\n"
				"Run from a terminal with a valid terminfo entry, or run "
				"bench-core only.\n",
				getenv("TERM") != NULL ? getenv("TERM") : "(unset)");
		return EXIT_FAILURE;
	}

	ui_configure();
	B63_RUN_WITH(FB_BENCH_COUNTERS, argc, argv);

	del_objs(&g_objs);
	endwin();
	if (g_null != NULL)
		fclose(g_null);
	return EXIT_SUCCESS;
}
