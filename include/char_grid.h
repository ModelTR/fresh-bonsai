/**
 * @file char_grid.h
 * @author ModelTR(mxtian_ran@163.com)
 * @brief
 * @version 0.1
 * @date 2026-11-26
 *
 * @copyright MIT License
 *
 */

#pragma once

#include <curses.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define CHAR_GRID_CELL_MAX 3
#define CHAR_GRID_DEFAULT_WIDTH 2
#define CHAR_GRID_CELL_CHARS CHAR_GRID_DEFAULT_WIDTH
#define CHAR_GRID_WIDTH_MIN 1
#define CHAR_GRID_WIDTH_MAX 3

#define CELL_STRIDE CHAR_GRID_CELL_MAX

typedef struct {
	int rows;
	int columns;
	char *cells; /* rows * cols * 2 bytes; unused cell = "\0" */
	uint8_t *widths;
	attr_t *attrs; /* one colour attribute per cell */
} CharGrid;

typedef enum CharGridResult {
	CHAR_GRID_OK = 0,
	CHAR_GRID_EBOUNDS = -1,
	CHAR_GRID_ETOOLONG = -2,
	CHAR_GRID_ENOTASCII = -3,
	CHAR_GRID_EWIDTH = -4,
} CharGridResult;

static void chgrid_free(CharGrid *grid) {
	if (grid == NULL)
		return;
	free(grid->cells);
	free(grid->widths);
	free(grid->attrs);
	grid->cells = NULL;
	grid->widths = NULL;
	grid->attrs = NULL;
	grid->rows = 0;
	grid->columns = 0;
}

static CharGridResult chgrid_init(CharGrid *grid, int rows, int columns) {
	size_t count;
	size_t i;

	if (grid == NULL || rows <= 0 || columns <= 0)
		return CHAR_GRID_EBOUNDS;
	count = (size_t)rows * (size_t)columns;
	grid->rows = rows;
	grid->columns = columns;
	grid->cells = (char *)calloc(count * CELL_STRIDE, sizeof(char));
	grid->widths = (uint8_t *)calloc(count, sizeof(uint8_t));
	grid->attrs =
		(attr_t *)calloc((size_t)rows * (size_t)columns, sizeof(attr_t));
	if (grid->cells == NULL || grid->attrs == NULL || grid->widths == NULL) {
		chgrid_free(grid);
		return CHAR_GRID_EBOUNDS;
	}
	for (i = 0; i < count; ++i)
		grid->widths[i] = CHAR_GRID_DEFAULT_WIDTH;
	return CHAR_GRID_OK;
}

static inline size_t cell_index(const CharGrid *grid, int row, int col) {
	return ((size_t)row * (size_t)grid->columns) + (size_t)col;
}

static inline char *cell_ptr(const CharGrid *grid, int row, int column) {
	return &grid->cells[cell_index(grid, row, column) * CELL_STRIDE];
}

static int text_len(const char *cell) {
	int length = 0;

	while (length < CELL_STRIDE && cell[length] != '\0')
		++length;
	return length;
}

static CharGridResult chgrid_clear(CharGrid *grid, int row, int column) {
	char *cell;

	if (grid == NULL || row < 0 || row >= grid->rows || column < 0 ||
		column >= grid->columns)
		return CHAR_GRID_EBOUNDS;
	cell = cell_ptr(grid, row, column);
	memset(cell, 0, CELL_STRIDE);
	if (grid->attrs != NULL)
		grid->attrs[cell_index(grid, row, column)] = 0;
	return CHAR_GRID_OK;
}

static void chgrid_clear_all(CharGrid *grid) {
	size_t count;
	size_t i;

	if (grid == NULL || grid->cells == NULL)
		return;
	count = (size_t)grid->rows * (size_t)grid->columns;
	memset(grid->cells, 0, count * CELL_STRIDE);
	if (grid->attrs != NULL)
		memset(grid->attrs, 0, count * sizeof(attr_t));
	for (i = 0; i < count; ++i)
		grid->widths[i] = CHAR_GRID_DEFAULT_WIDTH;
}

static inline int valid_width(int width) {
	return width >= CHAR_GRID_WIDTH_MIN && width <= CHAR_GRID_WIDTH_MAX;
}

/* Set cell (row, col): text is 0..2 printable ASCII chars.
 * "" or NULL clears the cell. Returns CHAR_GRID_OK or a CHAR_GRID_E* code. */
static CharGridResult chgrid_set_cell(CharGrid *grid, int row, int col,
									  const char *text, int width) {
	char *cell;
	size_t length;
	size_t i;

	if (grid == NULL || row < 0 || row >= grid->rows || col < 0 ||
		col >= grid->columns)
		return CHAR_GRID_EBOUNDS;
	if (!valid_width(width))
		return CHAR_GRID_EWIDTH;
	cell = cell_ptr(grid, row, col);
	if (text == NULL || text[0] == '\0') {
		memset(cell, 0, CELL_STRIDE);
		grid->widths[cell_index(grid, row, col)] = (uint8_t)width;
		return CHAR_GRID_OK;
	}
	length = strlen(text);
	if (length > CELL_STRIDE)
		return CHAR_GRID_ETOOLONG;
	for (i = 0; i < length; ++i) {
		unsigned char ch = (unsigned char)text[i];

		if (ch < 0x20 || ch > 0x7e)
			return CHAR_GRID_ENOTASCII;
	}
	if ((int)length > width)
		return CHAR_GRID_EWIDTH;
	memset(cell, 0, CELL_STRIDE);
	memcpy(cell, text, length);
	grid->widths[cell_index(grid, row, col)] = (uint8_t)width;
	return CHAR_GRID_OK;
}

static CharGridResult chgrid_set(CharGrid *grid, int row, int column,
								 const char *text) {
	int width;

	if (grid == NULL || row < 0 || row >= grid->rows || column < 0 ||
		column >= grid->columns)
		return CHAR_GRID_EBOUNDS;
	if (text == NULL || text[0] == '\0')
		return chgrid_clear(grid, row, column);
	width = grid->widths[cell_index(grid, row, column)];
	if ((int)strlen(text) > width)
		width = (int)strlen(text);
	return chgrid_set_cell(grid, row, column, text, width);
}

static CharGridResult char_grid_set_width(CharGrid *grid, int row, int col,
										  int width) {
	const char *cell;

	if (grid == NULL || row < 0 || row >= grid->rows || col < 0 ||
		col >= grid->columns)
		return CHAR_GRID_EBOUNDS;
	if (!valid_width(width))
		return CHAR_GRID_EWIDTH;
	cell = cell_ptr(grid, row, col);
	if (text_len(cell) > width)
		return CHAR_GRID_EWIDTH;
	grid->widths[cell_index(grid, row, col)] = (uint8_t)width;
	return CHAR_GRID_OK;
}

static int char_grid_get_width(const CharGrid *grid, int row, int col) {
	if (grid == NULL || row < 0 || row >= grid->rows || col < 0 ||
		col >= grid->columns)
		return -1;
	return (int)grid->widths[cell_index(grid, row, col)];
}

/* Colour attribute for one cell; ignored when the grid has no attribute plane.
 */
static int chgrid_set_attr(CharGrid *grid, int row, int column, attr_t attr) {
	if (grid == NULL || grid->attrs == NULL || row < 0 || row >= grid->rows ||
		column < 0 || column >= grid->columns)
		return CHAR_GRID_EBOUNDS;
	grid->attrs[cell_index(grid, row, column)] = attr;
	return CHAR_GRID_OK;
}

/* Cell contents ("", "A" or "AB"); NULL on a bad index. */
static const char *chgrid_get(const CharGrid *grid, int row, int column) {
	if (grid == NULL || row < 0 || row >= grid->rows || column < 0 ||
		column >= grid->columns)
		return NULL;
	return cell_ptr(grid, row, column);
}

int chgrid_row_width(const CharGrid *grid, int row, int gap) {
	int width = 0;
	int column;

	if (grid == NULL || row < 0 || row >= grid->rows || gap < 0)
		return -1;
	for (column = 0; column < grid->columns; ++column) {
		width += (int)grid->widths[((size_t)row * (size_t)grid->columns) +
								   (size_t)column];
		if (column + 1 < grid->columns)
			width += gap;
	}
	return width;
}

int chgrid_total_width(const CharGrid *grid, int gap) {
	int total = 0;
	int row;

	if (grid == NULL || gap < 0)
		return -1;
	for (row = 0; row < grid->rows; ++row) {
		int width = chgrid_row_width(grid, row, gap);

		if (width > total)
			total = width;
	}
	return total;
}

int char_grid_auto_cols(int max_x, int gap, int min_width) {
	int stride;

	if (max_x <= 0 || gap < 0 || !valid_width(min_width))
		return 0;
	stride = min_width + gap;
	return max_x / stride;
}

static bool chgrid_render(const CharGrid *grid, WINDOW *win, int x, int y,
						  int min_width, int gap) {
	attr_t current_attr = 0;
	int row;
	int max_x;
	int max_y;
	if (grid == NULL || win == NULL || min_width < CHAR_GRID_WIDTH_MIN ||
		gap < 0 || !valid_width(min_width)) {
		return false;
	}
	max_x = getmaxx(win);
	max_y = getmaxy(win);

	for (row = 0; row < grid->rows; ++row) {
		size_t base = (size_t)row * (size_t)grid->columns;
		int screen_x = x;
		int column;
		if (y + row < 0 || y + row >= max_y)
			break;
		for (column = 0; column < grid->columns; ++column) {
			const size_t index = base + (size_t)column;
			const char *text = &grid->cells[index * CELL_STRIDE];
			const int length = text_len(text);
			attr_t attr = grid->attrs != NULL ? grid->attrs[index] : 0;
			int width = (int)grid->widths[index];
			int i;

			if (width < min_width)
				width = min_width;
			/* Variable-width cells can exceed the window; clip the rest of
			 * the row instead of failing the whole frame. */
			if (screen_x + width > max_x)
				break;
			if (attr != current_attr) {
				if (current_attr != 0)
					wattroff(win, current_attr);
				if (attr != 0)
					wattron(win, attr);
				current_attr = attr;
			}
			if (mvwaddnstr(win, y + row, screen_x, text, width) == ERR) {
				if (current_attr != 0)
					wattroff(win, current_attr);
				return false;
			}
			for (i = length; i < width; ++i) {
				if (mvwaddch(win, y + row, screen_x + i, ' ') == ERR) {
					if (current_attr != 0)
						wattroff(win, current_attr);
					return false;
				}
			}
			screen_x += width + gap;
		}
	}
	return true;
}