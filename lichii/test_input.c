/* Host test of hm_input_step (the D-pad Up state machine, test 0.2), the exact source the module uses. */
#include <stdio.h>
#include <stdint.h>
#include "hm_input.c"

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s (line %d)\n", what, __LINE__); fails++; } else printf("PASS: %s\n", what); } while (0)

static HmInput s;
static uint64_t now;
static uint32_t step(uint32_t held, int gate) { now += 16; return hm_input_step(&s, held, now, 200, gate); }   /* 16 ticks a frame, hold = 200 */
static void reset(void) { s = (HmInput){0}; now = 0; }
static uint32_t open_selector(void) { uint32_t o = 0; for (int i = 0; i < 14; i++) o = step(HM_UP, 1); return o; }
#define RSTICK (1u << 24)

int main(void) {
    uint32_t o;
    /* tap: no longer the game's mask on/off - Up never reaches the game */
    reset();
    o = step(HM_UP, 1); CHECK(!(o & HM_UP) && !(o & HM_R), "tap: Up hidden on the press");
    o = step(HM_UP, 1); CHECK(!(o & HM_UP), "tap: still hidden before the hold time");
    o = step(0, 1);     CHECK(!(o & HM_UP) && s.phase == HM_IDLE, "tap: released early -> nothing, idle");
    o = step(0, 1);     CHECK(!(o & HM_UP), "tap: no replay afterwards");
    CHECK(s.taps == 1 && s.opens == 0, "tap: counted as a tap, not an open");

    /* hold: R after the hold time, Up hidden; releasing without aiming changes nothing */
    reset();
    for (int i = 0; i < 12; i++) o = step(HM_UP, 1);
    CHECK(!(o & HM_R), "hold: no R before 200 ticks");
    for (int i = 0; i < 2; i++) o = step(HM_UP, 1);
    CHECK((o & HM_R) && !(o & HM_UP) && s.phase == HM_OPEN, "hold: R held and Up hidden after the hold time");
    o = step(0, 1); CHECK(!(o & HM_R) && !(o & HM_UP) && s.phase == HM_IDLE, "hold: release Up -> R released, no Up");
    CHECK(s.opens == 1 && s.equip_ok == 0, "release without aiming: nothing to equip");

    /* aim then release: equip */
    reset(); open_selector();
    o = step(HM_UP | RSTICK, 1); CHECK((o & HM_R) && (o & RSTICK), "aim: the stick passes through, R kept");
    o = step(HM_UP, 1);
    o = step(0, 1); CHECK(!(o & HM_R) && s.equip_ok == 1 && s.closes == 1, "aim + release: the aimed mask is equipped");

    /* B cancels: R stays until Up is released, nothing equipped even after aiming */
    reset(); open_selector();
    step(HM_UP | RSTICK, 1);
    o = step(HM_UP | HM_B, 1); CHECK((o & HM_B) && (o & HM_R) && s.phase == HM_CANCELLED, "cancel: B passes, R kept");
    o = step(HM_UP, 1); CHECK((o & HM_R) && !(o & HM_UP), "cancel: still R while Up is held");
    o = step(0, 1); CHECK(!(o & HM_R) && s.phase == HM_IDLE && s.cancels == 1 && s.equip_ok == 0, "cancel: Up released -> idle, nothing equipped");

    /* Y: Mask On/Off - R released at once, Y hidden, a toggle requested for the close; D-pad Up never reaches the game */
    reset(); open_selector();
    step(HM_UP | RSTICK, 1);
    o = step(HM_UP | HM_Y, 1); CHECK(!(o & HM_R) && !(o & HM_Y) && !(o & HM_UP) && s.phase == HM_DONE, "Y: R released, Y and Up hidden");
    CHECK(s.equip_ok == 0 && s.toggles == 1 && s.toggle_req == 1, "Y: a toggle is requested, nothing equipped by the close");
    int ups = 0;
    for (int i = 0; i < 40; i++) {
        o = step(HM_UP | HM_Y, 1);
        CHECK(!(o & HM_R) && !(o & HM_Y), "Y: no R and no Y while the buttons stay held");
        if (o & HM_UP) ups++;
    }
    CHECK(ups == 0 && s.phase == HM_DONE, "Y: no D-pad Up is ever replayed; waiting for Up's release");
    o = step(HM_Y, 1); CHECK(!(o & HM_Y) && s.phase == HM_IDLE, "Y: Up released, Y still hidden while held");
    o = step(0, 1);    CHECK(o == 0 && s.hide_y == 0, "Y released: nothing left hidden");
    o = step(HM_Y, 1); CHECK(o == HM_Y, "a later Y press reaches the game (item button)");
    step(0, 1);

    /* gate closed at the press (menus, events): untouched for the whole press, even past the hold time */
    reset();
    o = step(HM_UP, 0); CHECK((o & HM_UP) && s.phase == HM_PASS, "gate closed: Up passes untouched");
    for (int i = 0; i < 20; i++) o = step(HM_UP, 1);
    CHECK((o & HM_UP) && !(o & HM_R), "gate closed at the press: no R even if the gate opens mid-press");
    o = step(0, 1); CHECK(s.phase == HM_IDLE, "gate closed: release -> idle");

    /* the player's own R and Y outside the selector: untouched */
    reset();
    o = step(HM_R, 1); CHECK(o == HM_R && s.phase == HM_IDLE, "player's own R: untouched");
    o = step(0, 1);    CHECK(o == 0, "player's own R release: untouched");
    o = step(HM_Y, 1); CHECK(o == HM_Y, "player's own Y: untouched");

    printf(fails ? "\n%d FAILED\n" : "\nall input checks passed\n", fails);
    return fails != 0;
}
