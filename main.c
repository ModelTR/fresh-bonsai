/**
 * @file main.c
 * @author ModelTR(mxtian_ran@163.com)
 * @brief
 * @version 0.1
 * @date 2026-11-26
 *
 * @copyright MIT License
 *
 */

#include "include/win32/compat.h"

#include "include/common.h"
#include "include/xoshiro256plusplus.h"
#include <gen_tree.h>

#include <curses.h>

#include <errno.h>
#include <locale.h>
#include <panel.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static volatile sig_atomic_t resize_pending = 0;

static int take_resize_event(const int key) {
	if (resize_pending
#ifdef KEY_RESIZE
		|| key == KEY_RESIZE
#endif
	) {
		resize_pending = 0;
		return 1;
	}
	return 0;
}

static void handle_keypad(struct Config *conf, struct NcursesObjects *objs,
						  struct Counters *my_counters) {
	timeout(100);
	keypad(stdscr, TRUE);
	while (true) {
		int key = wgetch(stdscr);
		if (take_resize_event(key)) {
			redraw_cur_tree(conf, objs, my_counters);
			continue;
		}
		if (key != ERR) {
			finish();
			break;
		}
	}
}
static void quit(struct NcursesObjects *objects, int return_code) {
	del_objs(objects);
	exit(return_code);
}

static void handle_leaves(struct Config *conf, char leaves_input[128],
						  char *token) {
	token = strtok(leaves_input, ",");
	while (token != NULL) {
		if (conf->leaves_sz < 100)
			conf->leaves[conf->leaves_sz] = token;
		token = strtok(NULL, ",");
		conf->leaves_sz++;
	}
}

static void handle_color(struct Config *conf, char *token,
						 char colors_input[128], struct NcursesObjects *objs) {
	token = strtok(colors_input, ",");
	for (int i = 0; i < 4; i++) {
		if (token == NULL) {
			printf("error: too few color indices provided\n");
			quit(objs, 1);
		}
		char *tmp;
		errno = 0;

		// parse each number
		long parsed = strtol(token, &tmp, 0);
		if (tmp == token || *tmp != '\0' || errno == ERANGE || parsed < 0 ||
			parsed >= 256) {
			printf("error: invalid color index: '%s'\n", token);
			quit(objs, 1);
		} else {
			// add to list and continue
			conf->colors[i] = parsed;
			token = strtok(NULL, ",");
		}
	}
	if (token != NULL) {
		printf("error: too many color indices provided\n");
		quit(objs, 1);
	}
}

int main(int argc, char *argv[]) {

	setlocale(LC_ALL, "");
#ifdef SIGWINCH
	signal(SIGWINCH, mark_resize);
#endif

	struct Config conf;
	init_conf(&conf);

	struct NcursesObjects n_objs = {
		NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
	};

	char leaves_input[128] = "&,#,%%,@,$,";
	char colors_input[128] = "2,3,10,11";

	char *token = NULL;

	handle_leaves(&conf, leaves_input, token);
	handle_color(&conf, token, colors_input, &n_objs);

	if (conf.seed == 0) {
		conf.seed = time(NULL);
	}
	xoshiro256plusplus_seed((uint64_t)conf.seed);

	struct Counters my_counters;

	init(&conf, &n_objs, 0);
	int result = grow_tree(&conf, &n_objs, &my_counters, 0);
	if (result == GROWTH_RESIZE) {
		redraw_cur_tree(&conf, &n_objs, &my_counters);
	}

	handle_keypad(&conf, &n_objs, &my_counters);

	return EXIT_SUCCESS;
}