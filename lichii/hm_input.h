/* Hyrule Masquerade (Lichii) - the D-pad Up state machine's shared definitions (hm_input.c, hm_module.c, test_input.c).
 * Bits of the game's held word (sead::Controller pad indices; user's Lichii trace for A, B, L, R, Up, right stick):
 *   A 0, B 1, X 3, Y 4, L 13, R 14, D-pad Up 16, left stick 20-23, right stick 24-27. */
#pragma once
#include <stdint.h>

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
