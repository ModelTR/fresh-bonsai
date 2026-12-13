/**
 * @file common.h
 * @author ModelTR(mxtian_ran@163.com)
 * @brief A simple benchmark using ubench framework
 * @version 0.1
 * @date 2026-11-26
 *
 * @copyright MIT License
 *
 */

#pragma once

#include <stddef.h>
#include <windows.h>

#include <consoleapi2.h>
#include <curses.h>
#include <minwindef.h>
#include <panel.h>
#include <processenv.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <synchapi.h>
#include <winnt.h>

#define COLOR_WOOD_BRIGHT COLOR_PAIR(4)
#define COLOR_WOOD_DARK COLOR_PAIR(2)
#define COLOR_LEAF_BRIGHT COLOR_PAIR(3)
#define COLOR_LEAF_DARK COLOR_PAIR(1)
#define COLOR_TEXT COLOR_PAIR(5)

#ifndef LOGICAL_GRID_TYPE
#define LOGICAL_GRID_TYPE uint64_t
#endif

#ifndef TREE_CANVAS_ROW
#define TREE_CANVAS_ROW 128
#endif
#ifndef TREE_CANVAS_COLUMN
#define TREE_CANVAS_COLUMN 128
#endif

typedef struct NcursesObjects {
	WINDOW *base_win;
	WINDOW *tree_win;
	WINDOW *message_border_win;
	WINDOW *tui_win;

	PANEL *base_panel;
	PANEL *tree_panel;
	PANEL *message_border_panel;
	PANEL *message_panel;
} NcursesObjects;

typedef struct Counters {
	int branches;
	int shoots;
	int shoot_counter;
	int growth_steps;
	int replay_until;
} Counters;

typedef struct Config {
	int render_step;
	bool live;
	bool verbosity;
	bool infinite;
	int multiplier;
	int life_start;
	int growth_height;
	int load;
	int leaves_sz;
	int seed;
	int base_width;
	int base_height;
	int base_origin_X;
	int base_origin_Y;
	int base_type;
	int automatic_base_pos;
	int target_branch_count;
	int frame_delay_ms;
	int wait;

	double time_step;
	volatile int producer_done;

	int colors[4];
	char leaves[64][3];

	char save_preset[32];
	char load_preset[32];

	const char *version;
} Config;


typedef struct Context {
	LOGICAL_GRID_TYPE *lggrid;
	Config conf;
	Counters counters;
	NcursesObjects nobjs;

	/* Logical clock of the grower: `last_gen_time` is the wall-clock time at
	 * which the next logical step may start, `steps` counts the steps taken
	 * in this run.  See logic_tick() in gen_tree.h. */
	double last_gen_time;
	int64_t steps;

	bool render_failed;


} Context;

typedef enum BranchType {
	TRUNK = 0,
	SHOOT_LEFT = 1,
	SHOOT_RIGHT = 2,
	DYING = 3,
	DEAD = 4,
} BranchType;
typedef enum GrowthResult {
	GROWTH_COMPLETE = 0,
	GROWTH_RESIZE = 1,
} GrowthResult;

typedef enum InputResult {
	INPUT_CONTINUE = 0,
	INPUT_QUIT = 1,
	INPUT_RESIZE = 2,
} InputResult;

static int copy_leaf_palette(char *leaves_buf, size_t leaf_stride, int capacity,
							 const char *const *palette, int palette_size) {
	int i;

	for (i = 0; i < palette_size && i < capacity; ++i) {
		char *dst = leaves_buf + ((size_t)i * leaf_stride);
		size_t n = strlen(palette[i]);
		size_t max = leaf_stride - 1; /* 预留 '\0' */

		if (n > max)
			n = max;
		memcpy(dst, palette[i], n);
		dst[n] = '\0';
	}
	return i;
}

static void init_conf(struct Config *conf) {
	/* Keep the palette in one place: leaves_sz is derived from it, so adding
	 * or removing a leaf can no longer leave NULL entries behind (which@det
	 * made the renderer print '?'). */
	static const char *default_leaves[] = {"&", "%", "#", "&"};
	const int leaf_count =
		(int)(sizeof(default_leaves) / sizeof(default_leaves[0]));
	struct Config cf = {
		/* Snapshot cadence in logical steps: the grower advances one step per
		 * 1/60 s of wall clock, so 1 publishes a frame per step (60 fps).
		 * Raise it to publish fewer, larger frames. */
		.render_step = 1,
		.live = true,
		.verbosity = false,
		.infinite = false,
		.multiplier = 5,
		.life_start = 32,
		.growth_height = 0,
		.load = 0,
		.leaves_sz = 0,
		.seed = 0,
		.base_width = 0,
		.base_origin_X = -1,
		.base_origin_Y = -1,
		.base_type = 2,
		.automatic_base_pos = 1,
		.target_branch_count = 0,
		.frame_delay_ms = 16,
		.time_step = 1,
		.producer_done = 0,
		.colors = {2, 3, 10, 11},
		.version = "Alpha 0.2.0",
	};
	cf.leaves_sz =
		copy_leaf_palette(&cf.leaves[0][0], sizeof(cf.leaves[0]),
						  (int)(sizeof(cf.leaves) / sizeof(cf.leaves[0])),
						  default_leaves, leaf_count);
	*conf = cf;
}

static void apply_color_palette(const Config *conf) {
	if (!has_colors())
		return;
	int bg = COLOR_BLACK;
	if (use_default_colors() != ERR)
		bg = -1;
	for (int id = 1; id <= 4; ++id) {
		int color_id = conf->colors[id - 1];
		if (COLORS < 256)
			color_id %= 8;
		init_pair((short)id, (short)color_id, (short)bg);
	}
	init_pair(5, (short)(COLORS < 256 ? 7 : 8), (short)bg);
}

static void draw_base(WINDOW *base_win, int base_type) {
	// draw base art
	switch (base_type) {
	case 1:
		wattron(base_win, A_BOLD | COLOR_TEXT);
		wprintw(base_win, "%s", ":");
		wattron(base_win, COLOR_LEAF_BRIGHT);
		wprintw(base_win, "%s", "___________");
		wattron(base_win, COLOR_WOOD_BRIGHT);
		wprintw(base_win, "%s", "./~~~\\.");
		wattron(base_win, COLOR_LEAF_BRIGHT);
		wprintw(base_win, "%s", "___________");
		wattron(base_win, COLOR_TEXT);
		wprintw(base_win, "%s", ":");

		mvwprintw(base_win, 1, 0, "%s", " \\                           / ");
		mvwprintw(base_win, 2, 0, "%s", "  \\_________________________/ ");
		mvwprintw(base_win, 3, 0, "%s", "  (_)                     (_)");

		wattroff(base_win, A_BOLD);
		break;
	case 2:
		wattron(base_win, COLOR_TEXT);
		wprintw(base_win, "%s", "(");
		wattron(base_win, COLOR_LEAF_BRIGHT);
		wprintw(base_win, "%s", "---");
		wattron(base_win, COLOR_WOOD_BRIGHT);
		wprintw(base_win, "%s", "./~~~\\.");
		wattron(base_win, COLOR_LEAF_BRIGHT);
		wprintw(base_win, "%s", "---");
		wattron(base_win, COLOR_TEXT);
		wprintw(base_win, "%s", ")");

		mvwprintw(base_win, 1, 0, "%s", " (           ) ");
		mvwprintw(base_win, 2, 0, "%s", "  (_________)  ");
		break;
	}
}

static void del_objs(NcursesObjects *objs) {
	if (!objs)
		return;

	// Delete panels before their windows. ncurses accepts NULL in some
	// implementations, but that is not portable across curses libraries.
	if (objs->base_panel) {
		del_panel(objs->base_panel);
		objs->base_panel = NULL;
	}
	if (objs->tree_panel) {
		del_panel(objs->tree_panel);
		objs->tree_panel = NULL;
	}
	if (objs->message_border_panel) {
		del_panel(objs->message_border_panel);
		objs->message_border_panel = NULL;
	}
	if (objs->message_panel) {
		del_panel(objs->message_panel);
		objs->message_panel = NULL;
	}

	if (objs->base_win) {
		delwin(objs->base_win);
		objs->base_win = NULL;
	}
	if (objs->tree_win) {
		delwin(objs->tree_win);
		objs->tree_win = NULL;
	}
	if (objs->message_border_win) {
		delwin(objs->message_border_win);
		objs->message_border_win = NULL;
	}
	if (objs->tui_win) {
		delwin(objs->tui_win);
		objs->tui_win = NULL;
	}
}


static void set_base_geometry(Config *conf) {
	int rows, cols;
	switch (conf->base_type) {
	case 1:
		conf->base_width = 31;
		conf->base_height = 4;
		break;
	case 2:
		conf->base_width = 15;
		conf->base_height = 3;
		break;
	default:
		conf->base_width = 0;
		conf->base_height = 0;
		break;
	}

	getmaxyx(stdscr, rows, cols);
	if (conf->automatic_base_pos) {
		// A base wider or taller than the terminal cannot be placed in a
		// curses window. Hide it until the terminal is large enough again.
		if (conf->base_width > cols || conf->base_height > rows) {
			conf->base_width = 0;
			conf->base_height = 0;
		}
		conf->base_origin_Y = rows - conf->base_height;
		conf->base_origin_X = (cols / 2) - (conf->base_width / 2);
	}
}
