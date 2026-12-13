/**
 * @file logical_grid.h
 * @author ModelTR(mxtian_ran@163.com)
 * @brief
 * @version 0.1
 * @date 2026-12-05
 *
 * @copyright MIT License
 *
 */

#pragma once

#include <corecrt.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#define LOGICAL_GRID_ROW 128
#define LOGICAL_GRID_COLUMN 128

#define LOGICAL_GRID_TYPE uint64_t

static inline LOGICAL_GRID_TYPE *lggrid_make(const uint16_t row,
                                             const uint16_t column) {
    if (row == 0 || column == 0)
        return NULL;
    LOGICAL_GRID_TYPE *cell = calloc((size_t)column * row, sizeof(uint64_t));
    if (cell == NULL) {
        return NULL;
    }
    return cell;
}

static inline size_t lggrid_idx(size_t x, size_t y) {
    return (((y - 1) * LOGICAL_GRID_ROW) + x);
}

/* Logical canvas coordinates: x in [0, TREE_CANVAS_COLUMN), y in [1,
 * TREE_CANVAS_ROW].  Rows are 1-based because branch() starts the tree on the
 * bottom row. */
static inline bool lggrid_in_bounds(int x, int y) {
    return x >= 0 && x < LOGICAL_GRID_COLUMN && y >= 1 && y <= LOGICAL_GRID_ROW;
}

static inline void lggrid_set(LOGICAL_GRID_TYPE *logic_gird, size_t x, size_t y,
                              uint64_t value) {
    logic_gird[lggrid_idx(x, y)] = value;
}

static inline LOGICAL_GRID_TYPE *lggrid_get(LOGICAL_GRID_TYPE *logic_gird,
                                            size_t x, size_t y) {
    return &logic_gird[lggrid_idx(x, y)];
}