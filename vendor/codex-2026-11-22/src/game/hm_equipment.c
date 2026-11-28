#include "hm_equipment.h"
#include "../shared/hm_memory.h"

/* This service can write only caller-owned scratch through its transport.
 * No direct game-state, progression, pouch, save or grant writes exist here.
 * Scratch must remain valid for the duration of each call on the game thread.
 */
static int valid(const HmGameTransport *g, const HmEquipmentContext *c) {
    return g && c && g->abi_verified && g->read && g->write_scratch && g->invoke &&
        c->pouch >= 0x10000 && c->gamedata >= 0x10000 && c->scratch >= 0x10000 &&
        !(c->scratch & 15) && c->scratch_size >= 128 &&
        c->pouch <= UINT64_MAX - HM_GAME_POUCH_STRUCT &&
        c->scratch <= UINT64_MAX - c->scratch_size &&
        (c->age_bit == 1 || c->age_bit == 2);
}
static int name_object(const HmGameTransport *g, const HmEquipmentContext *c, uint8_t id) {
    unsigned char bytes[76];
    hm_zero(bytes, sizeof(bytes));
    uint64_t ptr = c->scratch + 12;
    uint32_t capacity = 64;
    for (unsigned i=0;i<8;i++) bytes[i]=(unsigned char)(ptr>>(i*8));
    for (unsigned i=0;i<4;i++) bytes[8+i]=(unsigned char)(capacity>>(i*8));
    const char *text=hm_actors[id];
    size_t n=0;
    while(text[n]) { if(n>=63) return 0;bytes[12+n]=(unsigned char)text[n];++n; }
    return g->write_scratch(g->opaque,c->scratch,bytes,sizeof(bytes));
}
static int call(const HmGameTransport *g, uint32_t off, uint64_t a0, uint64_t a1,
                uint64_t a2, uint64_t a3, uint64_t *result) {
    const uint64_t args[5]={a0,a1,a2,a3,0};
    return g->invoke(g->opaque,off,args,result);
}
static int same(const char *a,const char *b) {
    for(size_t i=0;i<64;i++) { if(a[i]!=b[i]) return 0;if(!a[i]) return 1; }
    return 0;
}
static int current(const HmGameTransport *g,const HmEquipmentContext *c,uint8_t *id,uint8_t *visible) {
    uint64_t result=0,ptr=0,zero=0;
    if(!g->write_scratch(g->opaque,c->scratch+96,&zero,8) ||
       !call(g,HM_GAME_READ_EQUIPPED,c->gamedata,c->scratch+96,
             c->pouch+HM_GAME_POUCH_STRUCT,HM_GAME_MASK_MEMBER,&result) || !(result&1) ||
       !g->read(g->opaque,c->scratch+96,&ptr,8) || ptr<0x10000 || ptr>UINT64_MAX-64) return 0;
    char name[64];
    hm_zero(name,sizeof(name));
    unsigned length=0;
    for(;length<64;length++) {
        if(!g->read(g->opaque,ptr+length,&name[length],1)) return 0;
        if(!name[length]) break;
    }
    if(length==64) return 0;
    *id=HM_NO_SELECTION;
    if(!name[0]) *id=HM_UNEQUIP;
    else for(uint8_t i=0;i<HM_MASKS;i++) if(same(name,hm_actors[i])) {*id=i;break;}
    /* The native visibility getter needs category in x1 (9 regular, 10 amiibo).
     * Omitting it would inspect an arbitrary/unsupported category. */
    if(!call(g,HM_GAME_MASK_VISIBLE,c->pouch,HM_GAME_MASK_CATEGORY,0,0,&result)) return 0;
    *visible=(uint8_t)(result&1);
    return 1;
}
int hm_equipment_snapshot(const HmGameTransport *g,const HmEquipmentContext *c,HmEquipmentState *s) {
    if(!s) return 0;
    hm_zero(s,sizeof(*s));s->current=HM_NO_SELECTION;
    if(!valid(g,c) || !current(g,c,&s->current,&s->visible)) return 0;
    for(uint8_t i=0;i<HM_MASKS;i++) {
        if(c->age_allow[i] & c->age_bit) s->eligible|=(uint8_t)(1u<<i);
        uint64_t result=0;
        if(!name_object(g,c,i) || !call(g,HM_GAME_OWNED_COUNT,c->pouch,c->scratch,1,0,&result)) return 0;
        /* Negative error/sentinel values are not ownership. */
        if((int32_t)(uint32_t)result>0) s->owned|=(uint8_t)(1u<<i);
    }
    return 1;
}
int hm_equipment_commit(const HmGameTransport *g,const HmEquipmentContext *c,uint8_t selection) {
    HmEquipmentState before;
    if(selection>HM_UNEQUIP || !hm_equipment_snapshot(g,c,&before)) return 0;
    uint64_t result=0;
    if(selection==HM_UNEQUIP) {
        if(before.current==HM_UNEQUIP && !before.visible) return 1;
        /* Never clear an unrelated/unknown mask by inventing an actor name. */
        if(before.current>=HM_MASKS || !name_object(g,c,before.current) ||
           !call(g,HM_GAME_CLEAR,c->pouch,c->scratch,0,0,&result)) return 0;
    } else {
        if(!(before.owned & before.eligible & (1u<<selection))) return 0;
        if(before.current==selection && before.visible) return 1;
        if(!name_object(g,c,selection) ||
           !call(g,HM_GAME_EQUIP,c->pouch,c->scratch,3,0,&result) || !(result&1)) return 0;
        if(!call(g,HM_GAME_EQUIP_EVENT,c->pouch,c->scratch,1,0,&result)) return 0;
    }
    uint8_t after=HM_NO_SELECTION,shown=0;
    if(!current(g,c,&after,&shown)) return 0;
    return selection==HM_UNEQUIP ? after==HM_UNEQUIP && !shown : after==selection && shown;
}
