/**
 * @file main.c
 * @author ModelTR(mxtian_ran@163.com)
 * @brief A new bonsai inspired by https://gitlab.com/jallbrit/cbonsai/-/blob/master/cbonsai.c
 * @version 0.2
 * @date 2026-12-10
 *
 * @copyright MIT License
 *
 */

#include "cJSON.h"
#include "include/common.h"
#include "include/fresh_bonsai.h"
#include "include/json.h"
#include "include/tui.h"
#include "include/widgets.h"
#include "xoshiro256plusplus.h"


#include <curses.h>
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <panel.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef FRESH_BONSAI_VERSION
#define FRESH_BONSAI_VERSION "unknown"
#endif

typedef struct CliOptions {
	/* Render the final tree once and exit without the interactive TUI. */
	bool print_mode;
	int seed;
} CliOptions;

typedef enum CliResult {
	CLI_RUN = 0,
	CLI_DONE = 1,
	CLI_ERROR = -1,
} CliResult;

static void print_usage(const char *program) {
	printf("Usage: %s [OPTION]...\n"
		   "\n"
		   "  -p, --print        render one final tree and exit (no TUI)\n"
		   "  -s, --seed=INT     seed the random number generator\n"
		   "  -h, --help         show this help\n"
		   "  -V, --version      show version\n",
		   program);
}

static bool parse_int(const char *text, int *result) {
	char *end = NULL;
	long value;

	errno = 0;
	value = strtol(text, &end, 10);
	if (errno == ERANGE || end == text || *end != '\0' || value < 0 ||
		value > INT_MAX) {
		return false;
	}
	*result = (int)value;
	return true;
}

static CliResult parse_args(int argc, char *argv[], CliOptions *opts) {
	int i;

	opts->print_mode = false;
	opts->seed = 0;

	for (i = 1; i < argc; ++i) {
		const char *arg = argv[i];

		if (strcmp(arg, "-p") == 0 || strcmp(arg, "--print") == 0) {
			opts->print_mode = true;
		} else if (strcmp(arg, "-s") == 0 || strcmp(arg, "--seed") == 0) {
			if (i + 1 >= argc || !parse_int(argv[i + 1], &opts->seed)) {
				fprintf(stderr, "error: option '%s' needs an integer\n", arg);
				return CLI_ERROR;
			}
			++i;
		} else if (strncmp(arg, "--seed=", 7) == 0) {
			if (!parse_int(arg + 7, &opts->seed)) {
				fprintf(stderr, "error: invalid seed '%s'\n", arg + 7);
				return CLI_ERROR;
			}
		} else if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
			print_usage(argv[0]);
			return CLI_DONE;
		} else if (strcmp(arg, "-V") == 0 || strcmp(arg, "--version") == 0) {
			printf("fresh-bonsai %s\n", FRESH_BONSAI_VERSION);
			return CLI_DONE;
		} else {
			fprintf(stderr, "error: unknown option '%s'\n", arg);
			print_usage(argv[0]);
			return CLI_ERROR;
		}
	}
	return CLI_RUN;
}

static int run(const CliOptions *opts) {

	/**
	 * @brief set up all basical environment and variable for later use
	 */

	Context ctx = {0};
	Config *conf = &ctx.conf;
	NcursesObjects *nobjs = &ctx.nobjs;
	WINDOW *tree_win = NULL;

	int status = EXIT_FAILURE;

	setlocale(LC_ALL, "");

	init_conf(conf);
	if (opts->seed > 0) {
		conf->seed = opts->seed;
	}
	if (conf->seed == 0) {
		conf->seed = (int64_t)time(NULL);
	}
	xoshiro256plusplus_seed((uint64_t)conf->seed);

	/* Print mode measures one final render: no TUI, no intermediate frames. */
	if (opts->print_mode) {
		conf->live = false;
		conf->infinite = false;
	}

	if (initscr() == NULL) {
		return status;
	}

	if (has_colors()) {
		start_color();
		use_default_colors();
	}

	/**
	 * @brief Set the geometrial base pot for later actually draw base pot
	 */
	set_base_geometry(conf);

	/**
	 * @brief set up TUI environment and run TUI
	 * @if can't create a new window for TUI
	 * do clean up and end up program
	 * @endif
	 */

	WINDOW *tui_win = NULL;

	tui_win = newwin(conf->base_origin_Y, COLS, 0, 0);
	if (tui_win == NULL) {
		del_objs(nobjs);
		endwin();
		return status;
	}
	nobjs->tui_win = tui_win;

	Widget widgets[14];

	cbreak();
	noecho();
	keypad(nobjs->tui_win, TRUE);
	curs_set(0);
	mousemask(ALL_MOUSE_EVENTS, NULL);

	apply_color_palette(conf);

	WidgetGroup groups[1];
	groups[0] = widget_group_make(0, 0, 32, 32);

	/**
	 * @note TUI has following functionalies:
	 * @line whether enable live mode: show each steps while tree is growing
	 * @line whether enable infinite mode: whether continue growing a new tree
	 * after first growth is ending
	 * @line whether enable verbose mode
	 * @line the time step to render a scene
	 * @line the wait time bettween each true in infinite mode
	 * @line the preset colors for leaves.
	 * @line the preset symbols for leaves.
	 * @line the multiplier for generating tree logcially: bigger means (maybe)
	 * more branches.
	 * @line the life time for generating tree logicialy: biggier means (maybe)
	 * bigger tree.
	 * @line the name of saving preset.
	 * @line the name of loading preset.
	 */
	if (!opts->print_mode) {
		run_tui(groups, widgets, &ctx);
	}

	werase(nobjs->tui_win);
	wrefresh(nobjs->tui_win);

	/**
	 * @note draw a base pot for tree
	 */

	nobjs->base_win = NULL;
	nobjs->base_panel = NULL;
	if (conf->base_width > 0 && conf->base_height > 0) {
		nobjs->base_win = newwin(conf->base_height, conf->base_width,
								 conf->base_origin_Y, conf->base_origin_X);
		if (nobjs->base_win) {
			nobjs->base_panel = new_panel(nobjs->base_win);
			draw_base(nobjs->base_win, conf->base_type);
			wrefresh(nobjs->base_win);
		}
	}

	/**
	 * @brief set a window for rendering tree
	 * @if can't creat a new win
	 * do clean up and end up program.
	 * @endif
	 *
	 */

	tree_win = newwin(conf->base_origin_Y, COLS, 0, 0);
	if (tree_win == NULL) {
		del_objs(nobjs);
		endwin();
		return status;
	}

	/**
	 * @brief
	 * 1. convert current config into json data struct and reset the scene for
	 * later processing
	 * 2. run a full tree growth and rendering
	 * 3. ask user whether save the current config as preset into json file
	 * 4. if enable infinite mode, program will keep running and do (3) in every
	 * end of turn
	 * 5. user can quit the program freely through pressing 'q' / 'Q'
	 */

	char preset_name[32];
	if (conf->save_preset[0] != '\0') {
		snprintf(preset_name, sizeof(preset_name), "%s", conf->save_preset);
	} else {
		default_preset_name(preset_name, sizeof(preset_name));
	}

	cJSON *preset_json = opts->print_mode ? NULL : config_to_json(conf);

	{
		bool infinite = conf->infinite;
		int round = 1;

		while (true) {
			int choice = -1;
			int again = -1;

			if (round > 1) {
				char base[48];

				conf->seed =
					(int)(xoshiro256plusplus_next() & (uint64_t)0x7fffffff);
				default_preset_name(base, sizeof(base));
				snprintf(preset_name, sizeof(preset_name), "%s_%d", base,
						 round);
				cJSON_Delete(preset_json);
				preset_json = config_to_json(conf);
			}

			reset_scene(&ctx, tree_win);
			if (!grid_tree_run(&ctx, tree_win)) {
				break;
			}

			status = EXIT_SUCCESS;

			/* Print mode stops as soon as the final frame is on screen. */
			if (opts->print_mode) {
				break;
			}

			{
				static const char *const save_labels[2] = {"save", "skip"};

				choice = ask_buttons(&ctx, save_labels, 2, NULL);
			}
			if (choice == 0 && preset_json != NULL &&
				save_preset_object(preset_name, preset_json)) {
				mvprintw(LINES - 2, 0, "saved: %s.json", preset_name);
				refresh();
				napms(600);
			}
			if (choice < 0) {
				break;
			}

			if (infinite) {
				++round;
				continue;
			}

			clear();
			refresh();
			{
				static const char *const again_labels[2] = {"yes", "no"};

				again =
					ask_buttons(&ctx, again_labels, 2, "regenerate the tree?");
			}
			if (again != 0) {
				break;
			}

			++round;
		}
	}
	cJSON_Delete(preset_json);

	del_objs(nobjs);
	endwin();
	return status;
}

int main(int argc, char *argv[]) {
	CliOptions opts = {0};
	CliResult result = parse_args(argc, argv, &opts);

	if (result == CLI_ERROR) {
		return EXIT_FAILURE;
	}
	if (result == CLI_DONE) {
		return EXIT_SUCCESS;
	}
	return run(&opts);
}