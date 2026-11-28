/* Original game-service implementation for the verified E0F3CCFA guest ABI.
 * Native recomp and Lichii supply different memory/call transports. */
#ifndef HM_EQUIPMENT_H
#define HM_EQUIPMENT_H
#include "../shared/hm_selector.h"
#include <stddef.h>

enum {
    HM_GAME_OWNED_COUNT = 0x5963e0,
    HM_GAME_READ_EQUIPPED = 0xa7a860,
    HM_GAME_MASK_VISIBLE = 0x2d04a0,
    HM_GAME_EQUIP = 0xa7acd0,
    HM_GAME_EQUIP_EVENT = 0x33ac230,
    HM_GAME_CLEAR = 0x33a6a40,
    HM_GAME_MASK_CATEGORY = 9,
    HM_GAME_POUCH_STRUCT = 0x3bc0,
    HM_GAME_MASK_MEMBER = 0x300d8e63
};
typedef struct {
    int (*read)(void *opaque, uint64_t address, void *out, size_t size);
    int (*write_scratch)(void *opaque, uint64_t address, const void *data, size_t size);
    int (*invoke)(void *opaque, uint32_t main_offset, const uint64_t args[5], uint64_t *result);
    void *opaque;
    /* Must be set by the verified build/version gate, never by user config. */
    uint8_t abi_verified;
} HmGameTransport;
typedef struct {
    uint64_t pouch, gamedata, scratch;
    size_t scratch_size;
    uint8_t age_bit; /* child=1, adult=2; no guessed value accepted */
    uint8_t age_allow[HM_MASKS]; /* derived from the user's verified PouchTable */
} HmEquipmentContext;
typedef struct {
    uint8_t owned, eligible, current, visible;
} HmEquipmentState;

int hm_equipment_snapshot(const HmGameTransport *g, const HmEquipmentContext *ctx, HmEquipmentState *state);
int hm_equipment_commit(const HmGameTransport *g, const HmEquipmentContext *ctx, uint8_t selection);
#endif
