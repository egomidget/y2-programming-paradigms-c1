/* Classic coalescing demonstration: allocate N equal-sized adjacent
 * blocks, free them back in different orders, and measure the
 * largest single allocation obtainable afterward (same black-box
 * probe technique as realloc_vs_fragmentation.c). Ascending/
 * descending frees should fully recover one large contiguous block;
 * alternating frees should NOT recover anything larger than a single
 * block's worth, because no freed block ever has a freed neighbour to
 * merge with until the very last one is freed too.
 */
#include <stdio.h>
#include <stdint.h>
#include "allocator.h"

static uint8_t heap[1 << 16];
static size_t  active_heap_size = sizeof(heap);
#define N 10
#define BLOCK_PAYLOAD 200

static void reinit(void) {
    static const uint8_t pat[5] = {0xA5, 0x5A, 0xC3, 0x3C, 0x96};
    for (size_t i = 0; i < sizeof(heap); i++) heap[i] = pat[i % 5];
    mm_init(heap, active_heap_size);
}

/* Discovers the real block_size and reserved-region offset purely via
 * the public interface (two allocations + a pointer delta, and the
 * first payload pointer's distance from heap_base), then shrinks
 * active_heap_size to EXACTLY fit N blocks with zero leftover free
 * space -- otherwise a large leftover free region elsewhere in the
 * heap would dominate largest_obtainable() and mask the fragmentation
 * we're actually trying to measure within the N test blocks. */
static void discover_tight_heap_size(void) {
    active_heap_size = sizeof(heap);
    reinit();
    void *p0 = mm_malloc(BLOCK_PAYLOAD);
    void *p1 = mm_malloc(BLOCK_PAYLOAD);
    size_t reserved_plus_header = (size_t)((uint8_t *)p0 - heap);
    size_t block_size = (size_t)((uint8_t *)p1 - (uint8_t *)p0);
    active_heap_size = reserved_plus_header - 20 /* back out to reserved-only */
                        + N * block_size;
    printf("(discovered: block_size=%zu, tight heap_size=%zu for N=%d blocks)\n\n",
           block_size, active_heap_size, N);
}

static size_t largest_obtainable(void) {
    size_t lo = 0, hi = active_heap_size;
    while (lo < hi) {
        size_t mid = lo + (hi - lo + 1) / 2;
        void *p = mm_malloc(mid);
        if (p) { mm_free(p); lo = mid; } else { hi = mid - 1; }
    }
    return lo;
}

/* Measures the INTERMEDIATE state -- after freeing only the first
 * half of free_order, with the other half still live -- since eager
 * immediate coalescing means every pattern fully recovers to the same
 * final state once ALL blocks are freed; the actual fragmentation
 * difference only shows up partway through. */
static size_t run_pattern(const char *label, const int *free_order) {
    reinit();
    void *blocks[N];
    for (int i = 0; i < N; i++) blocks[i] = mm_malloc(BLOCK_PAYLOAD);
    for (int i = 0; i < N / 2; i++) mm_free(blocks[free_order[i]]);
    size_t largest = largest_obtainable();
    printf("%-14s  largest single allocation obtainable (half freed, half still live): %zu bytes\n",
           label, largest);
    return largest;
}

int main(void) {
    int ascending[N], descending[N], alternating[N];
    for (int i = 0; i < N; i++) ascending[i] = i;
    for (int i = 0; i < N; i++) descending[i] = N - 1 - i;
    /* free every even index first, then every odd index -- worst case
     * for coalescing: every free (except the very last couple) has no
     * freed neighbour yet */
    int k = 0;
    for (int i = 0; i < N; i += 2) alternating[k++] = i;
    for (int i = 1; i < N; i += 2) alternating[k++] = i;

    printf("N=%d blocks of %d-byte payload each\n", N, BLOCK_PAYLOAD);
    discover_tight_heap_size();
    size_t asc  = run_pattern("ascending",   ascending);
    size_t desc = run_pattern("descending",  descending);
    size_t alt  = run_pattern("alternating", alternating);

    printf("\nascending/descending fully coalesce back into one span: %s\n",
           (asc == desc) ? "yes (equal)" : "NO -- investigate");
    printf("alternating recovers less than ascending/descending: %s (%zu < %zu)\n",
           (alt < asc) ? "yes" : "NO -- investigate", alt, asc);

    return 0;
}
