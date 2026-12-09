# References
[^kerrisk]: Kerrisk, M. (2010). *The Linux Programming Interface: A Linux and UNIX System Programming Handbook*. San Francisco: No Starch Press. Ch. 7, "Memory Allocation", pp. 139–152.
[^kr]: Kernighan, B. W. and Ritchie, D. M. (1988). *The C Programming Language*, 2nd edn. Englewood Cliffs, NJ: Prentice Hall. Section 8.7, "Example: A Storage Allocator", pp. 185–189.
[^csapp]: Bryant, R. E. and O'Hallaron, D. R. (2016). *Computer Systems: A Programmer's Perspective*, 3rd edn. Boston: Pearson. Section 9.9, "Dynamic Memory Allocation", pp. [your copy].
[^ostep]: Arpaci-Dusseau, R. H. and Arpaci-Dusseau, A. C. (2023). *Operating Systems: Three Easy Pieces*, version 1.10. Arpaci-Dusseau Books. Ch. 17, "Free-Space Management", pp. 181–[end page].
[^crc32]: Cyclic redundancy check, Wikipedia, https://en.wikipedia.org/wiki/Cyclic_redundancy_check?googsrc=ai-uk
[^hexspeak]: Hex Speak, Wikipedia https://en.wikipedia.org/wiki/Hexspeak

| Fault type                 | Meaning                                                     |
|----------------------------|-------------------------------------------------------------|
| BLOCK_FAULT_TRUSTED        | Header passed checksum, footer passed checksum, sizes match |
| BLOCK_FAULT_FOOTER_DAMAGED | Header passed, footer failed, error correction candidate    |
| BLOCK_FAULT_UNRECOVERABLE  | Header failed, footer passed                                |
| BLOCK_FAULT_SIZE_MISMATCH  | Header passed, footer passed, but sizes mismatched          |
| BLOCK_FAULT_BOTH_INVALID   | Header failed, footer failed                                |
| BLOCK_FAULT_BAD_PAYLOAD    | Header passed, footer passed, payload failed                |
{@tbl:faults|Fault types and their descriptions}
