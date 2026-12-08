#include "allocator.h"

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define ALIGNMENT 40u

#define PAYLOAD_OFFSET sizeof(block_header_t)

static inline size_t align_up(size_t value, size_t alignment)
{
    return (value + alignment - 1u) / alignment * alignment;
}
#define MIN_BLOCK_SIZE (PAYLOAD_OFFSET + sizeof(free_node_t) + sizeof(block_footer_t))

#define SUPERBLOCK_RESERVED_SIZE (sizeof(block_superblock_t) + 1u)

// magics
#define MAGIC_SUPERBLOCK 0xCAFEBABEu
#define MAGIC_HEADER     0xC0FFEE00u
#define MAGIC_FOOTER     0xDECAF000u
#define MAGIC_QUARANTINE 0xBAAAAAADu

static uint8_t g_heap_pattern[5];

// status configs
#define STATUS_BITS  2u
#define STATUS_SHIFT (32u - STATUS_BITS)
#define SIZE_MASK    ((1u << STATUS_SHIFT) - 1u)

enum block_status {
    BLOCK_USED,
    BLOCK_FREE,
    BLOCK_DAMAGED,
    BLOCK_QUARANTINED
};

static inline uint32_t pack_size_status(uint32_t size, enum block_status status)
{
    uint32_t status_in_top_bits = (uint32_t)status << STATUS_SHIFT;
    uint32_t size_in_bottom_bits = size & SIZE_MASK;
    return status_in_top_bits | size_in_bottom_bits;
}

static inline uint32_t unpack_size(uint32_t size_status)
{
    return size_status & SIZE_MASK;
}

static inline enum block_status unpack_status(uint32_t size_status)
{
    return (enum block_status)(size_status >> STATUS_SHIFT);
}

// static structures of block chunksx
// no padding - exactly 19 bytes as designed
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t  pattern1[5];
    uint8_t  pattern2[5];
    uint8_t  pattern3[5];
} block_superblock_t;

typedef struct {
    uint32_t magic;
    uint32_t size_status;
    uint32_t requested_size;
    uint32_t payload_checksum;
    uint32_t header_checksum;
} block_header_t;

typedef struct {
    uint32_t magic;
    uint32_t size_status;
    uint32_t footer_checksum;
} block_footer_t;

typedef struct {
    uint32_t magic;
    uint32_t size_status;
    uint32_t header_checksum;
} block_quarantine_header_t;

typedef struct free_node {
    uint32_t next_offset;
    uint32_t prev_offset;
} free_node_t;

// allocator state
static uint8_t       *heap_base = NULL;
static size_t        heap_size = 0;
static uint8_t       *block_region_start = NULL; // block actually begins
static block_header_t *free_list_head = NULL; // head of the free list, by its HEADER

// checksum
// CRC-32
static uint32_t checksum_bytes(const void *data, size_t len)
{
    const uint8_t *bytes = data;
    // all 1's
    uint32_t crc = 0xFFFFFFFFu;

    for (size_t i = 0; i < len; i++) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; bit++) {
            if (crc & 1u) {
                // generator polynomial on shift
                crc = (crc >> 1) ^ 0xEDB88320u;
            } else {
                crc >>= 1;
            }
        }
    }

    // flip the bits
    return crc ^ 0xFFFFFFFFu;
}

// header and foot helpers
static block_header_t *header_at(void *block_start)
{
    return (block_header_t *)block_start;
}

static block_footer_t *footer_for(block_header_t *header)
{
    uint8_t *base = (uint8_t *)header;
    uint32_t block_size = unpack_size(header->size_status);
    // gets to the start of the footer
    return (block_footer_t *)(base + block_size - sizeof(block_footer_t));
}

static block_footer_t *footer_for_safe(block_header_t *header)
{
    uint32_t block_size = unpack_size(header->size_status);
    if (block_size < MIN_BLOCK_SIZE) {
        return NULL;
    }

    uint8_t *start = (uint8_t *)header;
    uint8_t *end = start + block_size;
    if (start < block_region_start || end > heap_base + heap_size) {
        return NULL;
    }

    return (block_footer_t *)(end - sizeof(block_footer_t));
}

// neighbouring helpers 
static block_footer_t *prev_footer_for(block_header_t *header)
{
    uint8_t *footer_start = (uint8_t *)header - sizeof(block_footer_t);
        // heap base
    if (footer_start < block_region_start) {
        return NULL;
    }
    return (block_footer_t *)footer_start;
}

static block_header_t *prev_header_from_footer(block_footer_t *prev_footer)
{
    uint32_t prev_size = unpack_size(prev_footer->size_status);
    if (prev_size < MIN_BLOCK_SIZE) {
        return NULL;
    }
    uint8_t *prev_start = (uint8_t *)prev_footer + sizeof(block_footer_t) - prev_size;
    if (prev_start < block_region_start) {
        return NULL;
    }
    return header_at(prev_start);
}

static block_header_t *next_header_for(block_header_t *header)
{
    uint32_t block_size = unpack_size(header->size_status);
    uint8_t *next_start = (uint8_t *)header + block_size;
    if (next_start >= heap_base + heap_size) {
        return NULL;   /* this block reaches (or would overrun) the heap end */
    }
    return header_at(next_start);
}

// doubly linked list head insertion.
static free_node_t *free_node_for(block_header_t *header)
{
    uint8_t *base = (uint8_t *)header;
    return (free_node_t *)(base + PAYLOAD_OFFSET);
}

static uint32_t header_offset(block_header_t *header)
{
    return header == NULL ? 0u : (uint32_t)((uint8_t *)header - heap_base);
}

static block_header_t *header_from_offset(uint32_t offset)
{
    return offset == 0u ? NULL : header_at(heap_base + offset);
}

static void free_list_insert(block_header_t *header)
{
    free_node_t *node = free_node_for(header);

    node->prev_offset = 0u;
    node->next_offset = header_offset(free_list_head);
    if (free_list_head != NULL) {
        free_node_for(free_list_head)->prev_offset = header_offset(header);
    }
    free_list_head = header;
}

static void free_list_remove(block_header_t *header)
{
    free_node_t *node = free_node_for(header);
    block_header_t *prev = header_from_offset(node->prev_offset);
    block_header_t *next = header_from_offset(node->next_offset);

    if (prev != NULL) {
        free_node_for(prev)->next_offset = node->next_offset;
    } else {
        free_list_head = next;
    }
    if (next != NULL) {
        free_node_for(next)->prev_offset = node->prev_offset;
    }
}

// writing
static void paint_free_region(block_header_t *header)
{
    uint8_t *region_start = (uint8_t *)header + PAYLOAD_OFFSET + sizeof(free_node_t);
    block_footer_t *footer = footer_for(header);
    uint8_t *region_end = (uint8_t *)footer;

    for (uint8_t *p = region_start; p < region_end; p++) {
        size_t absolute_offset = (size_t)(p - heap_base);
        *p = g_heap_pattern[absolute_offset % 5];
    }
}

static void write_block(block_header_t *header, uint32_t block_size,
                         enum block_status status, uint32_t requested_size)
{
    header->magic = MAGIC_HEADER;
    header->size_status = pack_size_status(block_size, status);
    header->requested_size = requested_size;

    uint8_t *payload = (uint8_t *)header + PAYLOAD_OFFSET;
    if (requested_size > 0) {
        memset(payload, 0, requested_size);
    }
    // update payload and header cs
    header->payload_checksum = checksum_bytes(payload, requested_size);
    header->header_checksum = checksum_bytes(header, offsetof(block_header_t, header_checksum));

    block_footer_t *footer = footer_for(header);
    footer->magic = MAGIC_FOOTER;
    footer->size_status = header->size_status;
    // update footer cs
    footer->footer_checksum = checksum_bytes(footer, offsetof(block_footer_t, footer_checksum));
    if (status == BLOCK_FREE) {
        paint_free_region(header);
    }
}

// checksum validation
static int header_is_valid(const block_header_t *header)
{
    if (header->magic != MAGIC_HEADER) {
        return 0;
    }
    size_t checked_len = offsetof(block_header_t, header_checksum);
    uint32_t expected = checksum_bytes(header, checked_len);
    return expected == header->header_checksum;
}

static int footer_is_valid(const block_footer_t *footer)
{   
    // a world where the footer space exists but not populated
    if (footer == NULL) {
        return 0;
    }
    if (footer->magic != MAGIC_FOOTER) {
        return 0;
    }
    size_t checked_len = offsetof(block_footer_t, footer_checksum);
    uint32_t expected = checksum_bytes(footer, checked_len);
    return expected == footer->footer_checksum;
}

static block_header_t *find_next_valid_header(block_header_t *from)
{
    uint8_t *candidate = (uint8_t *)from + ALIGNMENT;
    uint8_t *heap_end = heap_base + heap_size;

    while (candidate + MIN_BLOCK_SIZE <= heap_end) {
        block_header_t *candidate_header = header_at(candidate);
        if (header_is_valid(candidate_header) && footer_for_safe(candidate_header) != NULL) {
            return candidate_header;
        }
        candidate += ALIGNMENT;
    }

    return NULL;
}

// is neighbour free
static int neighbour_is_mergeable_free(block_header_t *candidate)
{
    if (candidate == NULL || !header_is_valid(candidate)) {
        return 0;
    }
    block_footer_t *candidate_footer = footer_for_safe(candidate);
    if (!footer_is_valid(candidate_footer)) {
        return 0;
    }
    if (unpack_size(candidate->size_status) != unpack_size(candidate_footer->size_status)) {
        return 0;
    }
    return unpack_status(candidate->size_status) == BLOCK_FREE;
}

static int payload_is_valid(const block_header_t *header, const void *payload)
{
    uint32_t expected = checksum_bytes(payload, header->requested_size);
    return expected == header->payload_checksum;
}

// superblock helpers
static int is_superblock(const block_superblock_t *sb)
{
    return sb->magic == MAGIC_SUPERBLOCK;
}

static int superblock_vote_pattern(const block_superblock_t *sb, uint8_t out_pattern[5])
{
    int all_agreed = 1;

    for (size_t i = 0; i < 5; i++) {
        uint8_t a = sb->pattern1[i];
        uint8_t b = sb->pattern2[i];
        uint8_t c = sb->pattern3[i];

        if (a == b || a == c) {
            out_pattern[i] = a;
        } else if (b == c) {
            out_pattern[i] = b;
        } else {
            out_pattern[i] = a;
            all_agreed = 0;
        }
    }

    return all_agreed;
}

static void discover_heap_pattern(const uint8_t *heap, size_t size, uint8_t out_pattern[5])
{
    block_superblock_t samples;
    size_t mid = size / 2;

    memcpy(samples.pattern1, heap, 5);
    memcpy(samples.pattern2, heap + mid, 5);
    memcpy(samples.pattern3, heap + size - 5, 5);

    superblock_vote_pattern(&samples, out_pattern);
}

static void write_persistent_superblock(const uint8_t pattern[5])
{
    block_superblock_t *sb = (block_superblock_t *)heap_base;

    sb->magic = MAGIC_SUPERBLOCK;
    memcpy(sb->pattern1, pattern, 5);
    memcpy(sb->pattern2, pattern, 5);
    memcpy(sb->pattern3, pattern, 5);

    heap_base[sizeof(block_superblock_t)] = g_heap_pattern[sizeof(block_superblock_t) % 5];
}

// fault config and helpers
static int free_region_matches_pattern(block_header_t *header)
{
    uint8_t *region_start = (uint8_t *)header + PAYLOAD_OFFSET + sizeof(free_node_t);
    block_footer_t *footer = footer_for(header);
    uint8_t *region_end = (uint8_t *)footer;

    for (uint8_t *p = region_start; p < region_end; p++) {
        size_t absolute_offset = (size_t)(p - heap_base);
        if (*p != g_heap_pattern[absolute_offset % 5]) {
            return 0;
        }
    }
    return 1;
}

enum block_fault_outcome {
    BLOCK_FAULT_TRUSTED, // header good, footer good, sizes same
    BLOCK_FAULT_FOOTER_DAMAGED, // header good, footer bad, error correction
    BLOCK_FAULT_UNRECOVERABLE, // header bad, footer good
    BLOCK_FAULT_SIZE_MISMATCH, // header good, footer good, but size different
    BLOCK_FAULT_BOTH_INVALID, // header bad, footer bad
    BLOCK_FAULT_BAD_PAYLOAD // header good, footer good, size match, payload bad
};

static enum block_fault_outcome classify_block(const block_header_t *header,
                                                const block_footer_t *footer,
                                                const void *payload)
{
    int header_ok = header_is_valid(header);
    int footer_ok = footer_is_valid(footer);

    if (header_ok && footer_ok) {
        uint32_t header_size = unpack_size(header->size_status);
        uint32_t footer_size = unpack_size(footer->size_status);
        if (header_size != footer_size) {
            return BLOCK_FAULT_SIZE_MISMATCH;
        }
        if (!payload_is_valid(header, payload)) {
            return BLOCK_FAULT_BAD_PAYLOAD;
        }
        return BLOCK_FAULT_TRUSTED;
    }
    if (header_ok && !footer_ok) {
        return BLOCK_FAULT_FOOTER_DAMAGED;
    }
    if (!header_ok && footer_ok) {
        return BLOCK_FAULT_UNRECOVERABLE;
    }
    return BLOCK_FAULT_BOTH_INVALID;
}

static void make_quarantine(void *from, void *to)
{
    uint8_t *start = (uint8_t *)from;
    uint8_t *end = (to != NULL) ? (uint8_t *)to : (heap_base + heap_size);

    size_t min_quarantine_size = sizeof(block_quarantine_header_t) + sizeof(block_footer_t);
    if (end <= start || (size_t)(end - start) < min_quarantine_size) {
        return;
    }

    uint8_t *middle_start = start + sizeof(block_quarantine_header_t);
    uint8_t *middle_end = end - sizeof(block_footer_t);
    for (uint8_t *p = middle_start; p < middle_end; p++) {
        size_t absolute_offset = (size_t)(p - heap_base);
        *p = g_heap_pattern[absolute_offset % 5];
    }

    uint32_t region_size = (uint32_t)(end - start);

    block_quarantine_header_t *qheader = (block_quarantine_header_t *)start;
    qheader->magic = MAGIC_QUARANTINE;
    qheader->size_status = pack_size_status(region_size, BLOCK_QUARANTINED);
    qheader->header_checksum =
        checksum_bytes(qheader, offsetof(block_quarantine_header_t, header_checksum));

    block_footer_t *qfooter = (block_footer_t *)(end - sizeof(block_footer_t));
    qfooter->magic = MAGIC_QUARANTINE;
    qfooter->size_status = qheader->size_status;
    qfooter->footer_checksum = checksum_bytes(qfooter, offsetof(block_footer_t, footer_checksum));
}

static void mark_damaged(block_header_t *header)
{
    uint32_t block_size = unpack_size(header->size_status);
    header->size_status = pack_size_status(block_size, BLOCK_DAMAGED);
    header->header_checksum = checksum_bytes(header, offsetof(block_header_t, header_checksum));

    block_footer_t *footer = footer_for(header);
    footer->size_status = header->size_status;
    footer->footer_checksum = checksum_bytes(footer, offsetof(block_footer_t, footer_checksum));
}

static enum block_fault_outcome handle_block_fault(block_header_t *header,
                                                     block_footer_t *footer,
                                                     const void *payload)
{
    enum block_fault_outcome outcome = classify_block(header, footer, payload);

    switch (outcome) {
        case BLOCK_FAULT_TRUSTED:
            break;

        case BLOCK_FAULT_FOOTER_DAMAGED:
            // redo the footer to match the header
            footer->magic = MAGIC_FOOTER;
            footer->size_status = header->size_status;
            footer->footer_checksum = checksum_bytes(footer, offsetof(block_footer_t, footer_checksum));

            outcome = classify_block(header, footer, payload);
            if (outcome == BLOCK_FAULT_BAD_PAYLOAD) {
                mark_damaged(header);
            }
            break;

        case BLOCK_FAULT_UNRECOVERABLE:
            make_quarantine(header, footer_for(header));
            break;

        case BLOCK_FAULT_SIZE_MISMATCH:
            make_quarantine(header, footer);
            break;

        case BLOCK_FAULT_BOTH_INVALID: {
            block_header_t *next_valid = find_next_valid_header(header);
            make_quarantine(header, next_valid);
            break;
        }

        case BLOCK_FAULT_BAD_PAYLOAD:
            // we already know where next block starts and ends from footer
            mark_damaged(header);
            break;
    }

    return outcome;
}


// main 
int mm_init(uint8_t *heap, size_t requested_heap_size)
{
    // with some place to store the heap 
    // base = to root
    // heap is sized asked to be 
    // make a big free block in the heap.

    if (heap == NULL) {
        return -1;
    }
    if (requested_heap_size < SUPERBLOCK_RESERVED_SIZE + MIN_BLOCK_SIZE || requested_heap_size > SIZE_MASK) {
        return -1;
    }

    heap_base = heap;
    heap_size = requested_heap_size;
    block_region_start = heap_base + SUPERBLOCK_RESERVED_SIZE;
    free_list_head = NULL;

    uint8_t discovered_pattern[5];
    discover_heap_pattern(heap_base, heap_size, discovered_pattern);
    memcpy(g_heap_pattern, discovered_pattern, 5);
    write_persistent_superblock(discovered_pattern);

    // one big free block
    uint32_t usable_size = (uint32_t)(heap_size - SUPERBLOCK_RESERVED_SIZE);
    block_header_t *header = header_at(block_region_start);
    write_block(header, usable_size, BLOCK_FREE, 0);
    free_list_insert(header);

    return 0;
}

void *mm_malloc(size_t size)
{
    if (size == 0) {
        return NULL;
    }
    size_t max_payload = SIZE_MASK - PAYLOAD_OFFSET - sizeof(block_footer_t);
    if (size > max_payload) {
        return NULL;
    }
    // need space for the header and footer also, needs to be a multiple of 40 (ALIGMENT)
    uint32_t required_block_size = (uint32_t)align_up(PAYLOAD_OFFSET + size + sizeof(block_footer_t), ALIGNMENT);

    // first fit - looks at the head of the free list
    block_header_t *candidate = free_list_head;
    block_header_t *header = NULL;
    // search through the list until a section that is big enough is nominated
    while (candidate != NULL) {
        if (unpack_size(candidate->size_status) >= required_block_size) {
            header = candidate;
            break;
        }
        candidate = header_from_offset(free_node_for(candidate)->next_offset);
    }

    // no space available big enough
    if (header == NULL) {
        return NULL;
    }

    uint32_t found_block_size = unpack_size(header->size_status);
    free_list_remove(header);

    uint32_t remainder = found_block_size - required_block_size;
    if (remainder >= MIN_BLOCK_SIZE) {
        // split if big enough left
        block_header_t *remainder_header = header_at((uint8_t *)header + required_block_size);
        write_block(remainder_header, remainder, BLOCK_FREE, 0);
        free_list_insert(remainder_header);

        write_block(header, required_block_size, BLOCK_USED, (uint32_t)size);
    } else {
        // alt write block with the padding
        write_block(header, found_block_size, BLOCK_USED, (uint32_t)size);
    }

    return (uint8_t *)header + PAYLOAD_OFFSET;
}

static int is_valid_payload_pointer(const uint8_t *payload)
{
    if (payload < block_region_start + PAYLOAD_OFFSET || payload >= heap_base + heap_size) {
        return 0;
    }
    return ((size_t)(payload - heap_base)) % ALIGNMENT == 0;
}

static block_header_t *validate_access(void *ptr, size_t offset, size_t len)
{
    // empty
    if (ptr == NULL || len == 0) {
        return NULL;
    }

    // alignment
    uint8_t *payload = (uint8_t *)ptr;
    if (!is_valid_payload_pointer(payload)) {
        return NULL;
    }

    block_header_t *header = header_at(payload - PAYLOAD_OFFSET);
    block_footer_t *footer = footer_for_safe(header);

    // fault
    if (handle_block_fault(header, footer, payload) != BLOCK_FAULT_TRUSTED) {
        return NULL;
    }
    // status
    if (unpack_status(header->size_status) != BLOCK_USED) {
        return NULL;
    }
    // bounds
    if (offset > header->requested_size || len > header->requested_size - offset) {
        return NULL;
    }

    return header;
}

size_t mm_read(void *ptr, size_t offset, void *buf, size_t len)
{
    if (buf == NULL) {
        return 0;
    }

    block_header_t *header = validate_access(ptr, offset, len);
    if (header == NULL) {
        return 0;
    }

    uint8_t *payload = (uint8_t *)ptr;
    memcpy(buf, payload + offset, len);
    return len;
}

size_t mm_write(void *ptr, size_t offset, const void *src, size_t len)
{
    if (src == NULL) {
        return 0;
    }

    block_header_t *header = validate_access(ptr, offset, len);
    if (header == NULL) {
        return 0;
    }

    uint8_t *payload = (uint8_t *)ptr;
    memcpy(payload + offset, src, len);

    // update payload and header, not footer because size hasn't changed
    header->payload_checksum = checksum_bytes(payload, header->requested_size);
    header->header_checksum = checksum_bytes(header, offsetof(block_header_t, header_checksum));

    return len;
}

static uint32_t absorb_or_quarantine_neighbour(block_header_t *candidate)
{
    if (!neighbour_is_mergeable_free(candidate)) {
        return 0;
    }

    uint32_t size = unpack_size(candidate->size_status);

    if (!free_region_matches_pattern(candidate)) {
        free_list_remove(candidate);
        block_footer_t *candidate_footer = footer_for(candidate);
        make_quarantine(candidate, (uint8_t *)candidate_footer + sizeof(block_footer_t));
        return 0;
    }

    free_list_remove(candidate);
    return size;
}

void mm_free(void *ptr)
{
    if (ptr == NULL) {
        return;
    }

    uint8_t *payload = (uint8_t *)ptr;
    if (!is_valid_payload_pointer(payload)) {
        return;
    }

    block_header_t *header = header_at(payload - PAYLOAD_OFFSET);
    block_footer_t *footer = footer_for_safe(header);

    // already marked as bad
    enum block_fault_outcome outcome = handle_block_fault(header, footer, payload);

    if (outcome == BLOCK_FAULT_BAD_PAYLOAD) {
        // damaged when freed become quarantined
        block_footer_t *damaged_footer = footer_for(header);
        make_quarantine(header, (uint8_t *)damaged_footer + sizeof(block_footer_t));
        return;
    }
    if (outcome != BLOCK_FAULT_TRUSTED) {
        // should already be quarantined then
        return;
    }

    enum block_status status = unpack_status(header->size_status);
    if (status != BLOCK_USED) {
        // it should be trusted at this point, and if its not used it should be free, and theerefore doesn't need freeing
        return;
    }

    // colescing
    block_header_t *merged_start = header;
    uint32_t merged_size = unpack_size(header->size_status);

    block_header_t *next = next_header_for(header);
    merged_size += absorb_or_quarantine_neighbour(next);

    block_footer_t *prev_footer = prev_footer_for(header);
    block_header_t *prev = footer_is_valid(prev_footer) ? prev_header_from_footer(prev_footer) : NULL;
    uint32_t prev_size = absorb_or_quarantine_neighbour(prev);
    if (prev_size > 0) {
        merged_start = prev;
        merged_size += prev_size;
    }

    // pattern painting
    write_block(merged_start, merged_size, BLOCK_FREE, 0);
    free_list_insert(merged_start);
}

static void resize_used_block(block_header_t *header, uint32_t new_block_size,
                               uint32_t old_requested_size, uint32_t new_requested_size)
{
    uint8_t *payload = (uint8_t *)header + PAYLOAD_OFFSET;

    if (new_requested_size > old_requested_size) {
        memset(payload + old_requested_size, 0, new_requested_size - old_requested_size);
    }

    header->size_status = pack_size_status(new_block_size, BLOCK_USED);
    header->requested_size = new_requested_size;
    header->payload_checksum = checksum_bytes(payload, new_requested_size);
    header->header_checksum = checksum_bytes(header, offsetof(block_header_t, header_checksum));

    block_footer_t *footer = footer_for(header);
    footer->magic = MAGIC_FOOTER;
    footer->size_status = header->size_status;
    footer->footer_checksum = checksum_bytes(footer, offsetof(block_footer_t, footer_checksum));
}

void *mm_realloc(void *ptr, size_t new_size)
{
    if (ptr == NULL) {
        return mm_malloc(new_size);
    }
    if (new_size == 0) {
        mm_free(ptr);
        return NULL;
    }

    uint8_t *payload = (uint8_t *)ptr;
    if (!is_valid_payload_pointer(payload)) {
        return NULL;
    }

    block_header_t *header = header_at(payload - PAYLOAD_OFFSET);
    block_footer_t *footer = footer_for_safe(header);
    if (handle_block_fault(header, footer, payload) != BLOCK_FAULT_TRUSTED) {
        return NULL;
    }
    if (unpack_status(header->size_status) != BLOCK_USED) {
        return NULL;
    }

    size_t max_payload = SIZE_MASK - PAYLOAD_OFFSET - sizeof(block_footer_t);
    if (new_size > max_payload) {
        return NULL;
    }

    uint32_t old_requested = header->requested_size;
    uint32_t old_block_size = unpack_size(header->size_status);
    uint32_t required_block_size =
        (uint32_t)align_up(PAYLOAD_OFFSET + new_size + sizeof(block_footer_t), ALIGNMENT);

    if (required_block_size <= old_block_size) {
        // shrinking, min block threshold for split
        uint32_t leftover = old_block_size - required_block_size;
        if (leftover >= MIN_BLOCK_SIZE) {
            block_header_t *remainder_header = header_at((uint8_t *)header + required_block_size);
            resize_used_block(header, required_block_size, old_requested, (uint32_t)new_size);
            write_block(remainder_header, leftover, BLOCK_FREE, 0);
            free_list_insert(remainder_header);
        } else {
            resize_used_block(header, old_block_size, old_requested, (uint32_t)new_size);
        }
        return ptr;
    }

    // growing, only if next is free
    block_header_t *next = next_header_for(header);
    if (neighbour_is_mergeable_free(next) && free_region_matches_pattern(next)) {
        uint32_t combined_size = old_block_size + unpack_size(next->size_status);
        if (combined_size >= required_block_size) {
            free_list_remove(next);
            uint32_t leftover = combined_size - required_block_size;
            if (leftover >= MIN_BLOCK_SIZE) {
                block_header_t *remainder_header = header_at((uint8_t *)header + required_block_size);
                resize_used_block(header, required_block_size, old_requested, (uint32_t)new_size);
                write_block(remainder_header, leftover, BLOCK_FREE, 0);
                free_list_insert(remainder_header);
            } else {
                resize_used_block(header, combined_size, old_requested, (uint32_t)new_size);
            }
            return ptr;
        }
    }

    // no inplace, must go start a fresh allocation instead, 
    void *new_ptr = mm_malloc(new_size);
    if (new_ptr == NULL) {
        return NULL;
    }
    size_t copy_len = (old_requested < new_size) ? old_requested : new_size;
    memcpy(new_ptr, payload, copy_len);
    mm_free(ptr);
    return new_ptr;
}
