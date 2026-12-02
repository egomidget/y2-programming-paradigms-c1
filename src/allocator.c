#include "allocator.h"

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define ALIGNMENT 40u

// magics
#define MAGIC_SUPERBLOCK 0xCAFEBABEu
#define MAGIC_HEADER     0xC0FFEE00u
#define MAGIC_FOOTER     0xDECAF000u
#define MAGIC_QUARANTINE 0xBAAAAAADu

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
typedef struct { 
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

// allocator state
static uint8_t *heap_base = NULL;
static size_t   heap_size = 0;
