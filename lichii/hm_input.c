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
        if (!up) { s->phase = HM_IDLE; s->taps++; return held; }
        if (now - s->t0 >= hold) {
            s->phase = HM_OPEN; s->opens++; s->aimed = 0; s->equip_ok = 0;
            return (held & ~HM_UP) | HM_R;
        }
        return held & ~HM_UP;
    case HM_OPEN:
        if (held & HM_STICKS) s->aimed = 1;
        if (!up) { s->phase = HM_IDLE; s->equip_ok = s->aimed; s->closes++; return held & ~HM_UP & ~HM_R; }
        if (held & HM_B) { s->phase = HM_CANCELLED; s->equip_ok = 0; s->cancels++; return (held & ~HM_UP) | HM_R; }
        if (held & HM_Y) {   /* Mask On/Off: R released, the Quick Select closes, and its close does the toggle */
            s->phase = up ? HM_DONE : HM_IDLE; s->equip_ok = 0; s->hide_y = 1; s->toggle_req = 1; s->toggles++;
            return held & ~HM_UP & ~HM_R & ~HM_Y;
        }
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
