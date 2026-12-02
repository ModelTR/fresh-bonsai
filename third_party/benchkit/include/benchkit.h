/*
 * benchkit.h - the single header users include.
 *
 * Design goals:
 *   - Zero intrusiveness: business code is unchanged; benchmarks live in
 *     separate translation units that include this header only.
 *   - Portability: Windows (MSVC-style ABI or MinGW) and Linux/POSIX.
 *   - Minimal dependencies: b63 (vendored single header) + optional platform
 *     APIs. No C++ required.
 *
 * Enable optional metric groups with compile definitions:
 *   BENCHKIT_CPU_TIME      -> cpu_time counter (process CPU time, ns)
 *   BENCHKIT_HEAP          -> heap_bytes / heap_calls counters (link-wrap based)
 *   BENCHKIT_CACHE_BRANCH  -> cache/branch counters (Linux perf_event only)
 *
 * Typical benchmark file:
 *
 *   #include "benchkit.h"
 *
 *   B63_BASELINE(string_hash, n) {
 *     unsigned h = fnv1a(g_data, (size_t)n);
 *     B63_KEEP(h);
 *   }
 *
 *   int main(int argc, char **argv) {
 *     B63_RUN(argc, argv);      // or B63_RUN_WITH("time,cpu_time,...", ...)
 *     return 0;
 *   }
 */
#ifndef BENCHKIT_H_INCLUDED
#define BENCHKIT_H_INCLUDED

/* b63: micro-benchmark engine (vendored, Apache-2.0). */
#include "b63/b63.h"

#if defined(BENCHKIT_CPU_TIME)
#include "benchkit/bk_cpu_time.h"
#endif

#if defined(BENCHKIT_HEAP)
#include "benchkit/bk_heap.h"
#endif

#if defined(BENCHKIT_CACHE_BRANCH)
#include "benchkit/bk_cache_branch.h"
#endif

/*
 * Convenience: default counter list for B63_RUN_WITH.
 *
 * Usage:
 *   B63_RUN_WITH(BENCHKIT_DEFAULT_COUNTERS, argc, argv);
 *
 * The list is a compile-time string literal; unavailable counters are simply
 * not referenced so the same source builds on every platform.
 */
#if defined(BENCHKIT_HEAP) && defined(BENCHKIT_CPU_TIME)
#define BENCHKIT_DEFAULT_COUNTERS "time,cpu_time,heap_bytes,heap_calls"
#elif defined(BENCHKIT_HEAP)
#define BENCHKIT_DEFAULT_COUNTERS "time,heap_bytes,heap_calls"
#elif defined(BENCHKIT_CPU_TIME)
#define BENCHKIT_DEFAULT_COUNTERS "time,cpu_time"
#else
#define BENCHKIT_DEFAULT_COUNTERS "time"
#endif

#endif /* BENCHKIT_H_INCLUDED */
