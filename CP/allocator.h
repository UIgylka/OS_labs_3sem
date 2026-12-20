#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

typedef struct Allocator Allocator;

typedef enum {
    ALLOC_POW2 = 0,
    ALLOC_BUDDY = 1
} AllocatorType;

typedef struct {
    size_t total_memory;
    size_t used_memory;
    size_t free_memory;
    size_t alloc_count;
    size_t free_count;
    size_t failed_allocs;
    size_t internal_frag;
    size_t max_block;
} AllocatorStats;
 
typedef struct {
    unsigned int alloc_magic;    
    AllocatorType type;
} AllocatorHeader;

Allocator *createAllocator(AllocatorType type, void *realMemory, size_t memory_size);
void       destroyAllocator(Allocator *a);
void      *alloc_block(Allocator *a, size_t block_size);
void      *free_block(Allocator *a, void *block);
void       getAllocatorStats(Allocator *a, AllocatorStats *out);

Allocator *createAllocator_pow2(void *realMemory, size_t memory_size);
void      *alloc_block_pow2(Allocator *a, size_t block_size);
void      *free_block_pow2(Allocator *a, void *block);
void       destroyAllocator_pow2(Allocator *a);
void       getAllocatorStats_pow2(Allocator *a, AllocatorStats *out);

Allocator *createAllocator_buddy(void *realMemory, size_t memory_size);
void      *alloc_block_buddy(Allocator *a, size_t block_size);
void      *free_block_buddy(Allocator *a, void *block);
void       destroyAllocator_buddy(Allocator *a);
void       getAllocatorStats_buddy(Allocator *a, AllocatorStats *out);

#endif