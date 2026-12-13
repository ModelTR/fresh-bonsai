/**
 * @file thread_smoke.c
 * @brief Minimal cross-backend thread test: Win32 for MSVC, pthread elsewhere.
 */

#include "thread.h"

#include <stdio.h>

#define THREAD_COUNT 4
#define ITERATIONS 20000

static int results[THREAD_COUNT];

static void *worker(void *arg) {
	int index = *(int *)arg;
	int sum = 0;
	int i;

	for (i = 0; i < ITERATIONS; ++i) {
		sum += i ^ (index * 17);
		if ((i & 1023) == 0)
			thread_yield();
	}
	thread_memory_barrier();
	results[index] = sum;
	thread_memory_barrier();
	return NULL;
}

int main(void) {
	ThreadHandle threads[THREAD_COUNT];
	int indices[THREAD_COUNT];
	int i;

	for (i = 0; i < THREAD_COUNT; ++i) {
		indices[i] = i;
		threads[i] = thread_start(worker, &indices[i]);
		if (!thread_ok(threads[i])) {
			fprintf(stderr, "thread %d failed to start\n", i);
			return 1;
		}
	}

	for (i = 0; i < THREAD_COUNT; ++i)
		thread_join(threads[i]);

	for (i = 0; i < THREAD_COUNT; ++i) {
		if (results[i] == 0) {
			fprintf(stderr, "thread %d produced no result\n", i);
			return 1;
		}
	}

	printf("thread backend ok (%d threads)\n", THREAD_COUNT);
	return 0;
}
