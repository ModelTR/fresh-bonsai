/**
 * @file thread.h
 * @brief Minimal thread backend: Win32 for MSVC/clang-cl, pthread otherwise.
 *
 * The rest of the project uses only these five primitives, so the two
 * backends stay interchangeable without leaking platform headers.
 */

#pragma once

#include <pthread_time.h>
#include <stdbool.h>
#include <stdint.h>

typedef void *(*thread_fn)(void *);

#ifdef _MSC_VER

#include <windows.h>

typedef struct ThreadHandle {
	HANDLE handle;
	bool ok;
} ThreadHandle;

typedef struct ThreadStart {
	thread_fn fn;
	void *arg;
} ThreadStart;

static DWORD WINAPI thread_win_entry(LPVOID param) {
	ThreadStart *start = (ThreadStart *)param;
	thread_fn fn = start->fn;
	void *arg = start->arg;

	free(start);
	fn(arg);
	return 0;
}

static ThreadHandle thread_start(thread_fn fn, void *arg) {
	ThreadHandle out = {NULL, false};
	ThreadStart *start = (ThreadStart *)malloc(sizeof(*start));

	if (start == NULL)
		return out;
	start->fn = fn;
	start->arg = arg;
	out.handle = CreateThread(NULL, 0, thread_win_entry, start, 0, NULL);
	out.ok = out.handle != NULL;
	if (!out.ok)
		free(start);
	return out;
}

static void thread_join(ThreadHandle thread) {
	if (thread.ok) {
		WaitForSingleObject(thread.handle, INFINITE);
		CloseHandle(thread.handle);
	}
}

static inline bool thread_ok(ThreadHandle thread) { return thread.ok; }

static inline void thread_yield(void) { SwitchToThread(); }

static inline void thread_memory_barrier(void) { MemoryBarrier(); }

static inline void thread_sleep_ms(unsigned int ms) { Sleep((DWORD)ms); }

#else /* pthread */

#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <time.h>

typedef struct ThreadHandle {
	pthread_t handle;
	bool ok;
} ThreadHandle;

static ThreadHandle thread_start(thread_fn fn, void *arg) {
	ThreadHandle out;

	out.ok = pthread_create(&out.handle, NULL, fn, arg) == 0;
	return out;
}

static void thread_join(ThreadHandle thread) {
	if (thread.ok)
		pthread_join(thread.handle, NULL);
}

static inline bool thread_ok(ThreadHandle thread) { return thread.ok; }

static inline void thread_yield(void) { sched_yield(); }

static inline void thread_memory_barrier(void) {
	atomic_thread_fence(memory_order_seq_cst);
}

static inline void thread_sleep_ms(unsigned int ms) {
	struct timespec ts;

	ts.tv_sec = (time_t)(ms / 1000U);
	ts.tv_nsec = (long)(ms % 1000U) * 1000000L;
	nanosleep(&ts, NULL);
}

#endif
