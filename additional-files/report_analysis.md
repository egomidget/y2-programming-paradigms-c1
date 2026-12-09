**Fault detection.** [@tbl:faults] No fault went undetected. Footer damage was always rebuilt from the header; header damage was always rejected, as the footer holds too little to rebuild it. CRC-32 detects all bursts up to 32 bits; random corruption escapes roughly 1 in 4.3 billion times. CRC is not cryptographic, so forgery is out of scope.

**Overhead.** [@tbl:overhead] Each block pays 32 B of metadata plus up to 39 B of rounding padding, so small requests suffer: 16 B uses an 80 B block (400%). Overhead falls to 25% at 128 B and under 5% from 1 KB.

**Coalescing.** [@tbl:coalescing-triggers] Ascending and descending frees give identical results, so coalescing works in both directions: five freed blocks merge into one span. Freeing alternate blocks leaves the same 1,200B free, but live neighbours prevent merging, so the largest allocation falls 82%, to 208 B.

**Pointers to offsets.** [@tbl:pointersvoffset] Storing 4B offsets instead of 8B pointers halved the free-list node, halving the minimum block (80 to 40B) and doubling minimum-size allocations per 4KB. Cost: a 4GiB heap cap and a base-address add per list step.

**Runtime.** [@tbl:runtime] Cost grows with the bytes touched: a 64x larger payload makes alloc/free 4.6x slower, and freeing a 1MB region costs about 1,275x a 1KB one. Writes run at a third to half of read speed, as each write updates the CRC. Integrity is paid for in speed.

| Fault type               | Trials | Rejected | Recovered | Silent (bad) |
|--------------------------|-------:|---------:|----------:|-------------:|
| None (control)           |    200 |        0 |       200 |            0 |
| Header only              |    200 |      200 |         0 |            0 |
| Footer only              |    200 |        0 |       200 |            0 |
| Header + footer          |    200 |      200 |         0 |            0 |
| Payload (within written) |    200 |      200 |         0 |            0 |
{@tbl:fault-trail|Fault in block subsections and their rejection, recovery, and if their failed silently}

|                                     | Before (pointers) | After (offsets) |
|-------------------------------------|------------------:|----------------:|
| `free_node_t` size                  |              16 B |             8 B |
| Header + payload offset             |              40 B |            20 B |
| `MIN_BLOCK_SIZE`                    |              68 B |            40 B |
| `MIN_BLOCK_SIZE` (40-aligned)       |              80 B |            40 B |
| Minimum-size allocations in 4,096 B |                51 |     102 (+100%) |
{@tbl:pointersvoffset|This compares the old free-list node, which stored pointers, with the current one, which stores offsets. The measured smallest block today is 40 B, which matches the *after* column.}

| Requested | Block size | Overhead | Overhead % |
|----------:|-----------:|---------:|-----------:|
|         1 |         40 |       39 |  3,900.00% |
|         8 |         40 |       32 |    400.00% |
|        16 |         80 |       64 |    400.00% |
|        32 |         80 |       48 |    150.00% |
|        50 |        120 |       70 |    140.00% |
|        64 |        120 |       56 |     87.50% |
|       128 |        160 |       32 |     25.00% |
|       256 |        320 |       64 |     25.00% |
|     1,000 |      1,040 |       40 |      4.00% |
|     4,096 |      4,160 |       64 |      1.56% |
{@tbl:overhead|This compares the request growth to the overhead percentage, where the block size grows in multiples of 40, and the utilization of the block should decrease}

| Free order  | Blocks freed           | Freed blocks merge? | Largest allocation (B) |
|-------------|------------------------|---------------------|-----------------------:|
| Ascending   | 5 adjacent, low → high | Yes, one span       |                  1,168 |
| Descending  | 5 adjacent, high → low | Yes, one span       |                  1,168 |
| Alternating | Every other block      | No                  |                    208 |
{@tbl:coalescing-triggers|Largest obtainable allocation after freeing half of ten 240 B blocks, by free order}

| Metric                                   | Value              |
|-------------------------------------------|-------------------:|
| mm_malloc+mm_free (16 B payload, tight)   |      ~25.8 µs/op   |
| mm_malloc+mm_free (1024 B payload, tight) |     ~118.9 µs/op   |
| mm_write throughput                       |        ~9 MB/s     |
| mm_read throughput                        |      ~18-27 MB/s   |
| mm_free cost, 1 KB free region created    |         ~44 µs     |
| mm_free cost, 1 MB free region created    |       ~56.1 ms     |
{@tbl:runtime|Measured cost of core operations}