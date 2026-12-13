/**
 * @file tui.h
 * @author your name (you@domain.com)
 * @brief
 * @version 0.1
 * @date 2026-12-09
 *
 * @copyright Copyright (c) 2026
 *
 */

#pragma once

#include "common.h"
#include "json.h"
#include "widgets.h"

#define WIDGETS_IMPLEMENTATION

#include <curses.h>
#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>



static void on_set_live(Widget *widget, WidgetEvent event, void *param) {
	Config *conf = (Config *)param;
	if (event == WIDGET_EVENT_CLICK || event == WIDGET_EVENT_CHANGE) {
		conf->live = widget_checked(widget);
	}
}

static void on_set_verbose(Widget *widget, WidgetEvent event, void *param) {
	Config *conf = (Config *)param;
	if (event == WIDGET_EVENT_CLICK || event == WIDGET_EVENT_CHANGE) {
		conf->verbosity = widget_checked(widget);
	}
}

static void on_set_infinite(Widget *widget, WidgetEvent event, void *param) {
	Config *conf = (Config *)param;
	if (event == WIDGET_EVENT_CLICK || event == WIDGET_EVENT_CHANGE) {
		conf->infinite = widget_checked(widget);
	}
}

static bool str_to_int(char *buf, size_t len, int *result) {
	char *tmp = (char *)malloc(len + 1);
	if (!tmp) {
		return false;
	}

	errno = 0;
	char *endp = NULL;
	int res = strtol(buf, &endp, 10);

	bool success = true;

	if (errno == ERANGE || (endp == tmp || *endp != '\0') ||
		(res < INT_MIN || res > INT_MAX)) {
		success = false;
	}

	if (success) {
		*result = res;
	}

	free(tmp);
	tmp = NULL;
	return success;
}

const int ps_colors[3][4] = {
	{COLOR_GREEN, COLOR_YELLOW, COLOR_GREEN, COLOR_YELLOW},
	{COLOR_BLUE, COLOR_YELLOW, COLOR_CYAN, COLOR_YELLOW},
	{COLOR_RED, COLOR_YELLOW, COLOR_MAGENTA, COLOR_YELLOW},
};

static void on_color_select(Widget *widget, void *param) {
	Config *conf = (Config *)param;

	int idx = widget_selected(widget);

	if (idx >= 0) {
		memcpy(conf->colors, ps_colors[idx], sizeof(conf->colors));
	}
	apply_color_palette(conf);
}

static const char *ps_leaves[][4] = {
	{"&", "%", "#", "&"},
	{"&", "*", "#", "&"},
	{"&", "$", "#", "&"},
};

static void on_leaf_select(Widget *widget, void *param) {
	Config *conf = (Config *)param;

	int idx = widget_selected(widget);

	const int leaf_count =
		(int)(sizeof(ps_leaves[idx]) / sizeof(ps_leaves[idx][0]));

	if (idx >= 0) {
		conf->leaves_sz = copy_leaf_palette(
			&conf->leaves[0][0], sizeof(conf->leaves[0]),
			(int)(sizeof(conf->leaves) / sizeof(conf->leaves[0])),
			ps_leaves[idx], leaf_count);
	}
}

typedef struct ConfigInfo {
	bool live_info;
	bool infinite_info;
	bool verbose_info;
	char time_info[9];
	char wait_time_info[9];
	char multiplier_info[9];
	char life_info[9];
	char seed_info[9];
	char load_preset_info[64];
	char save_preset_info[64];

} ConfigInfo;

static void run_tui(WidgetGroup *widget_groups, Widget *widgets, Context *ctx) {
	Config *conf = &ctx->conf;
	NcursesObjects *nobjs = &ctx->nobjs;

	MEVENT event;
	int ch;

	int base_y = 5;

	widgets[0] = widget_checkbox(1, base_y + 1, "live mode");
	widget_set_checked(&widgets[0], conf->live);
	widget_set_handler(&widgets[0], on_set_live, conf);

	widgets[1] = widget_checkbox(1, base_y + 2, "infinite mode");
	widget_set_checked(&widgets[1], conf->infinite);
	widget_set_handler(&widgets[1], on_set_infinite, conf);

	widgets[2] = widget_checkbox(1, base_y + 3, "verbose");
	widget_set_checked(&widgets[2], conf->verbosity);
	widget_set_handler(&widgets[2], on_set_verbose, conf);

	char time_buf[9] = {'\0'};
	widgets[3] =
		widget_input_labeled(1, base_y + 4, 6, "time=INT", time_buf, sizeof(time_buf));

	char wait_time_buf[9] = {'\0'};
	widgets[4] = widget_input_labeled(1, base_y + 5, 6, "wait=INT", wait_time_buf,
									  sizeof(wait_time_buf));

	const char *const colors_list[3] = {" GREEN ", " BLUE ", " RED "};
	widgets[5] = widget_list_labeled(1, base_y + 6, colors_list, 3, "colors");
	widgets[5].on_change = on_color_select;
	widgets[5].user = conf;
	widget_set_collapsible(&widgets[5], true);
	const char *const leaves_list[3] = {"& % # &", "& * # &", "& $ # &"};
	widgets[6] = widget_list_labeled(1, base_y + 7, leaves_list, 3, "leaves");
	widgets[6].on_change = on_leaf_select;
	widgets[6].user = conf;
	widget_set_collapsible(&widgets[6], true);
	char multiplier_buf[9] = {'\0'};
	widgets[7] = widget_input_labeled(1, base_y + 8, 16, "multiplier=INT",
									  multiplier_buf, sizeof(multiplier_buf));
	char life_buf[9] = {'\0'};
	widgets[8] =
		widget_input_labeled(1, base_y + 9, 10, "life=INT", life_buf, sizeof(life_buf));
	char seed_buf[9] = {'\0'};
	widgets[9] =
		widget_input_labeled(1, base_y + 10, 10, "seed=INT", seed_buf, sizeof(seed_buf));
	char save_preset_buf[32] = {'\0'};
	widgets[10] =
		widget_input_labeled(1, base_y + 11, 18, "save=FILE(.json)", save_preset_buf,
							 sizeof(save_preset_buf));
	char load_preset_buf[32] = {'\0'};
	widgets[11] =
		widget_input_labeled(1, base_y + 12, 18, "load=FILE(.json)", load_preset_buf,
							 sizeof(load_preset_buf));

	char version[32] = "Version: ";
	strcat(version, conf->version);
	widgets[12] = widget_text(1, base_y + 13, strlen(version), version);
	widget_set_color_pair(&widgets[12], COLOR_GREEN);

	widget_group_set_widgets(&widget_groups[0], widgets, 14);
	widget_group_set_layout(&widget_groups[0], WIDGET_LAYOUT_COLUMN, 0, 0, 0);
	widget_group_layout(widget_groups);
	widget_group_focus_next(&widget_groups[0]);

	for (;;) {
		werase(nobjs->tui_win);
		widget_group_center(&widget_groups[0]);
		widget_group_redraw(nobjs->tui_win, widget_groups);
		wnoutrefresh(nobjs->tui_win);
		doupdate();

		ch = wgetch(nobjs->tui_win);
		if (ch == 'q' || ch == 'Q' || ch == 27) {
			break;
		}
		if (ch == KEY_MOUSE && getmouse(&event) == OK) {
			widget_group_dispatch_mouse(nobjs->tui_win, &widget_groups[0],
										&event);
		} else {
			widget_group_dispatch_key(widget_groups, ch);
		}
	}

	int time = -1;
	str_to_int(time_buf, sizeof(time_buf), &time);
	if (time > 0) {
		conf->time_step = time;
	}

	int wait = -1;
	str_to_int(wait_time_buf, sizeof(wait_time_buf), &wait);
	if (wait >= 0) {
		conf->wait = wait;
		conf->frame_delay_ms = wait;
	}

	int multiplier = -1;
	str_to_int(multiplier_buf, sizeof(multiplier_buf), &multiplier);
	if (multiplier > 0) {
		conf->multiplier = multiplier;
	}

	int life = -1;
	str_to_int(life_buf, sizeof(life_buf), &life);
	if (life > 0) {
		conf->life_start = life;
	}

	int seed = -1;
	str_to_int(seed_buf, sizeof(seed_buf), &seed);
	if (seed > 0) {
		conf->seed = seed;
	}

	if (load_preset_buf[0] != '\0') {
		char preset_file[96];
		const char *suffix = "";
		size_t length = strlen(load_preset_buf);
		int rc = -1;
		int n;

		if (length < 5 || strcmp(load_preset_buf + length - 5, ".json") != 0)
			suffix = ".json";
		n = snprintf(preset_file, sizeof(preset_file), "%s%s", load_preset_buf,
					 suffix);
		if (n > 0 && (size_t)n < sizeof(preset_file))
			rc = config_load(preset_file, conf);
		if (rc == 0) {
			set_base_geometry(conf);
			/* The palette lives in ncurses color pairs, not in Config: a
			 * loaded `colors` array only takes effect after init_pair(). */
			apply_color_palette(conf);
		} else {
			mvprintw(LINES - 2, 0, "load failed: %s (code %d)", preset_file,
					 rc);
			refresh();
			napms(900);
			werase(stdscr);
			refresh();
		}
	}

	if (save_preset_buf[0] != '\0') {
		snprintf(conf->save_preset, sizeof(conf->save_preset), "%s",
				 save_preset_buf);
	}
	if (load_preset_buf[0] != '\0') {
		snprintf(conf->load_preset, sizeof(conf->load_preset), "%s",
				 load_preset_buf);
	}
}
