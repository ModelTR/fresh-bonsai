/**
 * @file quick_bench.c
 * @author ModelTR(mxtian_ran@163.com)
 * @brief A simple benchmark using ubench framework
 * @version 0.1
 * @date 2026-11-28
 *
 * @copyright MIT License
 *
 */

#include "common.h"

#include "xoshiro256plusplus.h"
#include <gen_tree.h>

#include <curses.h>

#include <errno.h>
#include <locale.h>
#include <panel.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ubench.h"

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

static int run(void) {
	setlocale(LC_ALL, "");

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

	/** @note ubench calls run() thousands of times.  Set the curses screen up
	 * once (initscr()/start_color() must not be repeated) and rebuild only the
	 *  windows on later calls, so the measured time is drawing, not ncurses
	 *  initialization.
	 */
	static int screen_ready = 0;
	if (!screen_ready) {
		init(&conf, &n_objs, 0);
		screen_ready = 1;
	} else {
		set_base_geometry(&conf);
		conf.growth_height = conf.base_origin_Y;
		draw_wins(&conf, &n_objs);
	}

	int result = grow_tree(&conf, &n_objs, &my_counters, 0);
	if (result == GROWTH_RESIZE) {
		redraw_cur_tree(&conf, &n_objs, &my_counters);
	}

	/// @note Free this iteration's windows; the screen itself is reused.
	del_objs(&n_objs);
	return EXIT_SUCCESS;
}

UBENCH(string, run) {
	int res = run();
	UBENCH_DO_NOTHING(&res);
}

UBENCH_STATE();

int main(int argc, const char *const argv[]) {
	/** @note Write the results to a CSV file by default; an explicit
	 * --output=<file> still wins.
	 */
	const char *default_output = "../log/ubench_results.csv";
	int has_output = 0;

	for (int i = 1; i < argc; i++) {
		if (strncmp(argv[i], "--output=", sizeof("--output=") - 1) == 0) {
			has_output = 1;
			break;
		}
	}
	if (!has_output) {
		ubench_state.output = fopen(default_output, "w+");
		if (!ubench_state.output)
			fprintf(stderr,
					"warning: cannot open %s; results stay on stdout and may "
					"be painted over by the curses UI\n",
					default_output);
	}

	int rc = ubench_main(argc, argv);
	/* Give the terminal back after the run (no-op if curses never started). */
	finish();
	return rc;
}
