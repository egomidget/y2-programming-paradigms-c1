# Hello World
## Start environment 
```
docker compose run --rm dev
```
Current version `Ubuntu22-.04`

## Build

```
make all      # builds liballocator.so and testharness
make test     # runs the full additional-files/tests/*.test suite
make analysis # builds and runs the analysis tools (see below)
make clean    # removes all build artefacts, including analysis tools
```

## Analysis tools

Standalone programs in `tools/analysis/`, each linking directly against
`liballocator.so` and measuring something through the public `mm_*`
interface only (no access to allocator-internal structs) — run them all
with `make analysis` from the repo root, or `cd tools/analysis && make
run`. Output is plain numbers; no files are written.

### `overhead_vs_size`
Allocates pairs of equal-sized blocks across a spread of request sizes
(1 byte up to 4096 bytes) and measures the true block size from the
pointer delta between them, to show metadata overhead as a percentage
of the payload.
**Expected output:** a table of `requested | block_size | overhead |
overhead%`, with overhead% starting very high for tiny requests (around
3900% at 1 byte — the fixed 40-byte minimum block dominates) and
dropping below 2% by 4096 bytes, as the fixed header/footer/alignment
cost gets amortised over a larger payload.

### `free_list_metadata_cost`
Confirms the live minimum block size by probing `mm_malloc(1)`, then
prints a before/after comparison against the earlier pointer-based
free-list design (16-byte `next`/`prev` pointers) versus the current
offset-based design (8-byte `next`/`prev` offsets).
**Expected output:** confirms a 40-byte minimum block (previously 80),
and reports that a fixed 4096-byte heap now fits **100% more**
minimum-sized allocations (102 vs 51).

### `fault_detection_stats`
Runs 200 trials each of five fault scenarios (no fault, header-only,
footer-only, header+footer, payload) by flipping bits at known offsets
and attempting `mm_read` afterwards, tallying outcomes into
rejected / auto-recovered / silently-corrupted.
**Expected output:** a table showing header-only, header+footer, and
payload corruption are always rejected (200/200); footer-only
corruption always self-heals and still returns correct data
(200/200 recovered); and the **silently-corrupted column is 0 in every
row** — the core invariant the whole fault-handling design exists to
guarantee.

### `realloc_vs_fragmentation`
Part 1: allocates 20 blocks, frees every other one, then grows the
remaining ones via `mm_realloc` to measure how often growth happens
in-place (absorbing a freed neighbour) versus requiring a relocate
(malloc+copy+free).
Part 2: allocates one large block, measures the largest single
allocation obtainable before and after shrinking it via `mm_realloc`,
to quantify how much freed capacity the shrink's split recovers.
**Expected output:** all 10 eligible grows resolve in-place (0
relocations), and shrinking a 2000-byte allocation down to 100 bytes
recovers roughly 1880 of the ~1900 bytes freed.

### `coalescing_triggers`
Allocates 10 equal-sized adjacent blocks, frees the first half back in
three different orders (ascending, descending, alternating), and
measures the largest single allocation obtainable with the other half
still live — isolating free *order* as the only variable.
**Expected output:** ascending and descending free orders fully
coalesce their freed blocks into one large span (~1168 bytes);
alternating free order recovers only a single block's worth (~208
bytes) — **over 5x worse**, despite freeing the identical total number
of bytes in all three cases.
