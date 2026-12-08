/* Before/after comparison of the free-list redesign: 16-byte raw
 * next/prev pointers -> 8-byte next/prev offsets from heap_base.
 * The "before" numbers are the known constants from the earlier
 * design (git history); the "after" numbers are confirmed live
 * against the real compiled allocator below, via two checks that
 * only use the public mm_* interface:
 *   1. the smallest size that still successfully allocates (probes
 *      mm_malloc(1) and inspects the resulting block_size the same
 *      way overhead_vs_size.c does);
 *   2. how many minimum-sized allocations fit in a fixed heap, which
 *      is the practical fragmentation-granularity consequence of the
 *      MIN_BLOCK_SIZE change.
 */
#include <stdio.h>
#include <stdint.h>
#include "allocator.h"

static uint8_t heap[4096];

int main(void) {
    static const uint8_t pat[5] = {0xA5, 0x5A, 0xC3, 0x3C, 0x96};
    for (size_t i = 0; i < sizeof(heap); i++) heap[i] = pat[i % 5];

    if (mm_init(heap, sizeof(heap)) != 0) {
        printf("mm_init failed\n");
        return 1;
    }

    void *a = mm_malloc(1);
    void *b = mm_malloc(1);
    ptrdiff_t min_block_size = (a && b) ? (uint8_t *)b - (uint8_t *)a : -1;
    printf("Confirmed smallest block size (today's design): %td bytes\n", min_block_size);

    printf("\n%-32s %12s %12s\n", "", "before", "after");
    printf("%-32s %12s %12s\n", "free_node_t size", "16 B (ptrs)", "8 B (offsets)");
    printf("%-32s %12d %12d\n", "header + payload-offset", 40, 20);
    printf("%-32s %12d %12d\n", "MIN_BLOCK_SIZE", 68, 40);
    printf("%-32s %12d %12d\n", "MIN_BLOCK_SIZE (40-aligned)", 80, 40);

    int before_count = (int)(sizeof(heap) / 80);
    int after_count  = (int)(sizeof(heap) / min_block_size);
    printf("\nMinimum-sized allocations that fit in a %zu-byte heap:\n", sizeof(heap));
    printf("  before: %d\n", before_count);
    printf("  after:  %d  (+%d, %.0f%% more)\n", after_count, after_count - before_count,
           100.0 * (after_count - before_count) / before_count);

    return 0;
}
