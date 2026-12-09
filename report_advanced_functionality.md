# Advanced Functionality
## In-place realloc
A naive realloc mallocs, copies and frees, costing a full copy and leaving a hole. Mine grows in place by absorbing a free neighbour, and shrinks in place by splitting off the tail as a free block and coalescing it.

### Grow
| Outcome        | Count (of 10) |
|----------------|--------------:|
| Grown in place |            10 |
| Relocated      |             0 |

### Shrink (2,000 B → 100 B)
| Measurement                          |  Bytes |
|--------------------------------------|-------:|
| Largest allocation before the shrink | 63,408 |
| Largest allocation after the shrink  | 65,288 |
| Recovered by the split               |  1,880 |

**Analysis.** All ten grows were in place: no copying. The shrink recovered exactly 1,880 B, the full 2,040 → 160 B block difference rather than 1,880 − 32, so the tail merged with its free neighbour instead of becoming an isolated fragment.

## Free-space pattern and coalescing gate
CRC-32 covers each block's 20 B header, 12 B footer and exact requested payload, but a free block's spare capacity has nothing to checksum against, so a stray write or use-after-free there would go unseen.
At initialisation, the fill pattern is detected by sampling three heap locations and majority-voting, rather than trusting one read, and recorded in the superblock. Free regions are painted with it, and `free_region_matches_pattern` checks every byte, so any single-byte change is caught.
The check gates coalescing: before merging the next block, it must pass `neighbour_is_mergeable_free` and the pattern check (Figure 2). A block with valid checksums but altered free space is quarantined instead of merged, catching tampering just before it would vanish inside a larger free block.
Cost is linear: freeing repaints the whole region (44 µs at 1 KB, 56.1 ms at 1 MB; [@tbl:runtime]). The vote runs only at initialisation and is not repeated.