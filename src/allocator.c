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

enum block_status {
    BLOCK_USED,
    BLOCK_FREE,
    BLOCK_DAMAGED,
    BLOCK_QUARANTINED
};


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

