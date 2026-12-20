#include "allocator.h"
#include <stdint.h>
#include <unistd.h>
#include <sys/mman.h>

#define MAX_ORDER 32
#define HEADER_SIZE 32
#define MAGIC_BUDDY 0xBADDCAFE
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
    int max_order;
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

Allocator *createAllocator_buddy(void *realMemory, size_t memory_size) {
    if (!realMemory || memory_size < 128) return (Allocator *)0;

    int max_order = 0;
    while (((size_t)1 << (max_order + 1)) <= memory_size && max_order + 1 < MAX_ORDER)
        max_order++;
    size_t actual = pow2_size(max_order);
    if (actual < 128) return (Allocator *)0;

    void *mem = mmap((void *)0, sizeof(struct Allocator),
                     PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) return (Allocator *)0;
    Allocator *a = (Allocator *)mem;

    a->alloc_magic = ALLOC_MAGIC;
    a->type = ALLOC_BUDDY;
    a->base = (unsigned char *)realMemory;
    a->size = actual;
    a->max_order = max_order;

    FreeNode *root = (FreeNode *)a->base;
    root->next = (FreeNode *)0;
    a->free_list[max_order] = root;
    a->free_blocks[max_order] = 1;

    a->stats.total_memory = actual;
    a->stats.free_memory = actual;
    return a;
}

void *alloc_block_buddy(Allocator *a, size_t block_size) {
    if (!a || block_size == 0) return (void *)0;
    if (block_size > (size_t)-1 - HEADER_SIZE) { a->stats.failed_allocs++; return (void *)0; }
    size_t need = block_size + HEADER_SIZE;
    int k = log2_pow2(need);
    if (k < 4) k = 4;
    if (k > a->max_order) { a->stats.failed_allocs++; return (void *)0; }

    int m = k;
    while (m <= a->max_order && a->free_list[m] == (FreeNode *)0) m++;
    if (m > a->max_order) { a->stats.failed_allocs++; return (void *)0; }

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
    hdr->magic = MAGIC_BUDDY;
    a->stats.alloc_count++;
    a->stats.used_memory += pow2_size(k);
    a->stats.free_memory -= pow2_size(k);
    a->stats.internal_frag += (pow2_size(k) - need);
    return (void *)(hdr + 1);
}

void *free_block_buddy(Allocator *a, void *block) {
    if (!a || !block) return (void *)0;
    BlockHeader *hdr = ((BlockHeader *)block) - 1;
    if (!ptr_in_range(a, (unsigned char *)hdr)) return (void *)0;
    if (hdr->magic != MAGIC_BUDDY) return (void *)0;
    size_t k = hdr->order;
    if (k > (size_t)a->max_order) return (void *)0;
    if (pow2_size((int)k) > a->size) return (void *)0;
    size_t align = pow2_size((int)k);
    if (((size_t)((unsigned char *)hdr - a->base) % align) != 0) return (void *)0;

    size_t req = hdr->req_size;
    hdr->magic = 0;

    unsigned char *ptr = (unsigned char *)hdr;
    size_t offset = (size_t)(ptr - a->base);

    while (k < (size_t)a->max_order) {
        size_t buddy_off = offset ^ pow2_size((int)k);
        if (buddy_off >= a->size) break;
        unsigned char *buddy_ptr = a->base + buddy_off;

        FreeNode **pp = &a->free_list[k];
        int found = 0;
        while (*pp) {
            if ((unsigned char *)(*pp) == buddy_ptr) {
                FreeNode *to_remove = *pp;
                *pp = to_remove->next;
                a->free_blocks[k]--;
                found = 1;
                break;
            }
            pp = &(*pp)->next;
        }
        if (!found) break;

        if (buddy_off < offset) { ptr = buddy_ptr; offset = buddy_off; }
        k++;
    }

    FreeNode *node = (FreeNode *)ptr;
    node->next = a->free_list[k];
    a->free_list[k] = node;
    a->free_blocks[k]++;
    a->stats.free_count++;
    a->stats.used_memory -= pow2_size((int)hdr->order);
    a->stats.free_memory += pow2_size((int)hdr->order);
    size_t fr = pow2_size((int)hdr->order) - (req + HEADER_SIZE);
    if (a->stats.internal_frag >= fr) a->stats.internal_frag -= fr;
    return block;
}

void destroyAllocator_buddy(Allocator *a) {
    if (!a) return;
    munmap((void *)a, sizeof(struct Allocator));
}

void getAllocatorStats_buddy(Allocator *a, AllocatorStats *out) {
    if (!a || !out) return;
    *out = a->stats;
    size_t maxb = 0;
    for (int i = 0; i < MAX_ORDER; i++)
        if (a->free_list[i] && pow2_size(i) > maxb) maxb = pow2_size(i);
    out->max_block = maxb;
}