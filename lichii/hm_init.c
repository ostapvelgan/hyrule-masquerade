/* Hyrule Masquerade (Lichii) test 0.20 - load-time start (DT_INIT) and the few C library routines the compiler may call.
 * As the suite's modules do: find main by walking the mappings down from this module (svc QueryMemory), check that every
 * Masquerade hook word in main is the expected branch to its stub, and only then publish the dispatcher into the slot the
 * stubs read. Until then each stub behaves exactly like the original instruction. */
#include <stdint.h>
#include <stddef.h>
#include "gen_layout.h"   /* written by build_lichii.py: HM_SLOT, HM_MAIN_MOD0, HM_MAIN_TEXT_SPAN, sites, words, stubs */

uint64_t hm_main;
const uint32_t hm_stub_offsets[15] = HM_STUB_OFFSETS;
static const uint32_t hook_sites[15] = HM_HOOK_SITES;
static const uint32_t hook_words[15] = HM_HOOK_WORDS;

void hm_dispatch(void);
void hm_log(const char *s);

typedef struct { uint64_t addr, size; uint32_t type, attr, perm, ipc, dev, pad; } MemInfo;

static int query(MemInfo *mi, uint64_t addr) {
    register uint64_t x0 __asm__("x0") = (uint64_t)mi;
    register uint64_t x1 __asm__("x1") = 0;
    register uint64_t x2 __asm__("x2") = addr;
    __asm__ volatile("svc #6" : "+r"(x0), "+r"(x1), "+r"(x2) : : "x3", "x4", "x5", "x6", "x7", "memory");   /* QueryMemory */
    return (int)(uint32_t)x0;
}

static void hex64(char *p, uint64_t v) { for (int i = 15; i >= 0; i--) { const int d = (int)(v & 15); p[i] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v >>= 4; } }

void hm_init(void) {
    MemInfo mi;
    uint64_t a = (uint64_t)&hm_init, main = 0;
    for (int i = 0; i < 96; i++) {
        if (query(&mi, a)) break;
        if (mi.perm == 5 && mi.size >= HM_MAIN_TEXT_SPAN && *(volatile uint32_t *)(mi.addr + 4) == HM_MAIN_MOD0) { main = mi.addr; break; }
        if (!mi.addr) break;
        a = mi.addr - 1;   /* the mapping below */
    }
    if (!main) { hm_log("[masquerade] not started: main not found"); return; }
    hm_main = main;
    for (int k = 0; k < 15; k++)
        if (*(volatile uint32_t *)(main + hook_sites[k]) != hook_words[k]) {
            hm_log("[masquerade] not started: a Masquerade hook is missing or another mod patched the same place");
            return;
        }
    __atomic_store_n((volatile uint64_t *)(main + HM_SLOT), (uint64_t)&hm_dispatch, __ATOMIC_RELEASE);
#ifndef HM_VERSION_STR
#define HM_VERSION_STR "test 0.20"
#endif
#define HM_READY_PREFIX "[masquerade] " HM_VERSION_STR " ready (main "
    char line[] = HM_READY_PREFIX "0000000000000000): hold D-pad Up for masks";
    hex64(line + sizeof(HM_READY_PREFIX) - 1, main);   /* (right after the prefix, whatever its length) */
    hm_log(line);
}

/* (freestanding: the compiler may emit calls to these for struct copies and array setup) */
void *memset(void *d, int c, size_t n) { volatile unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { volatile unsigned char *p = d; const volatile unsigned char *q = s; while (n--) *p++ = *q++; return d; }
void *memmove(void *d, const void *s, size_t n) {
    volatile unsigned char *p = d; const volatile unsigned char *q = s;
    if (p < q) while (n--) *p++ = *q++; else { p += n; q += n; while (n--) *--p = *--q; }
    return d;
}
