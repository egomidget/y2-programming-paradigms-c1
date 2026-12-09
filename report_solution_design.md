**Structure** The heap begins with a superblock storing its magic marker, and three copies of the 5 byte repeating pattern (for fault protection), followed by contiguous blocks, each with a header, payload and footer [@fig:allocator-design].
**Allocation strategy** Free blocks produce explicit doubly linked list, so mm_alloc searches only free blocks, using a first fit approach. A chosen block is split if the remainder is at least min_block_size; otherwise it is allocated whole with padding, so no unusable fragment is created. mm_free coalesces with free neighbours immediately; boundary tags let it find the previous block through its footer without scanning.
**Metadata** size_status packs the block size and one of four statuses (FREE, USED, DAMAGED, QUARANTINED) into 4 bytes (highest bits with shifting). Headers, footers and quarantine markers carry distinct magic numbers so they can be identified quickly when walking the heap; the magics identify, the checksums validate.
**Integrity** Each block carries three CRC-32 checksums: header, footer, and payload (stored in the header). CRC-32 costs 4 bytes and detects all burst errors. Checking the header and footer together classifies each block [@tbl:faults]. A failed header is unrecoverable as the data stored cannot be guaranteed to be the same than when at write unless matched. Corrupted regions are quarantined: BAD header and footer markers bound them and they never return to the free pool, trading some fragmentation for never reusing damaged memory.

| Fault type                 | Meaning                                                     |
|----------------------------|-------------------------------------------------------------|
| BLOCK_FAULT_TRUSTED        | Header passed checksum, footer passed checksum, sizes match |
| BLOCK_FAULT_FOOTER_DAMAGED | Header passed, footer failed, error correction candidate    |
| BLOCK_FAULT_UNRECOVERABLE  | Header failed, footer passed                                |
| BLOCK_FAULT_SIZE_MISMATCH  | Header passed, footer passed, but sizes mismatched          |
| BLOCK_FAULT_BOTH_INVALID   | Header failed, footer failed                                |
| BLOCK_FAULT_BAD_PAYLOAD    | Header passed, footer passed, payload failed                |
{@tbl:faults|Fault types and their descriptions}

![Allocator design](allocator-block-design.jpeg)
{@fig:allocator-design|Heap on init with superblock, head with used and free blocks, heap with used, free, quarantined and separated free blocks, types of block sections}