/* mm_realloc vs. fragmentation: two things measured, purely through
 * the public mm_* interface.
 *
 * (1) Grow: how often does realloc extend in place (absorbing a freed
 *     neighbour, zero copy) vs having to relocate (malloc+copy+free)?
 *     Detected simply by comparing the returned pointer to the
 *     original -- same pointer means in-place.
 *
 * (2) Shrink: the split-vs-pad tradeoff. After shrinking many
 *     allocations, how much of the heap's freed capacity is actually
 *     recoverable by a fresh allocation, measured via the brief's own
 *     suggested technique: probe the largest single allocation that
 *     still succeeds (binary search over mm_malloc).
 */
#include <stdio.h>
#include <stdint.h>
#include "allocator.h"

static uint8_t heap[1 << 16];

static void reinit(void) {
    static const uint8_t pat[5] = {0xA5, 0x5A, 0xC3, 0x3C, 0x96};
    for (size_t i = 0; i < sizeof(heap); i++) heap[i] = pat[i % 5];
    mm_init(heap, sizeof(heap));
}

/* Largest single allocation currently obtainable -- a black-box proxy
 * for "how much contiguous free capacity is actually usable", exactly
 * as the brief's own testing guidance suggests. Frees whatever it
 * allocates along the way so it doesn't disturb the heap state. */
static size_t largest_obtainable(void) {
    size_t lo = 0, hi = sizeof(heap);
    while (lo < hi) {
        size_t mid = lo + (hi - lo + 1) / 2;
        void *p = mm_malloc(mid);
        if (p) {
            mm_free(p);
            lo = mid;
        } else {
            hi = mid - 1;
        }
    }
    return lo;
}

int main(void) {
    reinit();

    printf("-- Grow: in-place vs relocated --\n");
    const int N = 20;
    void *blocks[20];
    int in_place = 0, relocated = 0;
    for (int i = 0; i < N; i++) blocks[i] = mm_malloc(32);
    /* free every other block, so each survivor has a freed neighbour
     * to potentially absorb when grown */
    for (int i = 1; i < N; i += 2) mm_free(blocks[i]);
    for (int i = 0; i < N; i += 2) {
        void *grown = mm_realloc(blocks[i], 96);
        if (grown == blocks[i]) in_place++; else relocated++;
        blocks[i] = grown;
    }
    printf("in-place grows: %d, relocated grows: %d (out of %d)\n", in_place, relocated / 1, N / 2);

    reinit();

    printf("\n-- Shrink: split-vs-pad effect on recoverable capacity --\n");
    void *p = mm_malloc(2000);
    mm_write(p, 0, p, 0); /* no-op, just documents p is live */
    size_t before_shrink = largest_obtainable();
    void *shrunk = mm_realloc(p, 100); /* releases ~1900 bytes back, if split */
    (void)shrunk;
    size_t after_shrink = largest_obtainable();
    printf("largest obtainable BEFORE shrink (heap mostly consumed by the 2000B alloc): %zu\n",
           before_shrink);
    printf("largest obtainable AFTER shrinking that alloc to 100B:                      %zu\n",
           after_shrink);
    printf("recovered by the shrink's split: %zu bytes\n",
           after_shrink > before_shrink ? after_shrink - before_shrink : 0);

    return 0;
}
