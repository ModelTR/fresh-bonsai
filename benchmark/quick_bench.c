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
#include "fresh_bonsai.h"

#include "ubench.h"
#include <stdio.h>
#include <string.h>

UBENCH(string, run) {
	int res = run_headless(0);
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
	endwin();
	return rc;
}
