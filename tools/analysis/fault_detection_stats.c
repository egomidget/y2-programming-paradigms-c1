/* Injects controlled single-bit corruption at known locations (header,
 * footer, payload, header+footer together) across many trials and
 * tallies the outcome of a subsequent mm_read into three buckets:
 *   - rejected:        mm_read correctly returned 0
 *   - auto_recovered:  mm_read succeeded AND the data still matches
 *                      what was originally written (footer-only damage
 *                      is designed to self-heal transparently)
 *   - SILENT_CORRUPTION: mm_read succeeded but returned WRONG data --
 *                      this must always be zero. It is the one
 *                      invariant the whole fault-handling design
 *                      exists to prevent.
 *
 * Byte offsets are derived the same way overhead_vs_size.c derives
 * block_size: by allocating two adjacent blocks and measuring the
 * pointer delta, then applying the known header/footer layout
 * formula (PAYLOAD_OFFSET=20, footer at block_size-32). This uses
 * only the public mm_* interface plus ordinary pointer arithmetic on
 * our own process memory -- no access to allocator-internal structs.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "allocator.h"

static uint8_t heap[1 << 16];

enum outcome { REJECTED, AUTO_RECOVERED, SILENT_CORRUPTION };

static enum outcome run_trial(size_t requested, int corrupt_header, int corrupt_footer,
                               int corrupt_payload_offset /* -1 = none */) {
    void *a = mm_malloc(requested);
    void *b = mm_malloc(requested); /* keeps 'a' from being the last block, matches block_size formula */
    if (!a || !b) { return SILENT_CORRUPTION; /* shouldn't happen; flag loudly if it does */ }

    uint8_t *payload = a;
    uint8_t original[256];
    for (size_t i = 0; i < requested; i++) original[i] = (uint8_t)(i * 7 + 3);
    mm_write(a, 0, original, requested);

    ptrdiff_t block_size = (uint8_t *)b - (uint8_t *)a;

    if (corrupt_header) {
        payload[-20] ^= 0x01; /* first byte of header magic */
    }
    if (corrupt_footer) {
        payload[block_size - 32] ^= 0x01; /* first byte of footer magic */
    }
    if (corrupt_payload_offset >= 0) {
        payload[corrupt_payload_offset] ^= 0x01;
    }

    uint8_t readback[256];
    size_t got = mm_read(a, 0, readback, requested);

    enum outcome result;
    if (got == 0) {
        result = REJECTED;
    } else if (memcmp(readback, original, requested) == 0) {
        result = AUTO_RECOVERED;
    } else {
        result = SILENT_CORRUPTION;
    }

    /* Clean up for the next trial -- re-init to guarantee total
     * isolation between trials regardless of quarantine state left
     * behind. */
    static const uint8_t pat[5] = {0xA5, 0x5A, 0xC3, 0x3C, 0x96};
    for (size_t i = 0; i < sizeof(heap); i++) heap[i] = pat[i % 5];
    mm_init(heap, sizeof(heap));

    return result;
}

static void report(const char *label, int corrupt_header, int corrupt_footer, int payload_off, int trials) {
    int rejected = 0, recovered = 0, silent = 0;
    for (int i = 0; i < trials; i++) {
        /* vary the exact byte within the region a little across
         * trials to avoid relying on one lucky/unlucky bit pattern */
        int po = payload_off >= 0 ? payload_off + (i % 4) : -1;
        switch (run_trial(16 + (size_t)(i % 32), corrupt_header, corrupt_footer, po)) {
            case REJECTED:          rejected++; break;
            case AUTO_RECOVERED:    recovered++; break;
            case SILENT_CORRUPTION: silent++; break;
        }
    }
    printf("%-28s %7d %10d %10d %10d\n", label, trials, rejected, recovered, silent);
}

int main(void) {
    static const uint8_t pat[5] = {0xA5, 0x5A, 0xC3, 0x3C, 0x96};
    for (size_t i = 0; i < sizeof(heap); i++) heap[i] = pat[i % 5];
    mm_init(heap, sizeof(heap));

    printf("%-28s %7s %10s %10s %10s\n", "fault type", "trials", "rejected", "recovered", "SILENT(bad)");
    const int N = 200;
    report("none (control)",          0, 0, -1, N);
    report("header only",             1, 0, -1, N);
    report("footer only",             0, 1, -1, N);
    report("header + footer",         1, 1, -1, N);
    report("payload (within written)",0, 0,  2, N);

    return 0;
}
