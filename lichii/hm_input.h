/* Hyrule Masquerade (Lichii) - the D-pad Up state machine's shared definitions (hm_input.c, hm_module.c, test_input.c).
 * Bits of the game's held word (sead::Controller pad indices; user's Lichii trace for A, B, L, R, Up, right stick):
 *   A 0, B 1, X 3, Y 4, L 13, R 14, D-pad Up 16, left stick 20-23, right stick 24-27. */
#pragma once
#include <stdint.h>
/* A build variant's switch (the HSML build's per-variant include folder): hsml/variants/<id>/hm_variant.h defines HM_QUICK_TOGGLE.
   Without that header (Standard, the Lichii build) nothing below changes. */
#if defined(__has_include)
#if __has_include("hm_variant.h")
#include "hm_variant.h"
#endif
#endif

#define HM_B      (1u << 1)
#define HM_Y      (1u << 4)            /* Nintendo Y = PlayStation Square = Xbox X (Lichii's positional mapping) */
#define HM_R      (1u << 14)
#define HM_UP     (1u << 16)
#define HM_STICKS 0x0FF00000u          /* left and right stick directions */

#define HM_SETTLE_FRAMES 30            /* Mask On/Off: frames for the Quick Select to close before D-pad Up is replayed */
#define HM_TAP_FRAMES    6            /* a real tap lasts about 100 ms */

enum { HM_IDLE, HM_PASS, HM_PENDING, HM_OPEN, HM_CANCELLED, HM_TOGGLE_SETTLE, HM_TOGGLE_TAP, HM_DONE };

typedef struct {
    uint32_t phase, frames;
    uint64_t t0;
    uint32_t aimed;                    /* a stick moved while the selector was open */
    uint32_t equip_ok;                 /* latched when the selector closes: 1 = equip the aimed mask, 0 = change nothing */
    uint32_t hide_y;                   /* the Mask On/Off press stays hidden until Y is released (Y is an item button) */
    uint32_t toggle_req;               /* Mask On/Off asked: done by the module at the selector's close (it has the pouch) */
    uint32_t opens, taps, cancels, toggles, closes;   /* counters for the log */
} HmInput;

uint32_t hm_input_step(HmInput *s, uint32_t held, uint64_t now, uint64_t hold, int gate);
#ifdef HM_QUICK_TOGGLE
/* Quick Toggle: 1 when Up is held now but was already held in this controller's previous update, and no press is being tracked:
   not a new press (the game derives about three controllers from the main one an update later; they carry its Up). The module
   calls this before stepping and leaves such an update untouched. */
int hm_up_not_new(const HmInput *s, uint32_t held, uint32_t prev);
#endif
#if defined(HM_QUICK_TOGGLE) || defined(HHS_RUNTIME)   /* the HSML build (both variants) reads the Happy Mask Shop's own schedule; the Lichii build does not */
#define HM_SHOP_KEATON_OPEN 1u   /* GameData bool 0x19898D14 (the Castle Town gate guard opening) */
#define HM_SHOP_TRUTH_DEMO  2u   /* GameData bool 3306404271 (the first Mask of Truth hand-over scene is playing) */
uint32_t hm_shop_listed(int step, uint32_t flags, int32_t owed, uint32_t held);
#endif
#ifdef HM_QUICK_TOGGLE
/* Amiibo masks (mask indices 8..10, bits 0x700 of the held / obtained words). "Obtained" = the game's own GameData bool
   IsGet.Armor_Child_Mask_Amiibo<n> (murmur3 of that name) reads true; "held" = in the pouch now. */
#define HM_AMIIBO_FIRST 8
#define HM_AMIIBO_BITS  0x700u
#define HM_ISGET_AMIIBO0 0x06F13BB2u   /* IsGet.Armor_Child_Mask_Amiibo0 */
#define HM_ISGET_AMIIBO1 0x09DF9D25u   /* IsGet.Armor_Child_Mask_Amiibo1 */
#define HM_ISGET_AMIIBO2 0x1A29C471u   /* IsGet.Armor_Child_Mask_Amiibo2 (read fails without the Majora's Mask mod: not obtained) */
uint32_t hm_amiibo_listed(uint32_t held, uint32_t obtained);
uint32_t hm_amiibo_returns(int pick, uint32_t held, uint32_t obtained);
int hm_type_order(uint32_t listed, uint8_t *out);
/* The drawer's tile plan (pure; the module only reads guest memory before it and writes the plan after it). */
typedef struct { int n; uint8_t order[11]; int8_t real[11]; } HmTilePlan;   /* per tile: its mask; the builder entry index kept there, -1 = a cloned node */
enum { HM_PLAN_OK = 0, HM_PLAN_COUNT, HM_PLAN_UNKNOWN_ENTRY, HM_PLAN_CAPACITY, HM_PLAN_FEWER, HM_PLAN_SPARE };
int hm_plan_tiles(const uint64_t *ent, const uint64_t *rec, uint32_t count, uint32_t cap, uint32_t spare,
                  const uint64_t *real_ent, const uint8_t *real_m, uint32_t nreal, uint32_t extra,
                  int recent, const uint8_t *picks, int npicks, HmTilePlan *p);
int hm_order_tiles(const uint8_t *type, int n, const uint8_t *picks, int npicks, int recent, uint8_t *out);
#endif
