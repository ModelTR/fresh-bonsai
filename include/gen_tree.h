/**
 * @file gen_tree.h
 * @author ModelTR(mxtian_ran@163.com)
 * @brief Tree generation part
 * @version 0.1
 * @date 2026-11-26
 * 
 * @copyright MIT License
 * 
 */

#pragma once

#include "common.h"
#include "win32/compat.h"
#include "xoshiro256plusplus.h"
#include <curses.h>
#include <panel.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static void set_deltas(enum BranchType type, int life, int age, int multiplier,
					   int *return_dx, int *return_dy) {
	int dx = 0;
	int dy = 0;
	int dice;
	switch (type) {
	case TRUNK: {
		if (age <= 2 || life < 4) {
			dy = 0;
			dx = random_below(3) - 1;
		} else if (age < (multiplier * 3)) {
			if (age % (int)(multiplier * 0.5) == 0) {
				dy = -1;
			} else {
				dy = 0;
			}
			roll(&dice, 10);
			if (dice == 0) {
				dx = -2;
			} else if (dice >= 1 && dice <= 3) {
				dx = -1;
			} else if (dice >= 4 && dice <= 5) {
				dx = 0;
			} else if (dice >= 6 && dice <= 8) {
				dx = 1;
			} else if (dice == 9) {
				dx = 2;
			}
		} else {
			roll(&dice, 10);
			if (dice > 2) {
				dy = -1;
			} else {
				dy = 0;
			}
			dx = random_below(3) - 1;
		}

	} break;
	case SHOOT_LEFT: {
		roll(&dice, 10);
		if (dice >= 0 && dice <= 1) {
			dy = -1;
		} else if (dice >= 2 && dice <= 7) {
			dy = 0;
		} else if (dice >= 8 && dice <= 9) {
			dy = 1;
		}
		roll(&dice, 10);
		if (dice >= 0 && dice <= 1) {
			dx = -2;
		} else if (dice >= 2 && dice <= 5) {
			dx = -1;
		} else if (dice >= 6 && dice <= 8) {
			dx = 0;
		} else if (dice == 9) {
			dx = 1;
		}
	} break;
	case SHOOT_RIGHT: {
		roll(&dice, 10);
		if (dice >= 0 && dice <= 1) {
			dy = -1;
		} else if (dice >= 2 && dice <= 7) {
			dy = 0;
		} else if (dice >= 8 && dice <= 9) {
			dy = 1;
		}
		roll(&dice, 10);
		if (dice >= 0 && dice <= 1) {
			dx = 2;
		} else if (dice >= 2 && dice <= 5) {
			dx = 1;
		} else if (dice >= 6 && dice <= 8) {
			dx = 0;
		} else if (dice == 9) {
			dx = -1;
		}
	} break;
	case DYING: {
		roll(&dice, 10);
		if (dice >= 0 && dice <= 1) {
			dy = -1;
		} else if (dice >= 2 && dice <= 8) {
			dy = 0;
		} else if (dice == 9) {
			dy = 1;
		}
		roll(&dice, 15);
		if (dice >= 0 && dice <= 0) {
			dx = -3;
		} else if (dice >= 1 && dice <= 2) {
			dx = -2;
		} else if (dice >= 3 && dice <= 5) {
			dx = -1;
		} else if (dice >= 6 && dice <= 8) {
			dx = 0;
		} else if (dice >= 9 && dice <= 11) {
			dx = 1;
		} else if (dice >= 12 && dice <= 13) {
			dx = 2;
		} else if (dice == 14) {
			dx = 3;
		}
	} break;
	case DEAD: {
		roll(&dice, 10);
		if (dice >= 0 && dice <= 2) {
			dy = -1;
		} else if (dice >= 3 && dice <= 6) {
			dy = 0;
		} else if (dice >= 7 && dice <= 9) {
			dy = 1;
		}
		dx = random_below(3) - 1;
	} break;
	}
	*return_dx = dx;
	*return_dy = dy;
}

static char *choose_str(const struct Config *conf, enum BranchType type,
						const int life, const int dx, const int dy) {
	char *branch_str;

	const unsigned int max_strlen = 32;

	branch_str = malloc(max_strlen);
	strcpy(branch_str, "?"); // fallback character

	if (life < 4)
		type = DYING;

	switch (type) {
	case TRUNK: {
		if (dy == 0) {
			strcpy(branch_str, "/~");
		} else if (dx < 0) {
			strcpy(branch_str, "\\|");
		} else if (dx == 0) {
			strcpy(branch_str, "/|\\");
		} else if (dx > 0) {
			strcpy(branch_str, "|/");
		}
	} break;
	case SHOOT_LEFT: {
		if (dy > 0) {
			strcpy(branch_str, "\\");
		} else if (dy == 0) {
			strcpy(branch_str, "\\_");
		} else if (dx < 0) {
			strcpy(branch_str, "\\|");
		} else if (dx == 0) {
			strcpy(branch_str, "/|");
		} else if (dx > 0) {
			strcpy(branch_str, "/");
		}
	} break;
	case SHOOT_RIGHT: {
		if (dy > 0) {
			strcpy(branch_str, "\\");
		} else if (dy == 0) {
			strcpy(branch_str, "_/");
		} else if (dx < 0) {
			strcpy(branch_str, "\\|");
		} else if (dx == 0) {
			strcpy(branch_str, "|\\");
		} else if (dx > 0) {
			strcpy(branch_str, "/");
		}
	} break;
	case DYING:
	case DEAD: {
		strncpy(branch_str, conf->leaves[random_below(conf->leaves_sz)],
				max_strlen - 1);
		branch_str[max_strlen - 1] = '\0';
	}
	}

	return branch_str;
}

static void choose_color(enum BranchType type, WINDOW *tree_win) {
	switch (type) {
	case TRUNK:
	case SHOOT_LEFT:
	case SHOOT_RIGHT: {
		if (random_below(2) == 0)
			wattron(tree_win, A_BOLD | COLOR_WOOD_BRIGHT);
		else
			wattron(tree_win, COLOR_WOOD_DARK);
		break;

	case DYING:
		if (random_below(10) == 0)
			wattron(tree_win, A_BOLD | COLOR_LEAF_BRIGHT);
		else
			wattron(tree_win, COLOR_LEAF_BRIGHT);
		break;

	case DEAD:
		if (random_below(3) == 0)
			wattron(tree_win, A_BOLD | COLOR_LEAF_DARK);
		else
			wattron(tree_win, COLOR_LEAF_DARK);
		break;
	}
	}
}

static int branch(struct Config *conf, struct NcursesObjects *objs,
				  struct Counters *my_counters, int y, int x,
				  enum BranchType type, int life) {
	my_counters->branches++;
	int dx = 0;
	int dy = 0;
	int age = 0;
	int shoot_cooldown = conf->multiplier;

	while (life > 0) {

		life--; // decrement remaining life counter
		age = conf->life_start - life;

		set_deltas(type, life, age, conf->multiplier, &dx, &dy);

		// Use the original tree height during replay. A resize should relocate
		// the tree, not change the random growth decisions already made.
		if (dy > 0 && y > (conf->growth_height - 2)) {
			dy--;
		}

		// near-dead branch should branch into a lot of leaves
		if (life < 3) {
			if (branch(conf, objs, my_counters, y, x, DEAD, life) ==
				GROWTH_RESIZE) {
				return GROWTH_RESIZE;
			}
		}

		// dying trunk and dying shoot should branch into a lot of leaves
		else if ((type == TRUNK && life < (conf->multiplier + 2)) ||
				 ((type == SHOOT_LEFT || type == SHOOT_RIGHT) &&
				  life < (conf->multiplier + 2))) {
			if (branch(conf, objs, my_counters, y, x, DYING, life) ==
				GROWTH_RESIZE) {
				return GROWTH_RESIZE;
			}
		}
		// trunks should re-branch if either randomly, or upon every multiplier
		// steps
		else if (type == TRUNK &&
				 ((random_below(3) == 0) || (life % conf->multiplier == 0))) {

			// if trunk is branching and not about to die, create another trunk
			// with random life
			if ((random_below(8) == 0) && life > 7) {
				shoot_cooldown = conf->multiplier * 2;
				if (branch(conf, objs, my_counters, y, x, TRUNK,
						   life + (random_below(5) - 2)) == GROWTH_RESIZE) {
					return GROWTH_RESIZE;
				}
			}

			// otherwise create a shoot
			else if (shoot_cooldown <= 0) {
				shoot_cooldown = conf->multiplier * 2;

				int shootLife = life + conf->multiplier;
				my_counters->shoots++;
				my_counters->shoot_counter++;
				if (conf->verbosity) {
					mvwprintw(objs->tree_win, 4, 5, "shoots: %02d",
							  my_counters->shoots);
				}

				if (branch(conf, objs, my_counters, y, x,
						   (my_counters->shoot_counter % 2) + 1,
						   shootLife) == GROWTH_RESIZE) {
					return GROWTH_RESIZE;
				}
			}
		}
		shoot_cooldown--;

		if (conf->verbosity > 0) {
			mvwprintw(objs->tree_win, 5, 5, "dx: %02d", dx);
			mvwprintw(objs->tree_win, 6, 5, "dy: %02d", dy);
			mvwprintw(objs->tree_win, 7, 5, "type: %d", type);
			mvwprintw(objs->tree_win, 8, 5, "shootCooldown: % 3d",
					  shoot_cooldown);
		}

		x += dx;
		y += dy;

		choose_color(type, objs->tree_win);
		char *branchStr = choose_str(conf, type, life, dx, dy);

		wchar_t wc = 0;
		mbrtowc(&wc, branchStr, 32, NULL);
		int width = wcwidth(wc);
		if (width > 0 && x % width == 0)
			mvwprintw(objs->tree_win, y, x, "%s", branchStr);

		wattroff(objs->tree_win, A_BOLD);
		free(branchStr);

		my_counters->growth_steps++;
		if (conf->live &&
			my_counters->growth_steps >= my_counters->replay_until &&
			!(conf->load && my_counters->branches < conf->target_branch_count))
			updateScreen(conf->time_step);
	}
	return GROWTH_COMPLETE;
}

static int grow_tree(struct Config *conf, struct NcursesObjects *objs,
					 struct Counters *my_counters, int replay_until) {
	int maxY, maxX;
	getmaxyx(objs->tree_win, maxY, maxX);

	// Reset deterministic state before an initial draw or replay.
	my_counters->shoots = 0;
	my_counters->branches = 0;
	my_counters->shoot_counter = random_below(32768);
	my_counters->growth_steps = 0;
	my_counters->replay_until = replay_until;

	if (conf->verbosity > 0) {
		mvwprintw(objs->tree_win, 2, 5, "maxX: %03d, maxY: %03d", maxX, maxY);
	}

	int result = branch(conf, objs, my_counters, conf->base_origin_Y - 1,
						conf->base_origin_X + (conf->base_width / 2), TRUNK,
						conf->life_start);
	if (result == GROWTH_RESIZE)
		return result;

	update_panels();
	doupdate();
	return GROWTH_COMPLETE;
}

static void redraw_cur_tree(struct Config *conf, struct NcursesObjects *objs,
							struct Counters *my_counters) {
	int result = GROWTH_RESIZE;
	int replay_until = my_counters->growth_steps;
	while (result == GROWTH_RESIZE) {
		xoshiro256plusplus_seed((uint64_t)conf->seed);
		init(conf, objs, 1);
		result = grow_tree(conf, objs, my_counters, replay_until);
		// A second resize can interrupt replay before it reaches the saved
		// progress. Keep replaying to that checkpoint rather than treating the
		// partial reconstruction as the tree's new growth state.
		if (result == GROWTH_RESIZE && my_counters->growth_steps > replay_until)
			replay_until = my_counters->growth_steps;
	}
}