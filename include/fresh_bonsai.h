/**
 * @file fresh_bonsai.h
 * @author your name (you@domain.com)
 * @brief 
 * @version 0.1
 * @date 2026-11-30
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#pragma once

#include "common.h"
#include "gen_tree.h"
#include "xoshiro256plusplus.h"

#include <errno.h>
#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define FIXED_RANDOM_SEED 12345ULL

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

static int run(int live) {
    xoshiro256plusplus_seed(FIXED_RANDOM_SEED);
	setlocale(LC_ALL, "");

	struct Config conf;
	init_conf(&conf);
	conf.live = live;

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