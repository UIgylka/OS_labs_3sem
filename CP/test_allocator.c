#define _POSIX_C_SOURCE 200809L

#include "allocator.h"
#include <unistd.h>
#include <sys/mman.h>
#include <time.h>
#include <stdint.h>

#define MEM_SIZE (1u << 20)
#define N_BENCH 200000
#define N_EXH 100000

static void *g_exh_ptrs[N_EXH];

static size_t slen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static void wstr(const char *s) { (void)!write(STDOUT_FILENO, s, slen(s)); }
static void werr(const char *s) { (void)!write(STDERR_FILENO, s, slen(s)); }

static void wuint(size_t v) {
    char b[32]; int i = 0;
    if (v == 0) { (void)!write(STDOUT_FILENO, "0", 1); return; }
    while (v > 0) { b[i++] = '0' + (v % 10); v /= 10; }
    for (int j = 0; j < i / 2; j++) { char t = b[j]; b[j] = b[i-j-1]; b[i-j-1] = t; }
    (void)!write(STDOUT_FILENO, b, i);
}

static void wfloat(double v) {
    if (v < 0) { (void)!write(STDOUT_FILENO, "-", 1); v = -v; }
    size_t ip = (size_t)v;
    double fp = v - (double)ip;
    wuint(ip);
    (void)!write(STDOUT_FILENO, ".", 1);
    for (int k = 0; k < 6; k++) {
        fp *= 10.0;
        int d = (int)fp;
        char c = '0' + d;
        (void)!write(STDOUT_FILENO, &c, 1);
        fp -= d;
    }
}

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void *alloc_pages(size_t size) {
    void *p = mmap((void *)0, size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) { werr("mmap failed\n"); _exit(1); }
    return p;
}

static void memset0(void *p, int v, size_t n) {
    unsigned char *b = (unsigned char *)p;
    for (size_t i = 0; i < n; i++) b[i] = (unsigned char)v;
}

static int test_basic(AllocatorType type, const char *name) {
    void *mem = alloc_pages(MEM_SIZE);
    Allocator *a = createAllocator(type, mem, MEM_SIZE);
    if (!a) { werr("create failed\n"); return 1; }

    void *p1 = alloc_block(a, 100);
    void *p2 = alloc_block(a, 200);
    void *p3 = alloc_block(a, 50);
    if (!p1 || !p2 || !p3) { werr("basic alloc failed\n"); return 1; }
    memset0(p1, 0xAA, 100);
    memset0(p2, 0xBB, 200);
    memset0(p3, 0xCC, 50);

    free_block(a, p2);
    void *p4 = alloc_block(a, 150);
    if (!p4) { werr("realloc after free failed\n"); return 1; }

    free_block(a, p1);
    free_block(a, p3);
    free_block(a, p4);

    AllocatorStats st;
    getAllocatorStats(a, &st);
    wstr("["); wstr(name); wstr("] basic OK: used="); wuint(st.used_memory);
    wstr(" free="); wuint(st.free_memory);
    wstr(" allocs="); wuint(st.alloc_count);
    wstr(" frees="); wuint(st.free_count); wstr("\n");
    destroyAllocator(a);
    munmap(mem, MEM_SIZE);
    return 0;
}

static int test_exhaustion(AllocatorType type, const char *name) {
    void *mem = alloc_pages(MEM_SIZE);
    Allocator *a = createAllocator(type, mem, MEM_SIZE);
    int n = 0;
    while (n < N_EXH) {
        void *p = alloc_block(a, 1024);
        if (!p) break;
        g_exh_ptrs[n++] = p;
    }
    wstr("["); wstr(name); wstr("] exhaustion: allocated "); wuint((size_t)n);
    wstr(" blocks of 1KB, then NULL\n");
    for (int i = 0; i < n; i++) free_block(a, g_exh_ptrs[i]);
    destroyAllocator(a);
    munmap(mem, MEM_SIZE);
    return n > 0 ? 0 : 1;
}

static int test_fragmentation(AllocatorType type, const char *name) {
    void *mem = alloc_pages(MEM_SIZE);
    Allocator *a = createAllocator(type, mem, MEM_SIZE);
    void *ptrs[256];
    for (int i = 0; i < 256; i++) ptrs[i] = alloc_block(a, 512);
    for (int i = 0; i < 256; i += 2) { free_block(a, ptrs[i]); ptrs[i] = (void *)0; }
    void *big = alloc_block(a, 4096);
    wstr("["); wstr(name); wstr("] fragmentation: big block ");
    wstr(big ? "OK\n" : "FAIL (fragmented)\n");
    for (int i = 0; i < 256; i++) if (ptrs[i]) free_block(a, ptrs[i]);
    if (big) free_block(a, big);
    destroyAllocator(a);
    munmap(mem, MEM_SIZE);
    return 0;
}

static int bench(AllocatorType type, const char *name) {
    void *mem = alloc_pages(MEM_SIZE);
    Allocator *a = createAllocator(type, mem, MEM_SIZE);
    void *ptrs[1024];
    for (int i = 0; i < 1024; i++) ptrs[i] = (void *)0;

    double t0 = now_sec();
    for (int i = 0; i < N_BENCH; i++) {
        void *p = alloc_block(a, 64 + (size_t)(i % 256));
        if (p) {
            int slot = i % 1024;
            if (ptrs[slot]) free_block(a, ptrs[slot]);
            ptrs[slot] = p;
        }
    }
    double t1 = now_sec();
    for (int i = 0; i < 1024; i++) if (ptrs[i]) free_block(a, ptrs[i]);
    double t2 = now_sec();

    AllocatorStats st;
    getAllocatorStats(a, &st);
    wstr("["); wstr(name); wstr("] bench: alloc "); wfloat(t1 - t0);
    wstr(" s ("); wfloat((double)N_BENCH / (t1 - t0)); wstr(" ops/s), free ");
    wfloat(t2 - t1); wstr(" s, frag_internal="); wuint(st.internal_frag); wstr("\n");
    destroyAllocator(a);
    munmap(mem, MEM_SIZE);
    return 0;
}

static int test_edge_cases(AllocatorType type, const char *name) {
    void *mem = alloc_pages(MEM_SIZE);
    Allocator *a = createAllocator(type, mem, MEM_SIZE);
    if (alloc_block(a, 0) != (void *)0) { werr("alloc(0) must return NULL\n"); return 1; }
    if (alloc_block(a, MEM_SIZE * 2) != (void *)0) { werr("alloc(too big) must return NULL\n"); return 1; }
    if (alloc_block(a, (size_t)-1) != (void *)0) { werr("alloc(SIZE_MAX) must return NULL\n"); return 1; }
    void *p = alloc_block(a, 16);
    free_block(a, p);
    free_block(a, p);
    free_block(a, (void *)0);
    /* чужой указатель */
    int x = 0;
    free_block(a, &x);
    /* подложный magic */
    struct { size_t order; size_t req; size_t magic; } fake = { 4, 16, 0xDEADBEEF };
    free_block(a, &fake + 1);
    wstr("["); wstr(name); wstr("] edge cases OK\n");
    destroyAllocator(a);
    munmap(mem, MEM_SIZE);
    return 0;
}

int main(void) {
    wstr("=== Allocator Capstone: variant 18 (pow2 vs buddy) ===\n");
    test_basic(ALLOC_POW2, "pow2");
    test_basic(ALLOC_BUDDY, "buddy");
    test_exhaustion(ALLOC_POW2, "pow2");
    test_exhaustion(ALLOC_BUDDY, "buddy");
    test_fragmentation(ALLOC_POW2, "pow2");
    test_fragmentation(ALLOC_BUDDY, "buddy");
    test_edge_cases(ALLOC_POW2, "pow2");
    test_edge_cases(ALLOC_BUDDY, "buddy");
    bench(ALLOC_POW2, "pow2");
    bench(ALLOC_BUDDY, "buddy");
    wstr("=== Done ===\n");
    return 0;
}