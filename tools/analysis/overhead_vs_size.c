/* How much space does an allocation actually consume versus what was
 * requested, across a spread of sizes? Measured purely through the
 * public mm_* interface: allocate two adjacent blocks of the same
 * size, the pointer delta between them IS that block's true total
 * size (header + payload + footer, rounded to ALIGNMENT). No access
 * to allocator internals. */
#include <stdio.h>
#include <stdint.h>
#include "allocator.h"

static uint8_t heap[1 << 20]; /* 1 MiB, plenty of headroom for every size tested */

static void measure(size_t requested) {
    void *a = mm_malloc(requested);
    void *b = mm_malloc(requested);
    if (!a || !b) {
        printf("%10zu  (allocation failed)\n", requested);
        return;
    }
    ptrdiff_t block_size = (uint8_t *)b - (uint8_t *)a;
    double overhead = (double)block_size - (double)requested;
    double overhead_pct = 100.0 * overhead / (double)requested;
    printf("%10zu  %12td  %10.0f  %9.2f%%\n", requested, block_size, overhead, overhead_pct);
    mm_free(a);
    mm_free(b);
}

int main(void) {
    static const uint8_t pat[5] = {0xA5, 0x5A, 0xC3, 0x3C, 0x96};
    for (size_t i = 0; i < sizeof(heap); i++) heap[i] = pat[i % 5];

    if (mm_init(heap, sizeof(heap)) != 0) {
        printf("mm_init failed\n");
        return 1;
    }

    printf("%10s  %12s  %10s  %9s\n", "requested", "block_size", "overhead", "overhead%");
    size_t sizes[] = {1, 8, 16, 20, 32, 50, 64, 100, 128, 256, 500, 1000, 4096};
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        measure(sizes[i]);
    }
    return 0;
}
