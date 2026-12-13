#include <criterion/criterion.h>

#include "logical_grid.h"
#include "quene.h"
#include "utility.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

Test(logical_grid, make_and_set) {
	LOGICAL_GRID_TYPE *grid =
		lggrid_make(LOGICAL_GRID_ROW, LOGICAL_GRID_COLUMN);

	cr_assert_not_null(grid);
	lggrid_set(grid, 3, 2, UINT64_C(0x12345678));
	cr_assert_eq(*lggrid_get(grid, 3, 2), UINT64_C(0x12345678));
	lggrid_set(grid, 0, 1, UINT64_C(1));
	cr_assert_eq(*lggrid_get(grid, 0, 1), UINT64_C(1));
	free(grid);
}

Test(logical_grid, bounds) {
	cr_assert(lggrid_in_bounds(0, 1));
	cr_assert(lggrid_in_bounds(LOGICAL_GRID_COLUMN - 1,
							   LOGICAL_GRID_ROW));
	cr_assert_not(lggrid_in_bounds(-1, 1));
	cr_assert_not(lggrid_in_bounds(0, 0));
	cr_assert_not(lggrid_in_bounds(LOGICAL_GRID_COLUMN, 1));
	cr_assert_not(lggrid_in_bounds(0, LOGICAL_GRID_ROW + 1));
}

Test(utility, pack_unpack_round_trip) {
	const uint64_t code = pack(12, 19, 7, 3, -1, 2);
	int16_t x = 0;
	int16_t y = 0;
	int16_t life = 0;
	uint8_t type = 0;
	int dx = 0;
	int dy = 0;

	cr_assert_not(is_empty(code));
	unpack(code, &x, &y, &life, &type, &dx, &dy);
	cr_assert_eq(x, 12);
	cr_assert_eq(y, 19);
	cr_assert_eq(life, 7);
	cr_assert_eq(type, 3);
	cr_assert_eq(dx, -1);
	cr_assert_eq(dy, 2);
}

static FIFOQuene queue;
static uint64_t queue_in[LOGICAL_GRID_ROW * LOGICAL_GRID_COLUMN];
static uint64_t queue_out[LOGICAL_GRID_ROW * LOGICAL_GRID_COLUMN];

Test(quene, push_pop) {
	quene_init(&queue);
	cr_assert(quene_empty(&queue));

	memset(queue_in, 0, sizeof(queue_in));
	queue_in[0] = UINT64_C(7);
	queue_in[1] = UINT64_C(9);
	cr_assert(quene_push(&queue, queue_in));
	cr_assert_not(quene_empty(&queue));

	memset(queue_out, 0, sizeof(queue_out));
	cr_assert(quene_pop(&queue, queue_out));
	cr_assert_eq(queue_out[0], UINT64_C(7));
	cr_assert_eq(queue_out[1], UINT64_C(9));
	cr_assert(quene_empty(&queue));
	cr_assert_not(quene_pop(&queue, queue_out));
}

Test(quene, ring_capacity) {
	int i;

	quene_init(&queue);
	memset(queue_in, 0, sizeof(queue_in));
	for (i = 0; i < QUENE_CAPACITY - 1; ++i)
		cr_assert(quene_push(&queue, queue_in));
	cr_assert(quene_full(&queue));
	cr_assert_not(quene_push(&queue, queue_in));
}

static void *thread_worker(void *arg) {
	int *value = (int *)arg;

	*value = 42;
	thread_memory_barrier();
	return NULL;
}

Test(thread, start_join) {
	int value = 0;
	ThreadHandle thread = thread_start(thread_worker, &value);

	cr_assert(thread_ok(thread));
	thread_join(thread);
	cr_assert_eq(value, 42);
}
