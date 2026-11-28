#include "hm_native_game.h"
#include <string.h>

enum { POUCH_CELL=0x4c7e0d0, GAMEDATA_CELL=0x4c7e180, PLAYER_CELL=0x4c7e2a8 };
/* Independently confirmed in the retained native image metadata. This base is
 * ONLY for the recomp's guest map; Lichii discovers its own main dynamically. */
#define HM_NATIVE_MAIN UINT64_C(0x80020000)
typedef struct { Ctx *ctx; uint64_t scratch; size_t size; } NativeCall;

int hm_native_main_matches(void) {
    static const char expected[]="e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348";
    for(unsigned i=0;i<sizeof(expected);i++) {
        char c=hos_main_build_id[i];
        if(c>='A' && c<='F') c=(char)(c+'a'-'A');
        if(c!=expected[i]) return 0;
    }
    return 1;
}
static int read_guest(void *opaque,uint64_t address,void *out,size_t size) {
    (void)opaque;
    const void *p=address>=0x10000 && hos_mem_region(address,size) ? hos_guest_range(address,size) : NULL;
    if(!p) return 0;
    memcpy(out,p,size);return 1;
}
static uint64_t pointer(uint64_t address) {
    uint64_t value=0;
    return read_guest(NULL,address,&value,sizeof(value)) ? value : 0;
}
static int write_scratch(void *opaque,uint64_t address,const void *bytes,size_t size) {
    NativeCall *n=opaque;
    if(address<n->scratch || size>n->size || address-n->scratch>n->size-size) return 0;
    void *p=hos_mem_region(address,size) ? hos_guest_range(address,size):NULL;
    if(!p) return 0;
    memcpy(p,bytes,size);HOS_WRITTEN(p,size);return 1;
}
static int invoke(void *opaque,uint32_t off,const uint64_t args[5],uint64_t *out) {
    NativeCall *n=opaque;
    /* No HHS/pmagic helper is redefined, replaced or required. The HOS guest
     * lookup is used directly and the entire register context is restored. */
    A64Fn fn=a64_lookup(HM_NATIVE_MAIN+off);
    if(!fn) return 0;
    Ctx saved=*n->ctx;
    for(unsigned i=0;i<5;i++) n->ctx->x[i]=args[i];
    n->ctx->x[30]=0;
    fn(n->ctx);
    *out=n->ctx->x[0];
    *n->ctx=saved;
    return 1;
}
static int prepare(Ctx *ctx,const uint8_t ages[8],int verified,NativeCall *n,
                   HmGameTransport *g,HmEquipmentContext *e,uint64_t *old_sp) {
    if(!ctx || !ages || !verified || !hm_native_main_matches() || ctx->x[31]<192) return 0;
    uint64_t pouch=pointer(pointer(HM_NATIVE_MAIN+POUCH_CELL));
    uint64_t gd=pointer(pointer(HM_NATIVE_MAIN+GAMEDATA_CELL));
    uint64_t player=pointer(pointer(HM_NATIVE_MAIN+PLAYER_CELL));
    uint8_t child=255;
    if(!pouch || !gd || !player || !read_guest(NULL,player+0x5c0,&child,1) || child>1) return 0;
    uint64_t scratch=(ctx->x[31]-192)&~UINT64_C(15);
    if(!hos_mem_region(scratch,128) || !hos_guest_range(scratch,128)) return 0;
    *n=(NativeCall){ctx,scratch,128};
    *g=(HmGameTransport){read_guest,write_scratch,invoke,n,1};
    e->pouch=pouch;e->gamedata=gd;e->scratch=scratch;e->scratch_size=128;
    e->age_bit=child?1:2;
    for(unsigned i=0;i<8;i++) e->age_allow[i]=ages[i];
    *old_sp=ctx->x[31];ctx->x[31]=scratch;
    return 1;
}
int hm_native_mask_snapshot(Ctx *ctx,const uint8_t ages[8],int verified,HmEquipmentState *out) {
    NativeCall n;HmGameTransport g;HmEquipmentContext e;uint64_t sp=0;
    if(!prepare(ctx,ages,verified,&n,&g,&e,&sp)) return 0;
    int ok=hm_equipment_snapshot(&g,&e,out);
    ctx->x[31]=sp;return ok;
}
int hm_native_mask_commit(Ctx *ctx,const uint8_t ages[8],int verified,uint8_t selection) {
    NativeCall n;HmGameTransport g;HmEquipmentContext e;uint64_t sp=0;
    if(!prepare(ctx,ages,verified,&n,&g,&e,&sp)) return 0;
    int ok=hm_equipment_commit(&g,&e,selection);
    ctx->x[31]=sp;return ok;
}
