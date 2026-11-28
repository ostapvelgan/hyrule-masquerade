#ifndef HM_NATIVE_GAME_H
#define HM_NATIVE_GAME_H
#include "hos.h"
#include "../game/hm_equipment.h"

/* Mod-local guest transport, not a loader/runtime or an HSML interface. The
 * caller supplies table-derived eligibility after the source build ABI gate.
 * No hook is installed by these functions. All calls require a valid game Ctx.
 */
int hm_native_mask_snapshot(Ctx *ctx, const uint8_t age_allow[8], int abi_verified, HmEquipmentState *out);
int hm_native_mask_commit(Ctx *ctx, const uint8_t age_allow[8], int abi_verified, uint8_t selection);
int hm_native_main_matches(void);
#endif
