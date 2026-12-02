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
