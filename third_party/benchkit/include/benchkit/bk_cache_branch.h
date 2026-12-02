/*
 * bk_cache_branch.h - hardware PMU counters (cache misses, branch misses).
 *
 * Availability:
 *   Linux  : b63 ships an 'lpe' (linux perf_event) counter family. Use it via
 *            B63_RUN_WITH("time,lpe:cycles,lpe:cache-misses,lpe:branch-misses",
 *                          argc, argv);
 *            Requires perf_event_open permission:
 *              - run as root, or
 *              - sysctl -w kernel.perf_event_paranoid=-1
 *
 *   Windows: b63 has no ETW / PMU driver backend, so these counters are not
 *            available. BENCHKIT_HAS_PMU is 0 and examples compile the same
 *            source without referencing them.
 *
 * This header only exposes the capability flags; the counters themselves come
 * from b63 and are selected by name at B63_RUN_WITH time.
 */
#ifndef BENCHKIT_BK_CACHE_BRANCH_H_INCLUDED
#define BENCHKIT_BK_CACHE_BRANCH_H_INCLUDED

#if defined(__linux__)
#include "b63/counters/perf_events.h"
#define BENCHKIT_HAS_PMU 1
/* Comma-prefixed so examples can concatenate into one counter list literal.
 * Only the four events needed for the derived cache-hit and branch-
 * misprediction rates are on by default; add lpe:cycles / lpe:instructions
 * with -c when you need them (each extra event competes for a PMU slot). */
#define BENCHKIT_PMU_COUNTERS                                                  \
  ",lpe:cache-references,lpe:cache-misses,lpe:branches,lpe:branch-misses"
#else
#define BENCHKIT_HAS_PMU 0
#define BENCHKIT_PMU_COUNTERS ""
#endif

#endif /* BENCHKIT_BK_CACHE_BRANCH_H_INCLUDED */
