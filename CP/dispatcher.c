#include "allocator.h"

static int check_magic(Allocator *a) {
    if (!a) return 0;
    AllocatorHeader *h = (AllocatorHeader *)a;
    return h->alloc_magic == 0xA110C0DE;
}

static AllocatorType get_type(Allocator *a) {
    return ((AllocatorHeader *)a)->type;
}

Allocator *createAllocator(AllocatorType type, void *realMemory, size_t memory_size) {
    if (type == ALLOC_POW2)  return createAllocator_pow2(realMemory, memory_size);
    if (type == ALLOC_BUDDY) return createAllocator_buddy(realMemory, memory_size);
    return (Allocator *)0;
}

void *alloc_block(Allocator *a, size_t block_size) {
    if (!check_magic(a)) return (void *)0;
    AllocatorType t = get_type(a);
    if (t == ALLOC_POW2)  return alloc_block_pow2(a, block_size);
    if (t == ALLOC_BUDDY) return alloc_block_buddy(a, block_size);
    return (void *)0;
}

void *free_block(Allocator *a, void *block) {
    if (!check_magic(a)) return (void *)0;
    AllocatorType t = get_type(a);
    if (t == ALLOC_POW2)  return free_block_pow2(a, block);
    if (t == ALLOC_BUDDY) return free_block_buddy(a, block);
    return (void *)0;
}

void destroyAllocator(Allocator *a) {
    if (!check_magic(a)) return;
    AllocatorType t = get_type(a);
    if (t == ALLOC_POW2)  destroyAllocator_pow2(a);
    else if (t == ALLOC_BUDDY) destroyAllocator_buddy(a);
}

void getAllocatorStats(Allocator *a, AllocatorStats *out) {
    if (!out || !check_magic(a)) return;
    AllocatorType t = get_type(a);
    if (t == ALLOC_POW2)  getAllocatorStats_pow2(a, out);
    else if (t == ALLOC_BUDDY) getAllocatorStats_buddy(a, out);
}