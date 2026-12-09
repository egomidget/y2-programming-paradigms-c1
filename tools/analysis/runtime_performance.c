/* Runtime performance, measured purely through the public mm_*
 * interface with wall-clock timing (clock_gettime, CLOCK_MONOTONIC).
 *
 * Three things measured -- note (1) and (3) exist BECAUSE an earlier
 * version of this file accidentally conflated them: mm_malloc/mm_free
 * cost is NOT just a function of the requested size, it also pays an
 * O(resulting-free-block-size) cost every time a free block is
 * created (paint_free_region repaints the whole thing). A benchmark
 * run on a mostly-empty heap measures mostly THAT repaint cost, not
 * the operation itself -- so the two are deliberately separated:
 *
 * (1) mm_malloc/mm_free cost on a TIGHT heap, where the resulting free
 *     block after each free() stays small and roughly constant size --
 *     isolates the actual per-operation cost.
 * (2) mm_write/mm_read throughput across a spread of payload sizes --
 *     the CRC-32 checksum is recomputed over the full payload on every
 *     access (read AND write both re-validate via classify_block), so
 *     this should scale roughly linearly with size.
 * (3) Free-region repaint cost vs. the size of the free block being
 *     created -- the O(free_region_size) cost (1) warns about, shown
 *     directly and honestly as its own number.
 *
 * (A fourth benchmark attempting to isolate mm_malloc's first-fit
 * search-time growth vs. free-list length was dropped: freeing the
 * probe target let it re-coalesce with the leftover free region
 * before timing started, confounding both cases with repaint cost
 * instead of measuring search depth. Not included rather than
 * reported unreliably.)
 */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include "allocator.h"

static uint8_t big_heap[1 << 20]; /* 1 MiB, used only where a large heap is the point */
static uint8_t scratch[1 << 16];  /* WRITE source / READ destination, never measured */

static void reinit(uint8_t *heap, size_t size) {
    static const uint8_t pat[5] = {0xA5, 0x5A, 0xC3, 0x3C, 0x96};
    for (size_t i = 0; i < size; i++) heap[i] = pat[i % 5];
    mm_init(heap, size);
}

static double now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

/* (1) Tight heap: sized for only a handful of blocks of the tested
 * size, so the free block created by each mm_free stays small and
 * constant -- isolating per-operation cost from repaint-size cost. */
static void bench_malloc_free_tight(size_t payload_size, int iterations) {
    uint8_t tight_heap[4096];
    reinit(tight_heap, sizeof(tight_heap));

    double start = now_ns();
    for (int i = 0; i < iterations; i++) {
        void *p = mm_malloc(payload_size);
        mm_free(p);
    }
    double elapsed = now_ns() - start;
    printf("%10zu  %10d  %12.1f  %10.0f\n",
           payload_size, iterations, elapsed / iterations, 1e9 * iterations / elapsed);
}

static void bench_write_read(size_t payload_size, int iterations) {
    uint8_t tight_heap[1 << 15];
    reinit(tight_heap, sizeof(tight_heap));
    void *p = mm_malloc(payload_size);

    double start = now_ns();
    for (int i = 0; i < iterations; i++) {
        mm_write(p, 0, scratch, payload_size);
    }
    double write_elapsed = now_ns() - start;

    start = now_ns();
    for (int i = 0; i < iterations; i++) {
        mm_read(p, 0, scratch, payload_size);
    }
    double read_elapsed = now_ns() - start;

    double write_mbps = (double)payload_size * iterations / (write_elapsed / 1e9) / (1024 * 1024);
    double read_mbps  = (double)payload_size * iterations / (read_elapsed  / 1e9) / (1024 * 1024);

    printf("%10zu  %12.1f  %10.1f  %12.1f  %10.1f\n",
           payload_size,
           write_elapsed / iterations, write_mbps,
           read_elapsed / iterations, read_mbps);

    mm_free(p);
}

/* (3) Repaint cost vs. the size of the free block being created --
 * shown directly: free progressively larger single allocations and
 * time just that one mm_free call each time. */
static void bench_repaint_cost(void) {
    printf("-- mm_free cost vs size of the free block it creates --\n");
    size_t sizes[] = {1024, 8192, 65536, 262144, 1 << 20};
    uint8_t *heap_ptr = big_heap;
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        size_t hs = sizes[i] <= sizeof(big_heap) ? sizes[i] : sizeof(big_heap);
        reinit(heap_ptr, hs);
        void *p = mm_malloc(16); /* tiny live allocation to leave the rest as one big free block */
        void *q = mm_malloc(hs - 256 < 16 ? 16 : hs - 256); /* consume most of the rest */
        if (!q) { mm_free(p); continue; }
        double start = now_ns();
        mm_free(q); /* this is the free block creation being timed */
        double elapsed = now_ns() - start;
        printf("%10zu  %12.1f ns\n", hs, elapsed);
        mm_free(p);
    }
}

int main(void) {
    printf("-- mm_malloc + mm_free round-trip, tight heap (isolates per-op cost) --\n");
    printf("%10s  %10s  %12s  %10s\n", "size", "iters", "ns/op", "ops/sec");
    size_t sizes[] = {16, 64, 256, 1024};
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        bench_malloc_free_tight(sizes[i], 2000);
    }

    printf("\n-- mm_write / mm_read throughput vs payload size --\n");
    printf("%10s  %12s  %10s  %12s  %10s\n",
           "size", "write ns/op", "MB/s", "read ns/op", "MB/s");
    size_t io_sizes[] = {16, 64, 256, 1024, 4096, 16384};
    for (size_t i = 0; i < sizeof(io_sizes) / sizeof(io_sizes[0]); i++) {
        bench_write_read(io_sizes[i], 500);
    }

    printf("\n");
    bench_repaint_cost();

    return 0;
}
