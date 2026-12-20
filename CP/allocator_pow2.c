#include "allocator.h"
#include <stdint.h>
#include <unistd.h>
#include <sys/mman.h>

#define MAX_ORDER 32
#define HEADER_SIZE 16
#define MAGIC_POW2 0xDEADBEEF
#define ALLOC_MAGIC 0xA110C0DE

typedef struct FreeNode { struct FreeNode *next; } FreeNode;
typedef struct BlockHeader {
    size_t order;
    size_t req_size;
    size_t magic;
} BlockHeader;

struct Allocator {
    unsigned int alloc_magic;
    AllocatorType type;
    unsigned char *base;
    size_t size;
    FreeNode *free_list[MAX_ORDER];
    size_t free_blocks[MAX_ORDER];
    AllocatorStats stats;
};

static int log2_pow2(size_t n) {
    int k = 0; size_t v = 1;
    while (v < n) { v <<= 1; k++; }
    return k;
}
static size_t pow2_size(int k) { return (size_t)1 << k; }

static int ptr_in_range(Allocator *a, unsigned char *p) {
    return p >= a->base && p < a->base + a->size;
}

Allocator *createAllocator_pow2(void *realMemory, size_t memory_size) {
    if (!realMemory || memory_size < 128) return (Allocator *)0;

    void *mem = mmap((void *)0, sizeof(struct Allocator),
                     PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) return (Allocator *)0;
    Allocator *a = (Allocator *)mem;

    a->alloc_magic = ALLOC_MAGIC;
    a->type = ALLOC_POW2;
    a->base = (unsigned char *)realMemory;
    a->size = memory_size;

    size_t offset = 0, remaining = memory_size;
    while (remaining >= HEADER_SIZE + 16) {
        int k = 4;
        while (((size_t)1 << (k + 1)) <= remaining && k + 1 < MAX_ORDER) k++;
        size_t blk = pow2_size(k);
        FreeNode *node = (FreeNode *)(a->base + offset);
        node->next = a->free_list[k];
        a->free_list[k] = node;
        a->free_blocks[k]++;
        offset += blk;
        remaining -= blk;
    }
    a->stats.total_memory = memory_size;
    a->stats.free_memory = memory_size;
    return a;
}

void *alloc_block_pow2(Allocator *a, size_t block_size) {
    if (!a || block_size == 0) return (void *)0;
    if (block_size > (size_t)-1 - HEADER_SIZE) { a->stats.failed_allocs++; return (void *)0; }
    size_t need = block_size + HEADER_SIZE;
    int k = log2_pow2(need);
    if (k < 4) k = 4;
    if (k >= MAX_ORDER) { a->stats.failed_allocs++; return (void *)0; }

    int m = k;
    while (m < MAX_ORDER && a->free_list[m] == (FreeNode *)0) m++;
    if (m == MAX_ORDER) { a->stats.failed_allocs++; return (void *)0; }

    FreeNode *node = a->free_list[m];
    a->free_list[m] = node->next;
    a->free_blocks[m]--;

    while (m > k) {
        size_t half = pow2_size(m - 1);
        FreeNode *right = (FreeNode *)((unsigned char *)node + half);
        right->next = a->free_list[m - 1];
        a->free_list[m - 1] = right;
        a->free_blocks[m - 1]++;
        m--;
    }

    BlockHeader *hdr = (BlockHeader *)node;
    hdr->order = (size_t)k;
    hdr->req_size = block_size;
    hdr->magic = MAGIC_POW2;
    a->stats.alloc_count++;
    a->stats.used_memory += pow2_size(k);
    a->stats.free_memory -= pow2_size(k);
    a->stats.internal_frag += (pow2_size(k) - need);
    return (void *)(hdr + 1);
}

void *free_block_pow2(Allocator *a, void *block) {
    if (!a || !block) return (void *)0;
    BlockHeader *hdr = ((BlockHeader *)block) - 1;
    if (!ptr_in_range(a, (unsigned char *)hdr)) return (void *)0;
    if (hdr->magic != MAGIC_POW2) return (void *)0;
    size_t k = hdr->order;
    if (k >= MAX_ORDER) return (void *)0;
    if (pow2_size(k) > a->size) return (void *)0;
    size_t align = pow2_size(k);
    if (((size_t)((unsigned char *)hdr - a->base) % align) != 0) return (void *)0;

    size_t req = hdr->req_size;
    hdr->magic = 0;
    FreeNode *node = (FreeNode *)hdr;
    node->next = a->free_list[k];
    a->free_list[k] = node;
    a->free_blocks[k]++;
    a->stats.free_count++;
    a->stats.used_memory -= pow2_size(k);
    a->stats.free_memory += pow2_size(k);
    size_t fr = pow2_size(k) - (req + HEADER_SIZE);
    if (a->stats.internal_frag >= fr) a->stats.internal_frag -= fr;
    return block;
}

void destroyAllocator_pow2(Allocator *a) {
    if (!a) return;
    munmap((void *)a, sizeof(struct Allocator));
}

void getAllocatorStats_pow2(Allocator *a, AllocatorStats *out) {
    if (!a || !out) return;
    *out = a->stats;
    size_t maxb = 0;
    for (int i = 0; i < MAX_ORDER; i++)
        if (a->free_list[i] && pow2_size(i) > maxb) maxb = pow2_size(i);
    out->max_block = maxb;
}