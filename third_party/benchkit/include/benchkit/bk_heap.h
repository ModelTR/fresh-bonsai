/*
 * bk_heap.h - heap allocation volume and count counters.
 *
 * Implementation: link-time wrapping of malloc/calloc/realloc (GNU ld / lld
 * "--wrap"). Business code is untouched: no macros, no #define malloc, no
 * allocator replacement.
 *
 * Counters are monotonic (cumulative), which is what b63 requires: it reads a
 * counter before and after each epoch and uses the difference.
 *
 *   heap_bytes : total bytes requested through wrapped allocators
 *   heap_calls : number of wrapped allocation calls
 *
 * Requires linking src/bk_heap.c and passing:
 *   -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free
 *
 * MSVC is not supported for this group (no --wrap); build without
 * BENCHKIT_HEAP there.
 */
#ifndef BENCHKIT_BK_HEAP_H_INCLUDED
#define BENCHKIT_BK_HEAP_H_INCLUDED

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

unsigned long long bk_heap_alloc_bytes(void);
unsigned long long bk_heap_alloc_calls(void);
void bk_heap_reset(void);

#ifdef __cplusplus
}
#endif

B63_COUNTER(heap_bytes) { return (int64_t)bk_heap_alloc_bytes(); }
B63_COUNTER(heap_calls) { return (int64_t)bk_heap_alloc_calls(); }

#endif /* BENCHKIT_BK_HEAP_H_INCLUDED */
