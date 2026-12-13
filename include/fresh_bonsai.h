/**
 * @file gen_tree.h
 * @author ModelTR(mxtian_ran@163.com)
 * @brief Tree generation part
 * @version 0.2
 * @date 2026-12-9
 *
 * @copyright MIT License
 *
 */

#pragma once

#define WIDGETS_IMPLEMENTATION

#include "common.h"
#include "utility.h"
#include "logical_grid.h"
#include "char_grid.h"
#include "thread.h"
#include "widgets.h"
#include "tui.h"
#include "json.h"

#include "curses.h"
#include "xoshiro256plusplus.h"
#include "cJSON.h"

#include <limits.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <assert.h>
#include <handleapi.h>
#include <minwindef.h>
#include <processthreadsapi.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <synchapi.h>
#include <time.h>
#include <wchar.h>
#include <windows.h>
#include <winnt.h>

/**
 * @param type
 * @param life
 * @param age
 * @param multiplier
 * @brief above param will take part in the calculation of dx and dy.
 * @param return_dx
 * @param return_dy
 * @brief the dx and dy will be used for put symbol, choose leaf and choose
 * color.
 */
static void set_deltas(BranchType type, int life, int age, int multiplier,
                       int *return_dx, int *return_dy) {
    int dx = 0;
    int dy = 0;
    int dice;
    switch (type) {
    case TRUNK: {
        if (age <= 2 || life < 4) {
            dy = 0;
            dx = randbl(3) - 1;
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
            dx = randbl(3) - 1;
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
        dx = randbl(3) - 1;
    } break;
    }
    *return_dx = dx;
    *return_dy = dy;
}

/**
 * @return a ASCII symbol decided from branch type, branch life, dx and dy.
 * @if branch type is DYING and DEAD, will return symbol repersenting leaf.
 * @else return the the symbol repersenting truncks and shoots.
 * @endif
 *
 */

static const char *choose_str(const Config *conf, BranchType type,
                              const int life, const int dx, const int dy) {
    /* A leaf glyph is a valid fallback: an unset palette entry should look
     * like foliage, not like a rendering error ('?'). */
    static const char fallback[] = "*";
    static char leaf[CHAR_GRID_CELL_CHARS + 1];
    const char *src;

    if (life < 4)
        type = DYING;

    switch (type) {
    case TRUNK: {
        if (dy == 0) {
            return "/~";
        } else if (dx < 0) {
            return "\\|";
        } else if (dx == 0) {
            return "/|\\";
        } else if (dx > 0) {
            return "|/";
        }
    }
    case SHOOT_LEFT: {
        if (dy > 0) {
            return "\\";
        } else if (dy == 0) {
            return "\\_";
        } else if (dx < 0) {
            return "\\|";
        } else if (dx == 0) {
            return "/|";
        } else if (dx > 0) {
            return "/";
        }
    }
    case SHOOT_RIGHT: {
        if (dy > 0) {
            return "/";
        } else if (dy == 0) {
            return "_/";
        } else if (dx < 0) {
            return "\\|";
        } else if (dx == 0) {
            return "/|";
        } else if (dx > 0) {
            return "/";
        }
    }
    case DYING:
    case DEAD: {
        int idx;

        if (conf->leaves_sz <= 0)
            return fallback;
        idx = (int)(xoshiro256plusplus_next() % (uint64_t)conf->leaves_sz);
        if (conf->leaves[idx][0] == '\0')
            return fallback;
        src = conf->leaves[idx];
        leaf[0] = src[0];
        leaf[1] = (src[0] != '\0' && src[1] != '\0') ? src[1] : '\0';
        leaf[2] = '\0';
        return leaf;
    }
    default:
        return fallback;
    }
}

static attr_t choose_color(BranchType type, int row, int col) {
    (void)row;
    (void)col;

    switch (type) {
    case TRUNK:
    case SHOOT_LEFT:
    case SHOOT_RIGHT:
        if (randbl(2) == 0) {
            return A_BOLD | COLOR_WOOD_BRIGHT;
        } else {
            return COLOR_WOOD_DARK;
        }
    case DYING:
        if (randbl(10) == 0) {
            return A_BOLD | COLOR_LEAF_BRIGHT;
        } else {
            return COLOR_LEAF_BRIGHT;
        }
    case DEAD:
        if (randbl(3) == 0) {
            return A_BOLD | COLOR_LEAF_DARK;
        } else {
            return COLOR_LEAF_DARK;
        }
    default:
        return COLOR_TEXT;
    }
}

/**
 * @brief A simple triple buffer for generating tree and  rendering it actually.
 */

typedef struct Snapshot {
    uint64_t grid[TREE_CANVAS_ROW * TREE_CANVAS_COLUMN];
    uint64_t version;
} Snapshot;
static Snapshot slots[3];

/**
 * @note
 * g_write: the snapshot slot being writen.
 * g_ready: the snapshot slot ready to be rendered.
 * g_render: the snapshot slot is being rendered.
 */

static Snapshot *g_write = &slots[0];
static _Atomic(Snapshot *) g_ready = &slots[1];
static Snapshot *g_render = &slots[2];

static _Atomic uint64_t g_published_version = 0;
static uint64_t g_version = 0;

static void reset_snapshots(void) {
    g_write = &slots[0];
    atomic_store_explicit(&g_ready, &slots[1], memory_order_relaxed);
    g_render = &slots[2];
    g_version = 0;
    slots[0].version = 0;
    slots[1].version = 0;
    slots[2].version = 0;
    atomic_store_explicit(&g_published_version, 0, memory_order_relaxed);
}

/**
 * @brief store the grid into g_ready atomically, and update the slot version
 *
 */
static void publish_grid(const LOGICAL_GRID_TYPE *grid) {
    Snapshot *w = g_write;
    memcpy(w->grid, grid, sizeof(w->grid));
    w->version = ++g_version;
    Snapshot *old_ready =
        atomic_exchange_explicit(&g_ready, w, memory_order_acq_rel);

    g_write = old_ready;
    atomic_store_explicit(&g_published_version, w->version,
                          memory_order_release);
}

#define M_DT (1.0 / 60.0)
#define M_MAX_LAG (0.25)

/**
 * @brief A fixed logical stride in 1/60.
 */
static const double DT = M_DT;
/**
 * @brief The maxiumn lag to tick once
 */
static const double MAX_LAG = M_MAX_LAG;

/**
 * @brief branch() invoke this function while wirting a cell every time to
 * determine whether publish logical grid in a logical steps, and wait until a
 * fixed time interval has passed to generate next logical grid. In general, to
 * limit the speed of generating tree.
 */
static void lgtick(Context *ctx, LOGICAL_GRID_TYPE *grid) {
    Config *conf = &ctx->conf;
    double now;

    if (conf->render_step <= 0 || !conf->live) {
        return;
    }

    /// @details  publish logical grid in "render_step"
    ctx->steps++;
    if (conf->render_step == 1 || (ctx->steps % conf->render_step) == 0) {
        publish_grid(grid);
    }

    /// @details extend a DT time interval and waiting for reaching it.

    now = fnow();
    if (ctx->last_gen_time <= 0.0 || now - ctx->last_gen_time > MAX_LAG) {
        ctx->last_gen_time = now;
    }
    ctx->last_gen_time += DT;

    while ((now = fnow()) < ctx->last_gen_time) {
        const double remain = ctx->last_gen_time - now;
        if (remain > 0.002)
            thread_sleep_ms(1);
        else
            thread_yield();
    }
}

static int branch(Context *ctx, int16_t x, int16_t y, int16_t life,
                  BranchType type) {
    Counters *counters = &ctx->counters;
    Config *conf = &ctx->conf;
    LOGICAL_GRID_TYPE *grid = ctx->lggrid;

    counters->branches++;
    int dx = 0;
    int dy = 0;
    int age = 0;
    int shoot_cooldown = conf->multiplier;

    while (life > 0) {

        /// @note decrece remaining life counter
        age = conf->life_start - (--life);

        set_deltas(type, life, age, conf->multiplier, &dx, &dy);

        /// @note keep the tree inside the logical grid.
        if (dy > 0 && y >= TREE_CANVAS_ROW - 1) {
            dy--;
        }

        /**
         * @if branch is near-dead, it should branch into a lot of leaves
         * @elseif branch is dying trunk, it should branch into a lot of leaves
         * @elseif branch is dying shoot, it should branch into a lot of leaves
         * @elseif either randomly or upon every multiplier steps, trunks should
         * re-branch
         */

        /// @note near-dead branch should branch into a lot of leaves
        if (life < 3) {
            if (branch(ctx, x, y, life, DEAD) == GROWTH_RESIZE) {
                return GROWTH_RESIZE;
            }
        }

        else if (type == TRUNK && (life < (conf->multiplier + 2))) {
            if (branch(ctx, x, y, life, DYING) == GROWTH_RESIZE) {
                return GROWTH_RESIZE;
            }
        } else if ((type == SHOOT_LEFT || type == SHOOT_RIGHT) &&
                    life < (conf->multiplier + 2)) {
            if (branch(ctx, x, y, life, DYING) == GROWTH_RESIZE) {
                return GROWTH_RESIZE;
            }
        } else if (type == TRUNK &&
                   ((randbl(3) == 0) || (life % conf->multiplier == 0))) {

            /**
             * @if trunk is branching and not about to die, create another trunk
             * with random life
             * @elseif create a shoot
             */

            if ((randbl(8) == 0) && life > 7) {
                shoot_cooldown = conf->multiplier * 2;
                if (branch(ctx, x, y, life + (randbl(5) - 2), TRUNK) ==
                    GROWTH_RESIZE) {
                    return GROWTH_RESIZE;
                }
            }

            else if (shoot_cooldown <= 0) {
                shoot_cooldown = conf->multiplier * 2;

                int shoot_life = life + conf->multiplier;
                counters->shoots++;
                counters->shoot_counter++;

                if (branch(ctx, x, y, shoot_life,
                           (counters->shoot_counter % 2) + 1) ==
                    GROWTH_RESIZE) {
                    return GROWTH_RESIZE;
                }
            }
        }
        shoot_cooldown--;

        x += dx;
        y += dy;

        if (lggrid_in_bounds(x, y)) {
            lggrid_set(grid, (size_t)x, (size_t)y,
                       pack(x, y, life, type, dx, dy));
        }
        counters->growth_steps++;
        lgtick(ctx, grid);
    }
    return GROWTH_COMPLETE;
}

static int grow_tree(Context *ctx, int replay_until) {
    Counters *counters = &ctx->counters;
    Config *conf = &ctx->conf;
    LOGICAL_GRID_TYPE *grid = ctx->lggrid;

    counters->shoots = 0;
    counters->branches = 0;
    counters->shoot_counter = randbl(32768);
    counters->growth_steps = 0;
    counters->replay_until = replay_until;

    if (grid == NULL) {
        return GROWTH_COMPLETE;
    }

    memset(grid, 0, sizeof(uint64_t) * TREE_CANVAS_ROW * TREE_CANVAS_COLUMN);

    int result = branch(ctx, TREE_CANVAS_COLUMN / 2, TREE_CANVAS_ROW,
                        conf->life_start, TRUNK);
    if (result == GROWTH_RESIZE)
        return result;
    return GROWTH_COMPLETE;
}

/**
 * @brief map one world row to one character row (and one world column to one
 * character cell), anchored at the tree's start point.
 */

static void draw_char_grid(const struct Config *conf,
                           const LOGICAL_GRID_TYPE *logic_grid,
                           CharGrid *char_grid) {
    int start_x;
    int start_y;
    int view_min_y;
    int view_min_x;
    int row;
    int column;

    if (conf == NULL || logic_grid == NULL || char_grid == NULL ||
        char_grid->rows <= 0 || char_grid->columns <= 0)
        return;

    start_x = TREE_CANVAS_COLUMN / 2;
    start_y = TREE_CANVAS_ROW;
    view_min_y = start_y - char_grid->rows + 1;
    view_min_x = start_x - (char_grid->columns / 2);

    /// @note every frame starts from a clean grid.
    chgrid_clear_all(char_grid);
    for (row = 0; row < char_grid->rows; ++row) {
        for (column = 0; column < char_grid->columns; ++column) {
            chgrid_set_cell(char_grid, row, column, "", CHAR_GRID_WIDTH_MIN);
        }
    }

    for (row = 0; row < TREE_CANVAS_ROW; ++row) {
        for (column = 0; column < TREE_CANVAS_COLUMN; ++column) {
            const uint64_t cell =
                logic_grid[((size_t)row * TREE_CANVAS_COLUMN) + (size_t)column];
            int16_t x = 0;
            int16_t y = 0;
            int16_t life = 0;
            uint8_t type = 0;
            int dx = 0;
            int dy = 0;
            int srow;
            int scolumn;
            enum BranchType t;

            if (is_empty(cell)) {
                continue;
            }
            unpack(cell, &x, &y, &life, &type, &dx, &dy);
            srow = (int)y - view_min_y;
            scolumn = (int)x - view_min_x;
            if (srow < 0 || srow >= char_grid->rows || scolumn < 0 ||
                scolumn >= char_grid->columns) {
                continue;
            }

            t = (BranchType)type;
            {
                const char *text = choose_str(conf, t, life, dx, dy);
                int width = (int)strlen(text);

                if (width < CHAR_GRID_WIDTH_MIN)
                    width = CHAR_GRID_WIDTH_MIN;
                if (width > CHAR_GRID_WIDTH_MAX)
                    width = CHAR_GRID_WIDTH_MAX;
                if (chgrid_set_cell(char_grid, srow, scolumn, text, width) !=
                    CHAR_GRID_OK) {
                    continue;
                }
            }
            chgrid_set_attr(char_grid, srow, scolumn,
                            choose_color(t, srow, scolumn));
        }
    }
}

static bool grid_view_resize(CharGrid *view, WINDOW *win) {
    int max_y = 0;
    int max_x = 0;
    int rows;
    int cols;

    /// @note use the full tree window.
    getmaxyx(win, max_y, max_x);
    rows = max_y;
    if (rows > LOGICAL_GRID_ROW)
        rows = LOGICAL_GRID_ROW;
    cols = (max_x - 1) / CHAR_GRID_CELL_CHARS;
    if (cols > LOGICAL_GRID_COLUMN)
        cols = LOGICAL_GRID_COLUMN;
    if (rows <= 0 || cols <= 0)
        return false;
    if (view->rows == rows && view->columns == cols)
        return true;
    chgrid_free(view);
    return chgrid_init(view, rows, cols) == CHAR_GRID_OK;
}

static void *grid_producer_main(void *param) {
    Context *ctx = (Context *)param;

    Config *conf = &ctx->conf;

    xoshiro256plusplus_seed((uint64_t)conf->seed);
    (void)grow_tree(ctx, 0);
    /// @note publish the finished tree so the renderer always ends on the
    /// complete picture
    publish_grid(ctx->lggrid);
    thread_memory_barrier();
    conf->producer_done = true;
    thread_memory_barrier();
    return NULL;
}

static void
root_anchor_offest(Context *ctx, CharGrid *view,
                   const uint64_t snap[TREE_CANVAS_ROW * TREE_CANVAS_COLUMN],
                   int *ret_offest_x, int *ret_offest_y) {
    int offset_x;
    int offset_y;

    NcursesObjects *objs = &ctx->nobjs;
    Config *conf = &ctx->conf;

    int max_y = getmaxy(objs->tree_win);
    {
        const int gap = 0;
        const int base_center = conf->base_origin_X + (conf->base_width / 2);
        const int view_min_y = TREE_CANVAS_ROW - view->rows + 1;
        const int view_min_x = (TREE_CANVAS_COLUMN / 2) - (view->columns / 2);
        int root_y = -1;
        int root_x_sum = 0;
        int root_count = 0;
        int root_col;
        int root_row;
        int prefix_width = 0;
        int root_width;
        int row;
        int column;

        for (row = 0; row < TREE_CANVAS_ROW; ++row) {
            for (column = 0; column < TREE_CANVAS_COLUMN; ++column) {
                const uint64_t cell =
                    snap[((size_t)row * TREE_CANVAS_COLUMN) + (size_t)column];
                int16_t x = 0;
                int16_t y = 0;
                int16_t life = 0;
                uint8_t type = 0;
                int dx = 0;
                int dy = 0;

                if (is_empty(cell))
                    continue;
                unpack(cell, &x, &y, &life, &type, &dx, &dy);
                if ((int)y > root_y) {
                    root_y = (int)y;
                    root_x_sum = (int)x;
                    root_count = 1;
                } else if ((int)y == root_y) {
                    root_x_sum += (int)x;
                    ++root_count;
                }
            }
        }
        root_col = root_count > 0 ? (root_x_sum / root_count) - view_min_x
                                  : view->columns / 2;
        root_row = root_y - view_min_y;
        if (root_col < 0)
            root_col = 0;
        if (root_col >= view->columns)
            root_col = view->columns - 1;
        if (root_row < 0)
            root_row = 0;
        if (root_row >= view->rows)
            root_row = view->rows - 1;

        for (column = 0; column < root_col; ++column) {
            prefix_width += char_grid_get_width(view, root_row, column) + gap;
        }
        root_width = char_grid_get_width(view, root_row, root_col);
        if (root_width < CHAR_GRID_WIDTH_MIN)
            root_width = CHAR_GRID_WIDTH_MIN;
        offset_x = base_center - prefix_width - (root_width / 2);
    }
    if (offset_x < 0) {
        offset_x = 0;
    }

    offset_y = max_y - 1 - view->rows;
    if (offset_y < 0) {
        offset_y = 0;
    }

    *ret_offest_x = offset_x;
    *ret_offest_y = offset_y;
}

static void *grid_consumer_main(void *param) {
    Context *ctx = (Context *)param;

    Config *conf = &ctx->conf;
    NcursesObjects *objs = &ctx->nobjs;

    uint64_t cur_snap[TREE_CANVAS_ROW * TREE_CANVAS_COLUMN];
    uint64_t prev_snap[TREE_CANVAS_ROW * TREE_CANVAS_COLUMN];
    uint64_t drawn_version = 0;
    bool have_prev = false;
    CharGrid view = {.rows = 0, .columns = 0, .cells = NULL, .attrs = NULL};
    bool view_ok = true;

    /// @note draw whatever the grower published most recently and let it
    /// overwrite older frames.  `drawn_version` is the only thing that gates a
    /// repaint
    for (;;) {
        uint64_t published;
        Snapshot *new_render;

        published =
            atomic_load_explicit(&g_published_version, memory_order_acquire);
        if (published == drawn_version) {

            /**
             * @if grower once done, leave.
             * @else wait for the next logical step.
             * @endif non-live: skip intermediate frames.
             */
            if (conf->producer_done) {
                break;
            }

            if (conf->live) {
                thread_sleep_ms(1);
            } else {
                thread_yield();
            }
            continue;
        }

        if (!conf->live && !conf->producer_done) {
            thread_yield();
            continue;
        }

        new_render =
            atomic_exchange_explicit(&g_ready, g_render, memory_order_acq_rel);
        g_render = new_render;

        /// @if grower has stopped and handed back our own slot. there is
        /// nothing newer to paint
        if (new_render->version <= drawn_version) {
            continue;
        }
        drawn_version = new_render->version;
        memcpy(cur_snap, new_render->grid, sizeof(cur_snap));

        if (!view_ok || (have_prev && memcmp(prev_snap, cur_snap, sizeof(prev_snap)) == 0)) {
            continue;
        }
        memcpy(prev_snap, cur_snap, sizeof(prev_snap));
        have_prev = true;
        if (!grid_view_resize(&view, objs->tree_win)) {
            ctx->render_failed = true;
            view_ok = false;
            continue;
        }

        draw_char_grid(conf, cur_snap, &view);

        /**
         * @brief find the lowest non-empty row (the visible root) and anchor
         * its average column to the pot's centre.
         */

        int offset_x;
        int offset_y;

        root_anchor_offest(ctx, &view, cur_snap, &offset_x, &offset_y);

        werase(objs->tree_win);
        if (!chgrid_render(&view, objs->tree_win, offset_x, offset_y,
                           CHAR_GRID_WIDTH_MIN, 0)) {
            ctx->render_failed = true;
            view_ok = false;
            continue;
        }
        wrefresh(objs->tree_win);
        if (conf->frame_delay_ms > 0) {
            napms(conf->frame_delay_ms);
        }
    }
    chgrid_free(&view);
    return NULL;
}

/**
 * @brief Actually generate tree logically and render it into terminal intwo
 * thread
 * @details Through two independent thread, one generating tree logically
 * and store a compact logical grid into a public three slot buffer, the
 * other one pick a a grid from buffer and rendering the whole scence
 * one-time.
 * @return true  while do all clean up
 * @return false while the context or window to render tree is empty
 */

bool grid_tree_run(Context *ctx, WINDOW *tree_win) {

    Config *conf;
    NcursesObjects *objs;

    uint64_t *grid = NULL;
    ThreadHandle producer = {0};
    ThreadHandle consumer = {0};
    bool ok = false;

    if (ctx == NULL || tree_win == NULL) {
        return false;
    }
    conf = &ctx->conf;
    objs = &ctx->nobjs;
    grid = lggrid_make(TREE_CANVAS_ROW, TREE_CANVAS_COLUMN);
    if (grid == NULL) {
        goto cleanup;
    }

    ctx->lggrid = grid;
    objs->tree_win = tree_win;
    conf->producer_done = false;
    ctx->render_failed = false;
    reset_snapshots();
    ctx->steps = 0;
    ctx->last_gen_time = 0.0;

    consumer = thread_start(grid_consumer_main, ctx);
    if (!thread_ok(consumer)) {
        goto cleanup;
    }
    producer = thread_start(grid_producer_main, ctx);

    if (!thread_ok(producer)) {
        thread_memory_barrier();
        conf->producer_done = true;
        thread_memory_barrier();
        thread_join(consumer);
        goto cleanup;
    }

    thread_join(producer);
    thread_join(consumer);
    ok = ctx->render_failed == false;

cleanup:
    ctx->lggrid = NULL;
    free(grid);
    return ok;
}

static void default_preset_name(char *out, size_t cap) {
    time_t now = time(NULL);
    struct tm local;

#ifdef _WIN32
    localtime_s(&local, &now);
#else
    local = *localtime(&now);
#endif
    if (strftime(out, cap, "%Y-%m-%d_%H-%M-%S", &local) == 0)
        snprintf(out, cap, "preset");
}

static bool save_preset_object(const char *name, const cJSON *json) {
    char file[96];
    char path[PATH_MAX];
    char *text;
    FILE *fp;
    size_t length;
    int n;
    bool ok;

    if (name == NULL || name[0] == '\0' || json == NULL)
        return false;
    n = snprintf(file, sizeof(file), "%s.json", name);
    if (n < 0 || (size_t)n >= sizeof(file))
        return false;
    if (make_exe_path(file, path, sizeof(path)) != 0)
        return false;
    text = cJSON_Print(json);
    if (text == NULL)
        return false;
    fp = fopen(path, "wb");
    if (fp == NULL) {
        cJSON_free(text);
        return false;
    }
    length = strlen(text);
    ok = fwrite(text, 1, length, fp) == length && fputc('\n', fp) != EOF;
    if (fclose(fp) != 0)
        ok = false;
    cJSON_free(text);
    return ok;
}

static int ask_buttons(Context *ctx, const char *const *labels, int count,
                       const char *question) {
    Widget buttons[4];
    WidgetRect rect;
    WINDOW *win;
    MEVENT event;
    Config *conf = &ctx->conf;
    int rows = LINES;
    int columns = COLS;
    int total = 0;
    int focus = 0;
    int center;
    int x;
    int y;
    int i;
    int chosen = -1;

    if (count <= 0 || count > 4) {
        return -1;
    }

    if (question != NULL && question[0] != '\0') {
        int length = (int)strlen(question);
        int qx = (columns - length) / 2;

        if (qx < 0) {
            qx = 0;
        }
        mvprintw(rows / 2, qx, "%s", question);
        refresh();
    }

    for (i = 0; i < count; ++i) {
        total += (int)strlen(labels[i]) + 4;
        if (i + 1 < count) {
            total += 2;
        }
    }
    if (total > columns) {
        total = columns;
    }

    center = columns / 2;
    y = rows - 1;
    if (conf->base_width > 0 && conf->base_height > 0) {
        center = conf->base_origin_X + (conf->base_width / 2);
        y = conf->base_origin_Y + conf->base_height - 1;
    }
    x = center - (total / 2);
    if (x < 0) {
        x = 0;
    }
    if (x + total > columns) {
        x = columns - total;
    }
    if (y < 0) {
        y = 0;
    }
    if (y >= rows) {
        y = rows - 1;
    }

    win = newwin(1, total, y, x);
    if (win == NULL) {
        return -1;
    }
    keypad(win, TRUE);

    x = 0;
    for (i = 0; i < count; ++i) {
        buttons[i] = widget_button(x, 0, labels[i]);
        buttons[i].focused = (i == focus);
        buttons[i].dirty = true;
        widget_draw(win, &buttons[i]);
        x += (int)strlen(labels[i]) + 4 + 2;
    }
    wrefresh(win);

    for (;;) {
        int key = wgetch(win);

        if (key == ERR) {
            napms(10);
            continue;
        }
        if (key == 'q' || key == 'Q' || key == 27) {
            chosen = -1;
            break;
        }
        if (key == KEY_MOUSE && getmouse(&event) == OK) {
            int wy = event.y;
            int wx = event.x;

            if (wmouse_trafo(win, &wy, &wx, FALSE)) {
                for (i = 0; i < count; ++i) {
                    rect = widget_rect(&buttons[i]);
                    if (wx >= rect.x && wx < rect.x + rect.w && wy >= rect.y &&
                        wy < rect.y + rect.h) {
                        chosen = i;
                        break;
                    }
                }
            }
            if (chosen >= 0) {
                break;
            }

            continue;
        }
        if (key == '\t' || key == KEY_RIGHT) {
            focus = (focus + 1) % count;
        } else if (key == KEY_LEFT) {
            focus = (focus + count - 1) % count;
        } else if (key == '\n' || key == '\r' || key == KEY_ENTER) {
            chosen = focus;
            break;
        } else if (key == 'y' || key == 'Y') {
            chosen = 0;
            break;
        } else if ((key == 'n' || key == 'N') && count > 1) {
            chosen = 1;
            break;
        } else {
            continue;
        }
        for (i = 0; i < count; ++i) {
            buttons[i].focused = (i == focus);
            buttons[i].dirty = true;
            widget_draw(win, &buttons[i]);
        }
        wrefresh(win);
    }
    delwin(win);
    return chosen;
}

static void reset_scene(Context *ctx, WINDOW *tree_win) {
    NcursesObjects *objs = &ctx->nobjs;

    clear();
    refresh();
    if (objs->base_win != NULL) {
        werase(objs->base_win);
        draw_base(objs->base_win, ctx->conf.base_type);
        wrefresh(objs->base_win);
    }
    werase(tree_win);
    wrefresh(tree_win);
}
