/*
 * bk_heap.c - link-time allocator wrapping for heap counters.
 *
 * Build with:
 *   -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free
 *
 * The linker redirects every call to malloc/calloc/realloc/free in the final
 * binary to __wrap_*, which forwards to __real_*. No source changes needed in
 * the code under test.
 *
 * Counters are cumulative and monotonic, matching b63's "read twice, use the
 * difference" semantics.
 */
#include <stddef.h>

/* Provided by the linker for each --wrap=NAME. */
void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_realloc(void *ptr, size_t size);
void __real_free(void *ptr);

static unsigned long long g_alloc_bytes;
static unsigned long long g_alloc_calls;

void *__wrap_malloc(size_t size) {
  g_alloc_bytes += (unsigned long long)size;
  g_alloc_calls++;
  return __real_malloc(size);
}

void *__wrap_calloc(size_t count, size_t size) {
  g_alloc_bytes += (unsigned long long)count * (unsigned long long)size;
  g_alloc_calls++;
  return __real_calloc(count, size);
}

void *__wrap_realloc(void *ptr, size_t size) {
  /* realloc is counted as a fresh allocation: over-counts when the block can
   * be resized in place, but keeps the counter monotonic and comparable. */
  g_alloc_bytes += (unsigned long long)size;
  g_alloc_calls++;
  return __real_realloc(ptr, size);
}

void __wrap_free(void *ptr) { __real_free(ptr); }

unsigned long long bk_heap_alloc_bytes(void) { return g_alloc_bytes; }

unsigned long long bk_heap_alloc_calls(void) { return g_alloc_calls; }

void bk_heap_reset(void) {
  g_alloc_bytes = 0;
  g_alloc_calls = 0;
}
