# Plan so far:
- Use implicit for heap for proof of concept 
- Switch to explicit linked list after working and show speed increases for report advanced management 
- Free list over a buddy or segregated design because space and fragmentation control over speed.

Placement policy:
- Best or first fit need to be explored because search time trade off for fragmentation problems 

Coalescing:
- Both forward and backwards with foot and header tags to do reduncy.
Splitting:
- Exact size needed 

## Order of operations 
init - heap fixed size, superblock pattern done on all, something about checking the superblock pattern using the sample and vote method, and then store a truth in a couple copies for use later (rewriting freeed), first is one big free block.
alloc - looks through, scanning for headers using magic and/or footers for potential starts of free spaces, splitting with the 40 bytes in mind, remeber header size + payload + footer needed, first fit algorithm, 
read - checks a magic, then checks its checksums header then payload check sum, and footer check sum, then actually digests the payload, bounds check need to happen here
write - checks a magic, then its check sum, then ammends payload, then redoes checksums, bounds check need to happen  
free - finds and checks magic, then its check sums, knwos the size and can call a write with the superblock pattern, but change status to free, coalescing for neigbours to reduce fragging 

all errors detailed below.


## Faults:
Three check sum: header, footer, payload. 
Header has size, requested size, status, payload checksum
Foot has size status
Payload has game data 

Header is valid, then look to footer from size and if valid whoop
Header is valid, footer not, error correction territory, because this is a redundancy thing
Header invalid and foot valid, lost data unrecoverable, so need to quarantine, from last valid footer to our valid footer
Header valid, footer valid but not valid sizes, trust neither,
Bot invalid, look for the next valid header and then quarantine all between. 

Mention the chances of happening is slim but not impossible for a check sum to match 
Check sum method have to be dealt with at read, write, 
Quarantine method has to make a header with status quarantine to take out of the free pool. Also this naturally fragments the free memory pool permanently in some ways. 

### Overflow protection:
- Do not need a dedicated canary 
- Bound checking on write 
- Can add a canary like check for internal overflow with use of the superblck patterning if time 
- Footer acts as a large overflow canary too. Essentially a dedicated on with be redundant. 

### Magics 
| type       | code     | desc |
|------------|----------| ---- |
| superblock | CAFEBABE |
| header     | C0FFEE00 |
| footer     | DECAF000 |
| quarantine | BAAAAAAD | quar-header, would have a footer also with 

### Status 
| type        | descrition                                            |
|-------------|-------------------------------------------------------|
| USED        |                                                       |
| FREE        |                                                       |
| DAMAGED     | error in payload, not freed, read and writes return 0 |
| QUARANTINED | freed but NOT placed back in the allocation pool      |

status is source of truth, magic is for hex dump clarity - system designed happiness

## struct layouts
header = 20 bytes (magic, size+status, req_size, payload_cs, header_cs) 4 bytes each
footer = 12 bytes (magicm size+status, footer_cs) 4 bytes each 
superblock = 19 bytes or 20 ( magic, pattern1, pattern2, pattern3)4, 5,5,5 and either free bytes or 1 bytes for padding 
quarantine_header = 12 bytes (magic, size+status, header_cs)

### how to merge status and size 
bit:    31 30 | 29 28 27 ......................... 1  0
        [status][................ size ................]
         2 bits          30 bits


oncrete worked example — packing size=100, status=FREE(1):

size = 100        = 00000000 00000000 00000000 01100100   (32 bits, but only bottom 30 matter)
status = 1 (FREE) = 01   (just 2 bits)

status shifted left 30 places (status << 30):
  01 00000000 00000000 00000000 00000000

size, unchanged (it's already small, uses none of the top 2 bits):
  00 00000000 00000000 00000000 01100100

OR the two together (merge, since they don't overlap):
  01 00000000 00000000 00000000 01100100   <- this is the packed uint32_t

Unpacking size back out — mask off the top 2 bits, keep the bottom 30:
packed  = 01 00000000 00000000 00000000 01100100
mask    = 00 11111111 11111111 11111111 11111111   (SIZE_MASK — 30 ones)
AND  -->   00 00000000 00000000 00000000 01100100  = 100   ✓

Unpacking status back out — shift right 30, so the top 2 bits fall into positions 0-1 and everything else drops off the bottom:
packed       = 01 00000000 00000000 00000000 01100100
>> 30 -->                                           01  = 1 = FREE

## check sum algorithm 
XOR