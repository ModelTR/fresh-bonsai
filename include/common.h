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

#include "xoshiro256plusplus.h"

#include <curses.h>
#include <minwindef.h>
#include <panel.h>
#include <stdint.h>
#include <stdio.h>
#include <synchapi.h>
#include <windows.h>

#define COLOR_WOOD_BRIGHT COLOR_PAIR(4)
#define COLOR_WOOD_DARK COLOR_PAIR(2)
#define COLOR_LEAF_BRIGHT COLOR_PAIR(3)
#define COLOR_LEAF_DARK COLOR_PAIR(1)
#define COLOR_TEXT COLOR_PAIR(5)

struct NcursesObjects {
	WINDOW *base_win;
	WINDOW *tree_win;
	WINDOW *message_border_win;
	WINDOW *message_win;

	PANEL *base_panel;
	PANEL *tree_panel;
	PANEL *message_border_panel;
	PANEL *message_panel;
};

struct Config {
	int live;
	int verbosity;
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

	float time_step;

	int colors[4];
	char *leaves[64];
};

struct Counters {
	int branches;
	int shoots;
	int shoot_counter;
	int growth_steps;
	int replay_until;
};

enum BranchType {
	TRUNK = 0,
	SHOOT_LEFT = 1,
	SHOOT_RIGHT = 2,
	DYING = 3,
	DEAD = 4,
};
enum GrowthResult { GROWTH_COMPLETE = 0, GROWTH_RESIZE = 1 };

enum InputResult { INPUT_CONTINUE = 0, INPUT_QUIT = 1, INPUT_RESIZE = 2 };

static void init_conf(struct Config *conf) {
	struct Config cf = {
		.live = 1,
		.verbosity = 0,
		.multiplier = 7,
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
		.time_step = 0.03,
		.colors = {0, 0, 0, 0},
		.leaves = {0},
	};
	*conf = cf;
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

static void finish(void) {
	refresh();
	endwin(); // delete ncurses screen
}

static void updateScreen(float timeStep) {
	update_panels();
	doupdate();

	// sleep for the configured time step
#ifdef _WIN32
	Sleep((DWORD)(timeStep * 1000));
#else
	// convert given time into seconds and nanoseconds and sleep
	struct timespec ts;
	ts.tv_sec = timeStep / 1;
	ts.tv_nsec = (timeStep - ts.tv_sec) * 1000000000;
	nanosleep(&ts, NULL); // sleep for given time
#endif
}

static void del_objs(struct NcursesObjects *objs) {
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
	if (objs->message_win) {
		delwin(objs->message_win);
		objs->message_win = NULL;
	}
}

static void draw_wins(const struct Config *conf,
					  struct NcursesObjects *objects) {
	// clean up old objects
	del_objs(objects);
	// create windows
	objects->base_win = NULL;
	objects->base_panel = NULL;
	if (conf->base_width > 0 && conf->base_height > 0) {
		objects->base_win = newwin(conf->base_height, conf->base_width,
								   conf->base_origin_Y, conf->base_origin_X);
		if (objects->base_win) {
			objects->base_panel = new_panel(objects->base_win);
			draw_base(objects->base_win, conf->base_type);
		}
	}

	objects->tree_win = newwin(conf->base_origin_Y, getmaxx(stdscr), 0, 0);
	objects->tree_panel = new_panel(objects->tree_win);
}

static int get_terminal_sz(int *rows, int *cols) {
#ifdef _WIN32
	CONSOLE_SCREEN_BUFFER_INFO info;
	if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info))
		return 0;
	*rows = info.srWindow.Bottom - info.srWindow.Top + 1;
	*cols = info.srWindow.Right - info.srWindow.Left + 1;
	return *rows > 0 && *cols > 0;
#else
	struct winsize terminal_sz;
	if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &terminal_sz) == 0 &&
		terminal_sz.ws_row > 0 && terminal_sz.ws_col > 0) {
		*rows = terminal_sz.ws_row;
		*cols = terminal_sz.ws_col;
		return 1;
	}
	return 0;
#endif
}

static void set_base_geometry(struct Config *conf) {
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

static void init(struct Config *conf, struct NcursesObjects *objs,
				 int resizing) {
	if (resizing) {
		int terminal_rows, terminal_columns;
		if (get_terminal_sz(&terminal_rows, &terminal_columns)) {
			int current_rows, current_columns;
			getmaxyx(stdscr, current_rows, current_columns);
			if (current_rows != terminal_rows ||
				current_columns != terminal_columns)
				resizeterm(terminal_rows, terminal_columns);
		} else {
			resizeterm(0, 0);
		}
		clearok(curscr, TRUE);
		erase();
	} else {

		/**
		 * @brief step by step:
		 * | save terminal settings
		 * | init ncurses screen
		 * | don't echo input to screen
		 * | make cursor invisible
		 * | don't wait for new line to grab user input
		 * ↓ force getch to be a non-blocking call
		 */

		savetty();
		initscr();
		noecho();
		curs_set(0);
		cbreak();
		nodelay(stdscr, TRUE);
		keypad(stdscr, TRUE);

		// if terminal has color capabilities
		if (has_colors()) {
			start_color();

			// use native background color when possible
			int bg = COLOR_BLACK;
			if (use_default_colors() != ERR)
				bg = -1;

			// initialize color pairs
			int is_warned = 0;
			for (int id = 1; id <= 4; id++) {
				int color_id = conf->colors[id - 1];

				// restrict color pallete in non-256color terminals
				if (COLORS < 256) {
					init_pair(id, color_id % 8, bg);
				} else {
					init_pair(id, color_id, bg);
				}

				if (!is_warned && COLORS < 256 && color_id >= 8) {
					endwin(); // delete ncurses screen
					printf("Warning: defaulting to 8-color support.\n");
					is_warned = 1;
					doupdate();
				}
			}

			// initialize COLOR_TEXT pair
			if (COLORS < 256) {
				init_pair(5, 7, bg);
			} else {
				init_pair(5, 8, bg);
			}
		} else {
			printf("%s", "Warning: terminal does not have color support.\n");
		}
	}
	nodelay(stdscr, TRUE);
	keypad(stdscr, TRUE);
	set_base_geometry(conf);
	if (!resizing)
		conf->growth_height = conf->base_origin_Y;

	// define and draw windows, then create panels
	draw_wins(conf, objs);
}

static int random_below(const int bound) {
	return (int)(xoshiro256plusplus_next() % (uint64_t)bound);
}

static void roll(int *dice, int mod) { *dice = random_below(mod); }
