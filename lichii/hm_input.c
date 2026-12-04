/* Hyrule Masquerade (Lichii) test 0.2 - D-pad Up opens the mask selector (the native Quick Select, opened as if R were
 * held); the game's own D-pad Up mask on/off is replaced by a Mask On/Off button inside the selector.
 *
 * Runs at main+0x36A358, where the game stores the frame's held-buttons word (`str w8, [x19, #0x114]`); the game then
 * derives pressed/released from it against the previous frame, so what this returns behaves exactly like a real press.
 *
 *   gameplay, D-pad Up pressed -> Up is hidden from the game (it no longer toggles the mask by itself)
 *   released before the hold time -> nothing
 *   held >= the hold time -> R is held for the game: its Quick Select opens (in mask mode); Up stays hidden
 *   release Up -> R released: the Quick Select closes; the aimed mask is equipped only if a stick moved while open
 *   B while open -> passed through (the game cancels); nothing is equipped
 *   Y while open (Square / X) -> Mask On/Off: R released; the Quick Select's close (Masquerade's assign handler) takes
 *       the current mask off, or puts it back on; Up stays hidden until released
 *   press while the gate is closed (menus, events, loading) -> Up passes through untouched for that whole press
 * Integer code only (built -mgeneral-regs-only): this runs mid-function, with the game's vector registers live. */
#include "hm_input.h"

/* held: the game's new held word; now/hold in timer ticks; gate: 1 when a selector may open now */
uint32_t hm_input_step(HmInput *s, uint32_t held, uint64_t now, uint64_t hold, int gate) {
    const uint32_t up = held & HM_UP;
    if (s->hide_y) {
        if (held & HM_Y) held &= ~HM_Y; else s->hide_y = 0;
    }
    switch (s->phase) {
    case HM_IDLE:
        if (!up) return held;
        if (!gate) { s->phase = HM_PASS; return held; }
        s->phase = HM_PENDING; s->t0 = now;
        return held & ~HM_UP;
    case HM_PASS:
        if (!up) s->phase = HM_IDLE;
        return held;
    case HM_PENDING:
        if (!up) {
#ifdef HM_QUICK_TOGGLE
            /* Quick Toggle: a press shorter than the hold time is the game's own D-pad Up, replayed as a tap of HM_TAP_FRAMES
               (this frame is the first of them) */
            s->taps++; s->phase = HM_TOGGLE_TAP; s->frames = HM_TAP_FRAMES - 1; return held | HM_UP;
#else
            s->phase = HM_IDLE; s->taps++; return held;
#endif
        }
        if (now - s->t0 >= hold) {
            s->phase = HM_OPEN; s->opens++; s->aimed = 0; s->equip_ok = 0;
            return (held & ~HM_UP) | HM_R;
        }
        return held & ~HM_UP;
    case HM_OPEN:
        if (held & HM_STICKS) s->aimed = 1;
#ifdef HM_QUICK_TOGGLE   /* Quick Toggle: a release always equips the focused mask (it starts on the one held), moved or not */
        if (!up) { s->phase = HM_IDLE; s->equip_ok = 1; s->closes++; return held & ~HM_UP & ~HM_R; }
#else
        if (!up) { s->phase = HM_IDLE; s->equip_ok = s->aimed; s->closes++; return held & ~HM_UP & ~HM_R; }
#endif
        if (held & HM_B) { s->phase = HM_CANCELLED; s->equip_ok = 0; s->cancels++; return (held & ~HM_UP) | HM_R; }
#ifndef HM_QUICK_TOGGLE   /* Quick Toggle: Y reaches the game (its Sort); Mask On/Off is the D-pad Up tap */
        if (held & HM_Y) {   /* Mask On/Off: R released, the Quick Select closes, and its close does the toggle */
            s->phase = up ? HM_DONE : HM_IDLE; s->equip_ok = 0; s->hide_y = 1; s->toggle_req = 1; s->toggles++;
            return held & ~HM_UP & ~HM_R & ~HM_Y;
        }
#endif
        return (held & ~HM_UP) | HM_R;
    case HM_CANCELLED:
        if (!up) { s->phase = HM_IDLE; return held & ~HM_UP & ~HM_R; }
        return (held & ~HM_UP) | HM_R;
    case HM_TOGGLE_SETTLE:
        if (--s->frames == 0) { s->phase = HM_TOGGLE_TAP; s->frames = HM_TAP_FRAMES; }
        return held & ~HM_UP & ~HM_R & ~HM_Y;
    case HM_TOGGLE_TAP:
        if (--s->frames == 0) s->phase = up ? HM_DONE : HM_IDLE;
        return (held & ~HM_R & ~HM_Y) | HM_UP;      /* the game's own D-pad Up: mask on / off */
    case HM_DONE:
        if (!up) s->phase = HM_IDLE;
        return held & ~HM_UP & ~HM_Y;               /* (the replayed tap is released; the player's hold stays hidden) */
    }
    s->phase = HM_IDLE;
    return held;
}

#ifdef HM_QUICK_TOGGLE
int hm_up_not_new(const HmInput *s, uint32_t held, uint32_t prev) {
    return s->phase == HM_IDLE && (held & HM_UP) && (prev & HM_UP);
}
/* The drawer's tile order. type[0..n) is the By Type order (shop order). By Type (recent == 0), or By Recently Selected with no
   usable picks: out = type. Otherwise the picks (latest first, each once, only masks that are in type) come first, then the rest
   By Type. Returns n. out has room for n entries. */
int hm_order_tiles(const uint8_t *type, int n, const uint8_t *picks, int npicks, int recent, uint8_t *out) {
    int k = 0;
    if (recent) {
        for (int i = 0; i < npicks; i++) {
            int in_list = 0, dup = 0;
            for (int j = 0; j < n; j++) if (type[j] == picks[i]) in_list = 1;
            for (int j = 0; j < k; j++) if (out[j] == picks[i]) dup = 1;
            if (in_list && !dup) out[k++] = picks[i];
        }
    }
    for (int j = 0; j < n; j++) {
        int used = 0;
        for (int i = 0; i < k; i++) if (out[i] == type[j]) used = 1;
        if (!used) out[k++] = type[j];
    }
    return k;
}
/* The drawer's By Type order: bit m of listed = mask m is listed (0..7 the shop masks in shop order, 8..10 the amiibo masks in slot order);
   out = the listed masks in index order, so the shop masks come first, then the amiibo masks. Returns the count (out has room for 11). */
int hm_type_order(uint32_t listed, uint8_t *out) {
    int n = 0;
    for (int m = 0; m < 11; m++) if (listed & (1u << m)) out[n++] = (uint8_t)m;
    return n;
}
/* The drawer's plan. ent[j] / rec[j] = the builder's j-th entry and its record pointer (count of them), cap = the builder's capacity,
   spare = the free-list nodes available; real_ent / real_m = what the list filter saw held (entry, mask; nreal of them); extra = masks to
   list beyond the held ones (bits 0..10); recent / picks = By Recently Selected. Each real entry is told by its entry or record, else by
   call order when counts match. Returns HM_PLAN_OK with p filled, or the reason nothing should change (p untouched). */
int hm_plan_tiles(const uint64_t *ent, const uint64_t *rec, uint32_t count, uint32_t cap, uint32_t spare,
                  const uint64_t *real_ent, const uint8_t *real_m, uint32_t nreal, uint32_t extra,
                  int recent, const uint8_t *picks, int npicks, HmTilePlan *p) {
    if (count < 1 || count > 11) return HM_PLAN_COUNT;
    uint32_t have = 0; int slot_of[11] = {0};
    for (uint32_t j = 0; j < count; j++) {
        int m = -1;
        for (uint32_t k = 0; k < nreal; k++) if (real_ent[k] == ent[j] || (rec[j] && real_ent[k] == rec[j])) { m = real_m[k]; break; }
        if (m < 0 && count == nreal) m = real_m[j];
        if (m < 0 || m > 10 || (have >> m & 1)) return HM_PLAN_UNKNOWN_ENTRY;
        slot_of[m] = (int)j; have |= 1u << m;
    }
    uint8_t type[11], order[11];
    int n = hm_type_order(have | (extra & 0x7FFu), type);
    if (recent) hm_order_tiles(type, n, picks, npicks, 1, order); else for (int i = 0; i < n; i++) order[i] = type[i];
    if ((uint32_t)n > cap) return HM_PLAN_CAPACITY;
    if ((uint32_t)n < count) return HM_PLAN_FEWER;
    if (spare < (uint32_t)n - count) return HM_PLAN_SPARE;
    p->n = n;
    for (int i = 0; i < n; i++) { p->order[i] = order[i]; p->real[i] = (have >> order[i] & 1) ? (int8_t)slot_of[order[i]] : (int8_t)-1; }
    return HM_PLAN_OK;
}
/* The amiibo masks the drawer lists: every one held, plus every one the game has marked obtained (IsGet); bits 8..10 only. */
uint32_t hm_amiibo_listed(uint32_t held, uint32_t obtained) { return (held | obtained) & HM_AMIIBO_BITS; }
/* The amiibo masks to take out of the pouch after picking mask `pick`: only for an amiibo pick, every other amiibo mask that is
   held AND obtained (a held one the game has not marked obtained is never taken out; shop masks are never in this set). */
uint32_t hm_amiibo_returns(int pick, uint32_t held, uint32_t obtained) {
    if (pick < HM_AMIIBO_FIRST || pick > HM_AMIIBO_FIRST + 2) return 0;
    return held & obtained & HM_AMIIBO_BITS & ~(1u << pick);
}
#endif
#if defined(HM_QUICK_TOGGLE) || defined(HHS_RUNTIME)
/* The Happy Mask Shop's own schedule for the eight shop masks (shop-rule.md). step = the quest step index (0 NotReady, 1 Ready, 4 Step01,
   8 Step03, 12 Step05, 16 Step07, 18 Complete), -1 unknown; flags = HM_SHOP_*; owed = the Int 3472691999 (a shelf index), -1 none read;
   held = the masks held now (bit per mask, masks[] order: Keaton, Skull, Spooky, Bunny, Goron, Zora, Gerudo, Truth).
   Returns the masks to list: every held one, plus each unlocked one whose shelf index is not the owed one. */
uint32_t hm_shop_listed(int step, uint32_t flags, int32_t owed, uint32_t held) {
    static const uint8_t shelf[8] = { 1, 3, 0, 2, 5, 4, 6, 7 };       /* shelf index of each mask */
    static const uint8_t from[8] = { 0, 4, 8, 12, 16, 16, 16, 16 };   /* first quest step of Skull, Spooky, Bunny, then the other four */
    uint32_t out = held & 0xFFu;
    for (int m = 0; m < 8; m++) {
        int open;
        if (m == 0) open = (flags & HM_SHOP_KEATON_OPEN) != 0;
        else open = step >= from[m];
        if (m == 7 && (flags & HM_SHOP_TRUTH_DEMO)) open = 0;
        if (open && owed != (int32_t)shelf[m]) out |= 1u << m;
    }
    return out;
}
#endif
