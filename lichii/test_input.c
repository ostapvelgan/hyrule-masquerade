/* Host test of hm_input_step (the D-pad Up state machine, test 0.2), the exact source the module uses. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "hm_input.c"

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s (line %d)\n", what, __LINE__); fails++; } else printf("PASS: %s\n", what); } while (0)

#ifdef HM_QUICK_TOGGLE
/* murmur3 x86 32, seed 0: the game's GameData name hash */
static uint32_t murmur3(const char *k) {
    const uint32_t c1 = 0xcc9e2d51u, c2 = 0x1b873593u; uint32_t h = 0; const size_t len = strlen(k), nb = len / 4;
    for (size_t i = 0; i < nb; i++) {
        uint32_t w; memcpy(&w, k + i * 4, 4);
        w *= c1; w = (w << 15) | (w >> 17); w *= c2; h ^= w; h = (h << 13) | (h >> 19); h = h * 5 + 0xe6546b64u;
    }
    uint32_t w = 0; const char *tail = k + nb * 4;
    switch (len & 3) { case 3: w ^= (uint32_t)(uint8_t)tail[2] << 16; /* fall through */
                       case 2: w ^= (uint32_t)(uint8_t)tail[1] << 8; /* fall through */
                       case 1: w ^= (uint8_t)tail[0]; w *= c1; w = (w << 15) | (w >> 17); w *= c2; h ^= w; }
    h ^= (uint32_t)len; h ^= h >> 16; h *= 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u; h ^= h >> 16;
    return h;
}
#endif
static HmInput s;
static uint64_t now;
static uint32_t step(uint32_t held, int gate) { now += 16; return hm_input_step(&s, held, now, 200, gate); }   /* 16 ticks a frame, hold = 200 */
static void reset(void) { s = (HmInput){0}; now = 0; }
static uint32_t open_selector(void) { uint32_t o = 0; for (int i = 0; i < 14; i++) o = step(HM_UP, 1); return o; }
#define RSTICK (1u << 24)

int main(void) {
    uint32_t o;
#ifdef HM_QUICK_TOGGLE
    /* Quick Toggle: a short press is replayed to the game once, as HM_TAP_FRAMES frames of Up */
    reset();
    o = step(HM_UP, 1); CHECK(!(o & HM_UP), "qt short press: Up hidden on the press");
    o = step(0, 1);     CHECK((o & HM_UP) && s.phase == HM_TOGGLE_TAP, "qt short press: replayed on release");
    { int n = 1; for (int i = 0; i < 20; i++) { o = step(0, 1); if (o & HM_UP) n++; }
      CHECK(n == HM_TAP_FRAMES, "qt short press: replayed for exactly HM_TAP_FRAMES frames");
      CHECK(s.taps == 1 && s.opens == 0 && s.phase == HM_IDLE, "qt short press: one tap, no open, idle again"); }
    /* a derived controller carries Up from the update before: not a new press */
    reset();
    CHECK(hm_up_not_new(&s, HM_UP, HM_UP) == 1, "qt derived controller: Up held and held before -> not a press");
    CHECK(hm_up_not_new(&s, HM_UP, 0) == 0, "qt rising edge: Up held, not before -> a press");
    CHECK(hm_up_not_new(&s, 0, HM_UP) == 0, "qt release: Up not held -> not skipped");
    /* a hold still opens the drawer */
    reset();
    for (int i = 0; i < 14; i++) o = step(HM_UP, 1);
    CHECK((o & HM_R) && !(o & HM_UP) && s.phase == HM_OPEN, "qt hold: opens the drawer");
    o = step(0, 1); CHECK(s.taps == 0 && s.opens == 1 && !(o & HM_UP), "qt hold: release replays nothing");
#else
    /* tap: no longer the game's mask on/off - Up never reaches the game */
    reset();
    o = step(HM_UP, 1); CHECK(!(o & HM_UP) && !(o & HM_R), "tap: Up hidden on the press");
    o = step(HM_UP, 1); CHECK(!(o & HM_UP), "tap: still hidden before the hold time");
    o = step(0, 1);     CHECK(!(o & HM_UP) && s.phase == HM_IDLE, "tap: released early -> nothing, idle");
    o = step(0, 1);     CHECK(!(o & HM_UP), "tap: no replay afterwards");
    CHECK(s.taps == 1 && s.opens == 0, "tap: counted as a tap, not an open");
#endif

    /* hold: R after the hold time, Up hidden; releasing without aiming changes nothing */
    reset();
    for (int i = 0; i < 12; i++) o = step(HM_UP, 1);
    CHECK(!(o & HM_R), "hold: no R before 200 ticks");
    for (int i = 0; i < 2; i++) o = step(HM_UP, 1);
    CHECK((o & HM_R) && !(o & HM_UP) && s.phase == HM_OPEN, "hold: R held and Up hidden after the hold time");
    o = step(0, 1); CHECK(!(o & HM_R) && !(o & HM_UP) && s.phase == HM_IDLE, "hold: release Up -> R released, no Up");
#ifdef HM_QUICK_TOGGLE
    CHECK(s.opens == 1 && s.equip_ok == 1, "qt release without aiming: the focused mask is equipped");
#else
    CHECK(s.opens == 1 && s.equip_ok == 0, "release without aiming: nothing to equip");
#endif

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

#ifdef HM_QUICK_TOGGLE
    /* Quick Toggle: Y in the drawer is the game's own (Sort): it passes, the drawer stays open, nothing is toggled */
    reset(); open_selector();
    step(HM_UP | RSTICK, 1);
    o = step(HM_UP | HM_Y, 1); CHECK((o & HM_Y) && (o & HM_R) && !(o & HM_UP) && s.phase == HM_OPEN, "qt Y: passes to the game, drawer stays open");
    CHECK(s.toggles == 0 && s.toggle_req == 0 && s.hide_y == 0, "qt Y: no Mask On/Off requested");
    o = step(HM_UP | RSTICK, 1); CHECK(!(o & HM_Y) && (o & HM_R) && s.phase == HM_OPEN, "qt Y: released, still open");
    o = step(0, 1); CHECK(s.equip_ok == 1 && s.closes == 1, "qt Y: the aimed mask is still equipped at the close");
    /* the pure ordering helper: By Type, By Recently Selected with picks, and no picks equals By Type */
    {
        const uint8_t type[5] = { 0, 1, 2, 4, 6 };
        uint8_t out[8]; int n;
        n = hm_order_tiles(type, 5, 0, 0, 0, out);
        CHECK(n == 5 && !memcmp(out, type, 5), "order: By Type keeps the shop order");
        const uint8_t picks[3] = { 4, 1, 4 };
        n = hm_order_tiles(type, 5, picks, 3, 0, out);
        CHECK(n == 5 && !memcmp(out, type, 5), "order: By Type ignores the picks");
        n = hm_order_tiles(type, 5, picks, 2, 1, out);
        { const uint8_t want[5] = { 4, 1, 0, 2, 6 };
          CHECK(n == 5 && !memcmp(out, want, 5), "order: Recently Selected: latest first, then the rest By Type"); }
        n = hm_order_tiles(type, 5, picks, 3, 1, out);
        { const uint8_t want[5] = { 4, 1, 0, 2, 6 };
          CHECK(n == 5 && !memcmp(out, want, 5), "order: a repeated pick is listed once"); }
        n = hm_order_tiles(type, 5, 0, 0, 1, out);
        CHECK(n == 5 && !memcmp(out, type, 5), "order: Recently Selected with no picks equals By Type");
        { const uint8_t pk[2] = { 7, 2 };
          n = hm_order_tiles(type, 5, pk, 2, 1, out);
          const uint8_t want[5] = { 2, 0, 1, 4, 6 };
          CHECK(n == 5 && !memcmp(out, want, 5), "order: a pick that is not in the list is skipped"); }
        n = hm_order_tiles(type, 5, picks, 2, 1, out);
        CHECK(memcmp(out, type, 5) != 0, "order: negative - picks change the order");
    }
    /* By Type: the amiibo masks (bits 8..10, slot order), then the shop masks (shop order), then the Lens (bit 11) last */
    {
        uint8_t out[12], by[12], t2[12]; int n;
        n = hm_type_order(0, out);
        CHECK(n == 0, "amiibo: nothing listed, nothing in the drawer");
        n = hm_type_order(0x7FFu, out);
        { const uint8_t want[11] = { 8, 9, 10, 0, 1, 2, 3, 4, 5, 6, 7 };
          CHECK(n == 11 && !memcmp(out, want, 11), "order: Amiibo0, 1, 2 first, then the eight shop masks"); }
        n = hm_type_order(hm_shop_listed(8, 0, -1, 0) | (1u << 10) | (1u << 8), out);
        { const uint8_t want[4] = { 8, 10, 1, 2 };
          CHECK(n == 4 && !memcmp(out, want, 4), "order: the held amiibo masks in slot order, then the shop masks per schedule"); }
        n = hm_type_order(1u << 9, out);
        CHECK(n == 1 && out[0] == 9, "amiibo: only the middle slot held, listed alone");
        n = hm_type_order(0xF800u & ~0x800u, out);
        CHECK(n == 0, "amiibo: bits past slot 10 (and past the Lens) are not masks");
        /* By Recently Selected: picks (amiibo ones too) first, latest first, then the rest By Type */
        n = hm_type_order(0x2u | 0x4u | 0x100u | 0x400u, by);
        { const uint8_t pk[3] = { 10, 2, 7 };
          int k = hm_order_tiles(by, n, pk, 3, 1, t2);
          const uint8_t want[4] = { 10, 2, 8, 1 };
          CHECK(k == 4 && !memcmp(t2, want, 4), "amiibo: Recently Selected puts a picked amiibo mask first");
          k = hm_order_tiles(by, n, pk, 3, 0, t2);
          const uint8_t wt[4] = { 8, 10, 1, 2 };
          CHECK(k == 4 && !memcmp(t2, wt, 4), "amiibo: By Type ignores the picks, amiibo masks first"); }
        n = hm_type_order(0x7FFu, out);
        CHECK(n == 11 && hm_type_order(0x6FFu, out) == 10, "amiibo: negative - a missing amiibo mask leaves the list");
        /* the Lens (index 11) is last in By Type, and counts as a pick in By Recently Selected */
        n = hm_type_order(0xFFFu, out);
        { const uint8_t want[12] = { 8, 9, 10, 0, 1, 2, 3, 4, 5, 6, 7, 11 };
          CHECK(n == 12 && !memcmp(out, want, 12), "lens: By Type = amiibo, shop, then the Lens last"); }
        n = hm_type_order(1u << 11, out);
        CHECK(n == 1 && out[0] == 11, "lens: the Lens entry alone is a list of one (host test only)");
        n = hm_type_order(0x7FFu, out);
        CHECK(n == 11 && !memcmp(out, (const uint8_t[11]){ 8, 9, 10, 0, 1, 2, 3, 4, 5, 6, 7 }, 11), "lens: negative - without the bit there is no Lens");
        n = hm_type_order(0xFFFu, by);
        { const uint8_t pk[2] = { 11, 3 };
          int k = hm_order_tiles(by, n, pk, 2, 1, t2);
          CHECK(k == 12 && t2[0] == 11 && t2[1] == 3 && t2[2] == 8, "lens: Recently Selected - the Lens is a pick like a mask (latest first), then the rest By Type"); }
        n = hm_type_order(0xFFFu, by);
        { const uint8_t pk[1] = { 11 };
          int k = hm_order_tiles(by, n, pk, 1, 1, t2);
          CHECK(k == 12 && t2[0] == 11 && t2[1] == 8 && t2[11] == 7, "lens: Recently Selected - a picked Lens goes first"); }
        CHECK(hm_type_order(0xF000u, out) == 0, "lens: bits past the Lens are not tiles");
        /* ownership: the Lens is listed only when the builder offered it AND OWNED_COUNT read >= 1 */
        CHECK(hm_lens_listed(1, 1) == (1u << HM_LENS) && hm_lens_listed(1, 3) == (1u << HM_LENS), "lens owned: offered and count >= 1 -> listed");
        CHECK(hm_lens_listed(1, 0) == 0, "lens owned: negative - offered with count 0 gives no Lens");
        CHECK(hm_lens_listed(1, -1) == 0, "lens owned: negative - an unreadable count gives no Lens");
        CHECK(hm_lens_listed(0, 1) == 0, "lens owned: negative - owned but never offered gives no Lens");
        CHECK(hm_type_order(hm_lens_listed(1, 0), out) == 0, "lens owned: an unowned Lens offered alone does not open the drawer");
        CHECK(hm_type_order(hm_lens_listed(1, 1), out) == 1 && out[0] == HM_LENS, "lens owned: an owned Lens alone opens (host test only)");
    }
    /* the tile plan (pure): the builder carries only the held shop mask and the first held amiibo mask */
    {
        HmTilePlan pl; int r;
        const uint64_t ent[2] = { 0x1000, 0x2000 }, rec[2] = { 0x9000, 0x9000 }, re[2] = { 0x1000, 0x2000 };
        const uint8_t rm[2] = { 3, 8 };
        const uint32_t all = 0x7FFu;   /* the shop offers every shop mask; all three amiibo masks held */
        r = hm_plan_tiles(ent, rec, 2, 11, 9, re, rm, 2, all, 0, 0, 0, &pl);
        { const uint8_t want[11] = { 8, 9, 10, 0, 1, 2, 3, 4, 5, 6, 7 };
          const int8_t rl[11] = { 1, -1, -1, -1, -1, -1, 0, -1, -1, -1, -1 };
          CHECK(r == HM_PLAN_OK && pl.n == 11 && !memcmp(pl.order, want, 11) && !memcmp(pl.real, rl, 11),
                "plan: three amiibo held, one real amiibo entry: 11 tiles, the two real entries at their masks, the rest cloned"); }
        r = hm_plan_tiles(ent, rec, 2, 10, 9, re, rm, 2, all, 0, 0, 0, &pl);
        CHECK(r == HM_PLAN_CAPACITY, "plan: capacity short falls back");
        r = hm_plan_tiles(ent, rec, 2, 11, 8, re, rm, 2, all, 0, 0, 0, &pl);
        CHECK(r == HM_PLAN_SPARE, "plan: spare nodes short (one fewer than needed) falls back");
        r = hm_plan_tiles(ent, rec, 2, 11, 9, re, rm, 2, all, 0, 0, 0, &pl);
        CHECK(r == HM_PLAN_OK, "plan: negative - exactly enough spare nodes is fine");
        { const uint64_t unk[2] = { 0x1000, 0x7000 }, ur[2] = { 0x8000, 0x8000 };
          r = hm_plan_tiles(unk, ur, 2, 11, 9, re, rm, 2, all, 0, 0, 0, &pl);
          CHECK(r == HM_PLAN_OK, "plan: an entry told by call order when counts match");
          r = hm_plan_tiles(unk, ur, 2, 11, 9, re, rm, 1, all, 0, 0, 0, &pl);
          CHECK(r == HM_PLAN_UNKNOWN_ENTRY, "plan: an unidentified entry falls back"); }
        { const uint8_t dm[2] = { 3, 3 };
          r = hm_plan_tiles(ent, rec, 2, 11, 9, re, dm, 2, all, 0, 0, 0, &pl);
          CHECK(r == HM_PLAN_UNKNOWN_ENTRY, "plan: two entries for one mask fall back"); }
        { const uint8_t pk[2] = { 10, 8 };
          r = hm_plan_tiles(ent, rec, 2, 11, 9, re, rm, 2, all, 1, pk, 2, &pl);
          const uint8_t want[11] = { 10, 8, 9, 0, 1, 2, 3, 4, 5, 6, 7 };
          CHECK(r == HM_PLAN_OK && pl.n == 11 && !memcmp(pl.order, want, 11) && pl.real[0] == -1 && pl.real[1] == 1 && pl.real[6] == 0,
                "plan: Recently Selected with amiibo picks: a cloned amiibo tile first, the real ones follow their masks"); }
        r = hm_plan_tiles(ent, rec, 2, 11, 9, re, rm, 2, all & ~0x700u, 0, 0, 0, &pl);
        CHECK(r == HM_PLAN_OK && pl.n == 9 && pl.order[0] == 8, "plan: no extra amiibo bits keeps only the real amiibo entry");
        r = hm_plan_tiles(ent, rec, 0, 11, 9, re, rm, 2, all, 0, 0, 0, &pl);
        CHECK(r == HM_PLAN_COUNT, "plan: no entries falls back");
        /* the Lens as a real entry: the 12th tile, last, never made from the extra bits */
        { const uint64_t le[3] = { 0x1000, 0x2000, 0x3000 }, lr[3] = { 0x9000, 0x9000, 0x9100 }, lre[3] = { 0x1000, 0x2000, 0x3000 };
          const uint8_t lrm[3] = { 3, 8, HM_LENS };
          r = hm_plan_tiles(le, lr, 3, 12, 9, lre, lrm, 3, all, 0, 0, 0, &pl);
          { const uint8_t want[12] = { 8, 9, 10, 0, 1, 2, 3, 4, 5, 6, 7, 11 };
            CHECK(r == HM_PLAN_OK && pl.n == 12 && !memcmp(pl.order, want, 12) && pl.real[11] == 2 && pl.real[0] == 1 && pl.real[6] == 0,
                  "lens plan: twelve tiles, the Lens's own entry last, the others as before"); }
          r = hm_plan_tiles(le, lr, 3, 11, 9, lre, lrm, 3, all, 0, 0, 0, &pl);
          CHECK(r == HM_PLAN_CAPACITY, "lens plan: twelve tiles over a capacity of eleven fall back");
          r = hm_plan_tiles(ent, rec, 2, 12, 9, re, rm, 2, all | 0x800u, 0, 0, 0, &pl);
          CHECK(r == HM_PLAN_OK && pl.n == 11, "lens plan: negative - an extra bit 11 never makes a Lens tile");
          { const uint8_t pk[1] = { HM_LENS };
            r = hm_plan_tiles(le, lr, 3, 12, 9, lre, lrm, 3, all, 1, pk, 1, &pl);
            CHECK(r == HM_PLAN_OK && pl.order[0] == 11 && pl.real[0] == 2, "lens plan: Recently Selected puts a picked Lens first, still its own entry"); }
          { const uint64_t m13[13] = {0}; (void)m13;
            r = hm_plan_tiles(le, lr, 13, 13, 9, lre, lrm, 3, all, 0, 0, 0, &pl);
            CHECK(r == HM_PLAN_COUNT, "lens plan: more than twelve entries fall back"); }
        }
        /* the clone source: the first entry that is not the Lens */
        { const uint64_t fe[3] = { 0x3000, 0x1000, 0x2000 }, fr[3] = { 0x9100, 0x9000, 0x9000 }, fre[3] = { 0x3000, 0x1000, 0x2000 };
          const uint8_t frm[3] = { HM_LENS, 3, 8 };
          r = hm_plan_tiles(fe, fr, 3, 12, 9, fre, frm, 3, all, 0, 0, 0, &pl);
          CHECK(r == HM_PLAN_OK && pl.src == 1, "src: the Lens's entry first, the clone source is the first mask entry (1), not 0");
          { const uint64_t be[3] = { 0x1000, 0x2000, 0x3000 }, br[3] = { 0x9000, 0x9000, 0x9100 }; const uint8_t bm[3] = { 3, 8, HM_LENS };
            r = hm_plan_tiles(be, br, 3, 12, 9, be, bm, 3, all, 0, 0, 0, &pl);
            CHECK(r == HM_PLAN_OK && pl.src == 0, "src: the Lens behind the masks, 0 as today"); }
          r = hm_plan_tiles(ent, rec, 2, 11, 9, re, rm, 2, all, 0, 0, 0, &pl);
          CHECK(r == HM_PLAN_OK && pl.src == 0, "src: no Lens at all, 0 as today"); }
        { const uint64_t oe[1] = { 0x3000 }, orr[1] = { 0x9100 }; const uint8_t om[1] = { HM_LENS };
          r = hm_plan_tiles(oe, orr, 1, 12, 9, oe, om, 1, all, 0, 0, 0, &pl);
          CHECK(r == HM_PLAN_OK && pl.n == 1 && pl.order[0] == HM_LENS && pl.real[0] == 0 && pl.src == -1, "src: the Lens the only real entry, extras set: one tile, its own entry, no clones, src -1");
          r = hm_plan_tiles(oe, orr, 1, 12, 9, oe, om, 1, 0, 0, 0, 0, &pl);
          CHECK(r == HM_PLAN_OK && pl.n == 1 && pl.order[0] == HM_LENS && pl.real[0] == 0 && pl.src == -1, "src: the Lens the only real entry, no extras: the same"); }
        /* what a release does, and where the drawer opens */
        CHECK(hm_release_action(1, 0) == HM_REL_ARM, "lens release: the Lens tile, record not the Lens -> arm");
        CHECK(hm_release_action(1, 1) == HM_REL_NOTHING, "lens release: the Lens tile, the Lens already the record (on or off) -> nothing called");
        CHECK(hm_release_action(0, 1) == HM_REL_MASK && hm_release_action(0, 0) == HM_REL_MASK, "lens release: a mask tile equips the mask, Lens or not");
        CHECK(hm_arm_ok(1, 0) == 1, "lens arm: the record reads the Lens and it is off -> armed");
        CHECK(hm_arm_ok(1, 1) == 0 && hm_arm_ok(0, 0) == 0 && hm_arm_ok(0, 1) == 0, "lens arm: negative - still on, or the record not the Lens -> not armed");
        { const uint8_t tl[12] = { 8, 9, 10, 0, 1, 2, 3, 4, 5, 6, 7, 11 };
          CHECK(hm_cursor_tile(HM_LENS, tl, 12) == 11, "cursor: the Lens record opens on the Lens tile");
          CHECK(hm_cursor_tile(3, tl, 12) == 6, "cursor: a mask record opens on its tile");
          CHECK(hm_cursor_tile(HM_LENS, tl, 11) == -1, "cursor: negative - no Lens tile, no cursor from it");
          CHECK(hm_cursor_tile(-1, tl, 12) == -1 && hm_cursor_tile(-3, tl, 12) == -1, "cursor: no record, or not ours -> the caller's other rules"); }
    }
    /* amiibo masks unlocked by the game's IsGet flag, one held at a time (bits 8..10) */
    {
        CHECK(murmur3("IsGet.Armor_Child_Mask_Amiibo0") == HM_ISGET_AMIIBO0, "amiibo IsGet: Amiibo0 hash is murmur3 of its name");
        CHECK(murmur3("IsGet.Armor_Child_Mask_Amiibo1") == HM_ISGET_AMIIBO1, "amiibo IsGet: Amiibo1 hash is murmur3 of its name");
        CHECK(murmur3("IsGet.Armor_Child_Mask_Amiibo2") == HM_ISGET_AMIIBO2, "amiibo IsGet: Amiibo2 hash is murmur3 of its name");
        CHECK(murmur3("IsGet.Armor_Child_Mask_Amiibo0") != HM_ISGET_AMIIBO1, "amiibo IsGet: negative - the hashes differ per slot");
        CHECK(hm_amiibo_listed(0, 0x100u) == 0x100u, "amiibo list: obtained but not held is listed");
        CHECK(hm_amiibo_listed(0x200u, 0) == 0x200u, "amiibo list: held but not obtained is listed");
        CHECK(hm_amiibo_listed(0x100u, 0x400u) == 0x500u, "amiibo list: held and obtained ones both listed");
        CHECK(hm_amiibo_listed(0xFFu | 0x800u, 0x1F000u) == 0, "amiibo list: shop bits and bits past slot 10 are not amiibo masks");
        CHECK(hm_amiibo_listed(0, 0) == 0, "amiibo list: Majora's (slot 2) absent from both sets is never listed");
        CHECK(hm_amiibo_listed(0x100u | 0x200u, 0x100u | 0x200u) == 0x300u, "amiibo list: slot 2 stays out while only slots 0, 1 are known");
        CHECK(hm_amiibo_returns(8, 0x200u, 0x200u) == 0x200u, "amiibo pick: Amiibo0 picked, Amiibo1 held and obtained -> taken out");
        CHECK(hm_amiibo_returns(8, 0x200u, 0) == 0, "amiibo pick: a held amiibo mask that is not obtained is never taken out");
        CHECK(hm_amiibo_returns(9, 0x500u, 0x700u) == 0x500u, "amiibo pick: unheld obtained mask picked -> only the other held obtained ones go");
        CHECK(hm_amiibo_returns(9, 0x600u, 0x700u) == 0x400u, "amiibo pick: the picked mask itself is never taken out");
        CHECK(hm_amiibo_returns(10, 0x300u, 0x100u) == 0x100u, "amiibo pick: of two held, only the obtained one goes");
        CHECK(hm_amiibo_returns(3, 0x7FFu, 0x7FFu) == 0 && hm_amiibo_returns(7, 0x7FFu, 0x7FFu) == 0, "amiibo pick: a shop pick takes out no amiibo mask");
        CHECK(hm_amiibo_returns(11, 0x7FFu, 0x7FFu) == 0 && hm_amiibo_returns(-1, 0x7FFu, 0x7FFu) == 0, "amiibo pick: out-of-range pick returns nothing");
        CHECK(hm_amiibo_returns(8, 0xFFu, 0xFFu) == 0, "amiibo pick: shop bits in the sets are never returned");
        CHECK(hm_amiibo_returns(8, 0x700u, 0x700u) != hm_amiibo_returns(8, 0x700u, 0), "amiibo pick: negative - obtained changes what is taken out");
    }
    /* B still cancels after a release-without-moving rule: nothing equipped */
    reset(); open_selector();
    o = step(HM_UP | HM_B, 1); o = step(0, 1);
    CHECK(s.equip_ok == 0 && s.cancels == 1, "qt B: still cancels, nothing equipped");
    /* what A does on a tile (pure) */
    CHECK(hm_a_action(0, 0, 0) == HM_A_SWAP && hm_a_action(0, 0, 1) == HM_A_SWAP, "qt A action: a mask not the record -> swap (armed, as a release swaps)");
    CHECK(hm_a_action(0, 1, 1) == HM_A_TOGGLE, "qt A action: the current mask, on -> toggle only (it comes off, stays the record)");
    CHECK(hm_a_action(0, 1, 0) == HM_A_NOTHING, "qt A action: the armed, hidden mask -> nothing");
    CHECK(hm_a_action(1, 0, 0) == HM_A_ARM_TAP && hm_a_action(1, 0, 1) == HM_A_ARM_TAP, "qt A action: the Lens not the record -> arm, then the replayed tap");
    CHECK(hm_a_action(1, 1, 0) == HM_A_TAP, "qt A action: the Lens armed and off -> the replayed tap only");
    CHECK(hm_a_action(1, 1, 1) == HM_A_NOTHING, "qt A action: the Lens already on -> nothing");
    /* A pressed while the drawer is open: it marks a choice and the drawer stays open (hidden from the game until released) */
    reset(); open_selector();
    o = step(HM_UP | HM_A, 1);
    CHECK(!(o & HM_A) && !(o & HM_UP) && (o & HM_R), "qt A: the new press is hidden, R stays held (the drawer stays open), Up hidden");
    CHECK(s.phase == HM_OPEN && s.equip_ok == 0 && s.closes == 0 && s.a_presses == 1 && s.hide_a == 1, "qt A: one press counted, still open, nothing closed, nothing equipped");
    o = step(HM_UP | HM_A, 1); CHECK(!(o & HM_A) && (o & HM_R) && s.phase == HM_OPEN && s.a_presses == 1, "qt A: still hidden while held, not a second press");
    o = step(HM_UP, 1);        CHECK(!(o & HM_UP) && (o & HM_R) && s.phase == HM_OPEN && s.hide_a == 0, "qt A: released: open, A no longer hidden");
    o = step(HM_UP | HM_A, 1); CHECK(!(o & HM_A) && s.phase == HM_OPEN && s.a_presses == 2, "qt A: pressed again: a second press, still open");
    step(HM_UP, 1); step(HM_UP | HM_A, 1); step(HM_UP, 1);
    CHECK(s.a_presses == 3 && s.phase == HM_OPEN && s.opens == 1 && s.closes == 0, "qt A: several presses: all counted, one open, none closed");
    for (int i = 0; i < 40; i++) o = step(HM_UP, 1);
    CHECK(s.opens == 1 && s.phase == HM_OPEN && (o & HM_R), "qt A: Up held on for many frames: the drawer stays, no reopen");
    o = step(0, 1);
    CHECK(s.phase == HM_IDLE && s.equip_ok == 1 && s.closes == 1 && s.taps == 0 && !(o & HM_R) && !(o & HM_UP), "qt A: Up released after the presses: the drawer closes, a release (equip_ok), no tap replayed");
    o = step(HM_A, 1); CHECK((o & HM_A) && s.hide_a == 0, "qt A: a later A in gameplay reaches the game");
    /* A then B: B cancels everything */
    reset(); open_selector();
    step(HM_UP | HM_A, 1); step(HM_UP, 1);
    o = step(HM_UP | HM_B, 1);
    CHECK(s.phase == HM_CANCELLED && s.cancels == 1 && s.equip_ok == 0 && s.a_presses == 1 && (o & HM_R), "qt A then B: B cancels, nothing equipped");
    step(HM_UP | HM_A, 1); o = step(0, 1);
    CHECK(s.phase == HM_IDLE && s.equip_ok == 0 && s.a_presses == 1, "qt A then B: a later A and the release equip nothing");
    /* Up released while A is held: the release wins, A stays hidden until it is released */
    reset(); open_selector();
    step(HM_UP | HM_A, 1); o = step(HM_A, 1);
    CHECK(!(o & HM_A) && s.phase == HM_IDLE && s.equip_ok == 1, "qt A: Up released while A held: the drawer closes, A stays hidden");
    o = step(0, 1); CHECK(s.hide_a == 0, "qt A: hidden until A is released, then clear");
    /* A already held when the drawer opened: nothing in the drawer, reaches the game */
    reset();
    for (int i = 0; i < 14; i++) o = step(HM_UP | HM_A, 1);
    CHECK(s.phase == HM_OPEN && s.opens == 1 && (o & HM_A), "qt A held before: the drawer opens, A reaches the game");
    o = step(HM_UP | HM_A, 1);
    CHECK(s.a_presses == 0 && s.phase == HM_OPEN && (o & HM_A), "qt A held before: no press while it stays held");
    step(HM_UP, 1); o = step(HM_UP | HM_A, 1);
    CHECK(s.a_presses == 1 && !(o & HM_A) && s.phase == HM_OPEN, "qt A held before: released, then pressed again = a press, the drawer stays open");
    /* the drawer reopened while the A of the last open is still held (hidden) */
    reset(); open_selector();
    step(HM_UP | HM_A, 1);
    o = step(HM_A, 1); CHECK(s.phase == HM_IDLE && s.hide_a == 1 && !(o & HM_A), "qt A reopen: Up released, A still held: idle, A hidden");
    for (int i = 0; i < 14; i++) { o = step(HM_UP | HM_A, 1); if (s.phase == HM_OPEN) break; }
    CHECK(s.phase == HM_OPEN && s.opens == 2, "qt A reopen: Up held past the hold time: the drawer opens again");
    CHECK(s.a_presses == 1 && !(o & HM_A), "qt A reopen: A still held is hidden on the opening update, no press");
    o = step(HM_UP | HM_A, 1);
    CHECK(s.phase == HM_OPEN && !(o & HM_A) && s.a_presses == 1, "qt A reopen: A stays hidden and is no press while it stays held");
    step(HM_UP, 1); o = step(HM_UP | HM_A, 1);
    CHECK(!(o & HM_A) && s.a_presses == 2 && s.phase == HM_OPEN, "qt A reopen: A released and pressed again counts as a press");
    /* order inside one update: Up release first, then B, then A */
    reset(); open_selector();
    o = step(HM_A, 1);
    CHECK(s.equip_ok == 1 && s.a_presses == 0 && (o & HM_A) && s.hide_a == 0, "qt A order: Up released and A in one update -> the release wins, A untouched");
    reset(); open_selector();
    o = step(HM_UP | HM_B | HM_A, 1);
    CHECK(s.cancels == 1 && s.a_presses == 0 && s.phase == HM_CANCELLED && s.hide_a == 0, "qt A order: B and A in one update -> B cancels, A is not taken");
    reset(); open_selector();
    o = step(HM_UP | HM_B, 1); step(HM_UP | HM_B | HM_A, 1);
    CHECK(s.a_presses == 0 && s.phase == HM_CANCELLED, "qt A: after a cancel A is not a press");
    /* A is only a press while the drawer is open */
    reset();
    o = step(HM_UP | HM_A, 1); CHECK((o & HM_A) && s.a_presses == 0 && s.phase == HM_PENDING, "qt A: pending (drawer not open yet): A reaches the game");
    reset();
    o = step(HM_A, 1); CHECK((o & HM_A) && s.a_presses == 0 && s.phase == HM_IDLE, "qt A: gameplay: A untouched");
    /* an open clears a stale tap request */
    reset(); step(HM_UP, 1); s.tap_req = 1; for (int i = 0; i < 13; i++) step(HM_UP, 1);
    CHECK(s.tap_req == 0, "qt A: opening the drawer clears a stale tap request");
    /* the replayed tap (Lens armed, or taken off, by the close step), with Up still physically held: waiting phase DONE */
    reset(); open_selector();
    step(HM_UP | HM_A, 1); s.phase = HM_DONE;       /* the phase a replayed tap that ends under a held Up leaves behind */
    s.tap_req = 1;
    { int ups = 0, rs = 0, hid = 0;
      for (int i = 0; i < 80; i++) { o = step(HM_UP, 1); if (o & HM_UP) ups++; if (o & HM_R) rs++; if (i == 0) hid = !(o & HM_UP); }
      CHECK(ups == HM_TAP_FRAMES, "qt A tap: Up held the whole time: the game sees exactly one tap of HM_TAP_FRAMES frames");
      CHECK(hid && rs == 0, "qt A tap: R never held for the game, Up hidden while it settles");
      CHECK(s.opens == 1 && s.phase == HM_DONE && s.tap_req == 0, "qt A tap: no reopen, tap request consumed, still waiting for Up's release");
      o = step(0, 1); CHECK(s.phase == HM_IDLE && !(o & HM_UP), "qt A tap: Up released: idle, nothing more replayed"); }
    /* the close step asks for the tap after the release: Up already released */
    reset(); open_selector();
    step(HM_UP | HM_A, 1); step(0, 1);
    s.tap_req = 1;
    { int ups = 0; for (int i = 0; i < 60; i++) { o = step(0, 1); if (o & HM_UP) ups++; }
      CHECK(ups == HM_TAP_FRAMES && s.phase == HM_IDLE && s.opens == 1, "qt A tap: Up already released: one tap, back to idle"); }
    /* negative: without a request nothing is replayed */
    reset(); open_selector();
    step(HM_UP | HM_A, 1); step(0, 1);
    { int ups = 0; for (int i = 0; i < 60; i++) { o = step(0, 1); if (o & HM_UP) ups++; }
      CHECK(ups == 0, "qt A tap: negative - no request, no tap"); }
#else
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

#endif

#if defined(HM_QUICK_TOGGLE) || defined(HHS_RUNTIME)   /* Standard's HSML build reads the same schedule */
    /* the shop's schedule (masks: 0 Keaton, 1 Skull, 2 Spooky, 3 Bunny, 4 Goron, 5 Zora, 6 Gerudo, 7 Truth) */
    {
        const uint32_t K = HM_SHOP_KEATON_OPEN, T = HM_SHOP_TRUTH_DEMO;
        CHECK(hm_shop_listed(-1, 0, -1, 0) == 0, "shop: nothing known, nothing held -> nothing listed");
        CHECK(hm_shop_listed(0, 0, -1, 0) == 0 && hm_shop_listed(1, 0, -1, 0) == 0, "shop: NotReady/Ready without the gate flag -> nothing");
        CHECK(hm_shop_listed(1, K, -1, 0) == 0x01, "shop: Keaton comes from its flag alone");
        CHECK(hm_shop_listed(3, 0, -1, 0) == 0, "shop: Step01_Hint (3): Skull not yet");
        CHECK(hm_shop_listed(4, 0, -1, 0) == 0x02, "shop: Step01 (4): Skull");
        CHECK(hm_shop_listed(7, 0, -1, 0) == 0x02, "shop: Step03_Hint (7): Spooky not yet");
        CHECK(hm_shop_listed(8, 0, -1, 0) == 0x06, "shop: Step03 (8): Skull, Spooky");
        CHECK(hm_shop_listed(11, 0, -1, 0) == 0x06, "shop: Step05_Hint (11): Bunny not yet");
        CHECK(hm_shop_listed(12, 0, -1, 0) == 0x0E, "shop: Step05 (12): Skull, Spooky, Bunny");
        CHECK(hm_shop_listed(15, 0, -1, 0) == 0x0E, "shop: Step07_Hint (15): the other four not yet");
        CHECK(hm_shop_listed(16, K, -1, 0) == 0xFF, "shop: Step07 (16): all eight");
        CHECK(hm_shop_listed(18, K, -1, 0) == 0xFF, "shop: Complete: all eight");
        CHECK(hm_shop_listed(16, K | T, -1, 0) == 0x7F, "shop: Truth not during its hand-over scene");
        CHECK(hm_shop_listed(16, K | T, -1, 0x80) == 0xFF, "shop: a held Truth is listed even then");
        CHECK(hm_shop_listed(0, 0, -1, 0x40) == 0x40, "shop: a held mask is always listed, even when nothing is unlocked");
        CHECK(hm_shop_listed(16, K, 3, 0) == (0xFFu & ~0x02u), "shop: owed shelf 3 (Skull) is left out");
        CHECK(hm_shop_listed(16, K, 0, 0) == (0xFFu & ~0x04u), "shop: owed shelf 0 (Spooky) is left out");
        CHECK(hm_shop_listed(16, K, 7, 0) == 0x7F, "shop: owed shelf 7 (Truth) is left out");
        CHECK(hm_shop_listed(16, K, 4, 0) == (0xFFu & ~0x20u), "shop: owed shelf 4 (Zora) is left out");
        CHECK(hm_shop_listed(16, K, 5, 0) == (0xFFu & ~0x10u), "shop: owed shelf 5 (Goron) is left out");
        CHECK(hm_shop_listed(16, K, 6, 0) == (0xFFu & ~0x40u), "shop: owed shelf 6 (Gerudo) is left out");
        CHECK(hm_shop_listed(16, K, 4, 0x20) == 0xFF && hm_shop_listed(16, K, 5, 0x10) == 0xFF && hm_shop_listed(16, K, 6, 0x40) == 0xFF,
              "shop: an owed Zora, Goron or Gerudo mask is still listed when held");
        CHECK(hm_shop_listed(16, K, 1, 0) == (0xFFu & ~0x01u) && hm_shop_listed(16, K, 2, 0) == (0xFFu & ~0x08u),
              "shop: owed shelf 1 (Keaton) and 2 (Bunny) are left out");
        CHECK(hm_shop_listed(16, K, 3, 0x02) == 0xFF, "shop: the owed mask is still listed when held");
        CHECK(hm_shop_listed(16, K, -1, 0) != hm_shop_listed(16, K, 3, 0), "shop: negative - the owed index changes the list");
    }
#endif

#ifdef HM_QUICK_TOGGLE
    {   /* the prompt's pure decisions */
        uint8_t tl[24];
        CHECK(hm_prompt_may_apply(0x1000, 1, 1, 1), "prompt may apply: a layout from this open's open method, drawer open, screen of this open");
        CHECK(!hm_prompt_may_apply(0, 1, 1, 1) && !hm_prompt_may_apply(0x1000, 0, 1, 1) && !hm_prompt_may_apply(0x1000, 1, 0, 1),
              "prompt may apply: negative - no layout, no open method since the list build, or drawer closed");
        CHECK(!hm_prompt_may_apply(0x1000, 1, 1, 0), "prompt may apply: negative - the screen belongs to an earlier open");
        CHECK(hm_prompt_may_keep(0x1000, 1, 1, 1, 1, 1, 1), "prompt may keep: fresh, same screen and layout, drawer open, applied this open, screen of this open");
        CHECK(!hm_prompt_may_keep(0, 1, 1, 1, 1, 1, 1) && !hm_prompt_may_keep(0x1000, 0, 1, 1, 1, 1, 1) && !hm_prompt_may_keep(0x1000, 1, 0, 1, 1, 1, 1),
              "prompt may keep: negative - no layout, not fresh, another screen");
        CHECK(!hm_prompt_may_keep(0x1000, 1, 1, 0, 1, 1, 1) && !hm_prompt_may_keep(0x1000, 1, 1, 1, 0, 1, 1) && !hm_prompt_may_keep(0x1000, 1, 1, 1, 1, 0, 1),
              "prompt may keep: negative - another layout, drawer closed, not applied this open");
        CHECK(!hm_prompt_may_keep(0x1000, 1, 1, 1, 1, 1, 0), "prompt may keep: negative - the screen belongs to an earlier open");
        CHECK(hm_prompt_may_restore(0x1000, 1, 1, 1, 1), "prompt may restore: fresh, same screen and layout, something written");
        CHECK(!hm_prompt_may_restore(0, 1, 1, 1, 1) && !hm_prompt_may_restore(0x1000, 0, 1, 1, 1) && !hm_prompt_may_restore(0x1000, 1, 0, 1, 1)
              && !hm_prompt_may_restore(0x1000, 1, 1, 0, 1) && !hm_prompt_may_restore(0x1000, 1, 1, 1, 0),
              "prompt may restore: negative - no layout, not fresh, another screen, another layout, nothing written");
        CHECK(hm_text_outside(0x90000, 0x20000, 0x20100) && hm_text_outside(0x11000, 0x20000, 0x20100) && hm_text_outside(0x20100, 0x20000, 0x20100),
              "prompt: a text beyond the scratch window, below it or at its end is outside");
        CHECK(!hm_text_outside(0x20000, 0x20000, 0x20100) && !hm_text_outside(0x200FF, 0x20000, 0x20100) && !hm_text_outside(0x40, 0x20000, 0x20100),
              "prompt: negative - a text in the scratch window, or an implausible pointer, is not outside");
        { int n = hm_prompt_tail(HM_CH_EQUIP, tl);
          CHECK(n == 10 && memcmp(tl, " / Equip  ", 10) == 0, "prompt tail: ' / Equip' and two trailing ASCII spaces");
          CHECK(tl[8] == 0x20 && tl[9] == 0x20 && memchr(tl, 0xC2, 10) == NULL, "prompt tail: the two spaces are plain 0x20, no no-break space");
          n = hm_prompt_tail(HM_CH_UNEQUIP, tl);
          CHECK(n == 12 && memcmp(tl, " / Unequip  ", 12) == 0 && tl[10] == 0x20 && tl[11] == 0x20, "prompt tail: ' / Unequip' and two trailing ASCII spaces"); }
        CHECK(hm_prompt_mode(1, 1, 6) == HM_PR_BOTH && hm_prompt_mode(1, 1, 1) == HM_PR_BOTH && hm_prompt_mode(1, 1, HM_PR_TEXT_MAX) == HM_PR_BOTH,
              "prompt mode: a readable label of 1..64 bytes gets both (icons and label)");
        CHECK(hm_prompt_mode(1, 1, HM_PR_TEXT_MAX + 1) == HM_PR_STICK && hm_prompt_mode(1, 1, 0) == HM_PR_STICK && hm_prompt_mode(1, 0, 6) == HM_PR_STICK,
              "prompt mode: negative - a text that does not fit, an empty one, or an unreadable label box gets the stick alone");
        CHECK(hm_prompt_mode(0, 1, 6) == HM_PR_NONE && hm_prompt_mode(0, 0, 0) == HM_PR_NONE,
              "prompt mode: negative - an unreadable icon box gets nothing");
        { uint8_t ic[8]; memset(ic, 0x55, sizeof ic);
          CHECK(hm_prompt_icons(HM_PR_BOTH, ic) == 6 && memcmp(ic, "\xEE\x81\x95\xEE\x81\x80", 6) == 0, "prompt icons: both = U+E055 then U+E040");
          CHECK(hm_prompt_icons(HM_PR_STICK, ic) == 3 && memcmp(ic, "\xEE\x81\x95", 3) == 0, "prompt icons: stick alone = U+E055 only");
          CHECK(hm_prompt_icons(HM_PR_NONE, ic) == 0, "prompt icons: nothing = no bytes"); }
        { uint8_t o[HM_PR_LABEL_CAP]; uint8_t g[HM_PR_TEXT_MAX]; memset(g, 'x', sizeof g);
          int n = hm_prompt_label(g, 6, o, sizeof o, HM_CH_EQUIP);
          CHECK(n == 16 && memcmp(o, "xxxxxx / Equip  ", 16) == 0 && o[16] == 0, "prompt label: the game's bytes, then the Equip tail, then a zero");
          n = hm_prompt_label(g, 6, o, sizeof o, HM_CH_UNEQUIP);
          CHECK(n == 18 && memcmp(o, "xxxxxx / Unequip  ", 18) == 0 && o[18] == 0, "prompt label: the Unequip tail");
          n = hm_prompt_label(g, HM_PR_TEXT_MAX, o, sizeof o, HM_CH_UNEQUIP);
          CHECK(n == HM_PR_TEXT_MAX + 12 && o[n] == 0, "prompt label: the longest text fits the buffer with the longer tail and its zero");
          CHECK(hm_prompt_label(g, HM_PR_TEXT_MAX + 1, o, sizeof o, HM_CH_EQUIP) == -1 && hm_prompt_label(g, 0, o, sizeof o, HM_CH_EQUIP) == -1
                && hm_prompt_label(g, 6, o, 16, HM_CH_EQUIP) == -1 && hm_prompt_label(g, 6, o, 17, HM_CH_EQUIP) == 16
                && hm_prompt_label(g, 6, o, 18, HM_CH_UNEQUIP) == -1 && hm_prompt_label(g, 6, o, 19, HM_CH_UNEQUIP) == 18,
                "prompt label: negative - too long, empty, or a buffer one byte short (the zero) is refused; exact room is fine"); }
        /* first choice: worn mask Unequip, armed-hidden mask Equip, other mask Unequip, Lens off or not current Equip, Lens on Unequip */
        CHECK(hm_first_choice(0, 1, 1) == HM_CH_UNEQUIP && hm_first_choice(0, 1, 0) == HM_CH_EQUIP && hm_first_choice(0, 0, 0) == HM_CH_UNEQUIP && hm_first_choice(0, 0, 1) == HM_CH_UNEQUIP,
              "first choice: a worn mask Unequip, the armed hidden mask Equip, any other mask Unequip");
        CHECK(hm_first_choice(1, 0, 0) == HM_CH_EQUIP && hm_first_choice(1, 1, 0) == HM_CH_EQUIP && hm_first_choice(1, 1, 1) == HM_CH_UNEQUIP && hm_first_choice(1, 0, 1) == HM_CH_EQUIP,
              "first choice: the Lens not current or off Equip, on Unequip (a Lens not current is never read as shown)");
        { int m, c;
          hm_a_step(-1, 0, 3, HM_CH_UNEQUIP, &m, &c);
          CHECK(m == 3 && c == HM_CH_UNEQUIP, "A step: no mark yet: the item is marked with its first choice");
          hm_a_step(3, HM_CH_UNEQUIP, 3, HM_CH_UNEQUIP, &m, &c);
          CHECK(m == 3 && c == HM_CH_EQUIP, "A step: the marked item again flips its choice");
          hm_a_step(3, HM_CH_EQUIP, 3, HM_CH_UNEQUIP, &m, &c);
          CHECK(m == 3 && c == HM_CH_UNEQUIP, "A step: and flips back");
          hm_a_step(3, HM_CH_EQUIP, HM_LENS, HM_CH_EQUIP, &m, &c);
          CHECK(m == HM_LENS && c == HM_CH_EQUIP, "A step: negative - another item takes the mark with its own first choice, not the old choice");
          hm_a_step(HM_LENS, HM_CH_UNEQUIP, 0, HM_CH_UNEQUIP, &m, &c);
          CHECK(m == 0 && c == HM_CH_UNEQUIP, "A step: another item after a flipped Lens: the mask's first choice"); }
        CHECK(hm_release_choice(-1, 0, 4) == HM_RC_PLAIN && hm_release_choice(3, HM_CH_UNEQUIP, 4) == HM_RC_PLAIN && hm_release_choice(HM_LENS, HM_CH_EQUIP, 2) == HM_RC_PLAIN,
              "release choice: no mark, or the cursor on another tile than the marked item: a plain release");
        CHECK(hm_release_choice(3, HM_CH_EQUIP, 3) == HM_RC_PLAIN, "release choice: a mask marked Equip: a plain release on it");
        CHECK(hm_release_choice(3, HM_CH_UNEQUIP, 3) == HM_RC_MASK_OFF, "release choice: a mask marked Unequip: today's A (armed, hidden)");
        CHECK(hm_release_choice(HM_LENS, HM_CH_EQUIP, HM_LENS) == HM_RC_LENS_ON && hm_release_choice(HM_LENS, HM_CH_UNEQUIP, HM_LENS) == HM_RC_LENS_OFF,
              "release choice: the Lens marked Equip: today's A; Unequip: a release on it plus the replayed toggle when it was on");
        CHECK(hm_label_choice(-1, 0, 5, HM_CH_UNEQUIP) == HM_CH_UNEQUIP && hm_label_choice(5, HM_CH_EQUIP, 5, HM_CH_UNEQUIP) == HM_CH_UNEQUIP
              && hm_label_choice(5, HM_CH_UNEQUIP, 5, HM_CH_UNEQUIP) == HM_CH_EQUIP && hm_label_choice(HM_LENS, HM_CH_UNEQUIP, HM_LENS, HM_CH_EQUIP) == HM_CH_EQUIP
              && hm_label_choice(5, HM_CH_EQUIP, 6, HM_CH_UNEQUIP) == HM_CH_UNEQUIP && hm_label_choice(HM_LENS, HM_CH_UNEQUIP, 6, HM_CH_EQUIP) == HM_CH_EQUIP,
              "label choice: the marked tile shows its flipped choice (what A does next), any other tile its first choice");
        /* the release decision with the current item: a plain release on it changes nothing (cur = the head-item record's item, -1 none / unreadable) */
        CHECK(hm_release_final(-1, 0, 4, 4) == HM_RC_NOTHING, "release final: no mark, the cursor on the current mask (worn or armed hidden): nothing");
        CHECK(hm_release_final(-1, 0, HM_LENS, HM_LENS) == HM_RC_NOTHING, "release final: no mark, the cursor on the current Lens (on, or armed off): nothing");
        CHECK(hm_release_final(-1, 0, 4, 2) == HM_RC_PLAIN && hm_release_final(-1, 0, 4, HM_LENS) == HM_RC_PLAIN && hm_release_final(-1, 0, 4, -1) == HM_RC_PLAIN && hm_release_final(-1, 0, 4, -2) == HM_RC_PLAIN,
              "release final: another mask, or no readable record: the plain release as today");
        CHECK(hm_release_final(-1, 0, HM_LENS, 4) == HM_RC_PLAIN, "release final: the Lens when it is not current: the plain release (arms it off)");
        CHECK(hm_release_final(4, HM_CH_EQUIP, 4, 4) == HM_RC_PLAIN, "release final: an Equip mark on the current mask still puts it on (the hidden one)");
        CHECK(hm_release_final(4, HM_CH_UNEQUIP, 4, 4) == HM_RC_MASK_OFF && hm_release_final(HM_LENS, HM_CH_EQUIP, HM_LENS, HM_LENS) == HM_RC_LENS_ON && hm_release_final(HM_LENS, HM_CH_UNEQUIP, HM_LENS, HM_LENS) == HM_RC_LENS_OFF,
              "release final: marked choices are carried out as before, on the current item too");
        CHECK(hm_release_final(2, HM_CH_UNEQUIP, 4, 4) == HM_RC_NOTHING, "release final: negative - a mark on another item is dropped, the current item is still nothing");
        CHECK(hm_release_final(2, HM_CH_UNEQUIP, 4, 3) == HM_RC_PLAIN, "release final: negative - a mark on another item, a different cursor item: plain");
        /* the looks: 0 normal, 1 light brown (armed, off after the release), 2 blue (worn after the release); cursor -1 = the live view */
#define LK(item, cur, shown, mk, ch, cursor) hm_tile_look(item, cur, shown, mk, ch, cursor)
        CHECK(LK(4, 4, 1, -1, 0, -1) == HM_LOOK_BLUE && LK(2, 4, 1, -1, 0, -1) == HM_LOOK_NORMAL, "look live: no mark, the worn current mask is blue, the others normal");
        CHECK(LK(4, 4, 0, -1, 0, -1) == HM_LOOK_BROWN && LK(2, 4, 0, -1, 0, -1) == HM_LOOK_NORMAL, "look live: no mark, the armed hidden mask is light brown");
        CHECK(LK(4, -1, 0, -1, 0, -1) == HM_LOOK_NORMAL && LK(HM_LENS, -2, 1, -1, 0, -1) == HM_LOOK_NORMAL, "look live: no record: all normal");
        CHECK(LK(HM_LENS, HM_LENS, 1, -1, 0, -1) == HM_LOOK_BLUE && LK(HM_LENS, HM_LENS, 0, -1, 0, -1) == HM_LOOK_BROWN, "look live: the Lens on is blue, armed off light brown");
        CHECK(LK(2, 4, 1, 2, HM_CH_EQUIP, -1) == HM_LOOK_BLUE && LK(4, 4, 1, 2, HM_CH_EQUIP, -1) == HM_LOOK_NORMAL, "look live: an Equip mark is blue and takes the blue from the worn one");
        CHECK(LK(4, 4, 1, 4, HM_CH_UNEQUIP, -1) == HM_LOOK_BROWN && LK(2, 4, 1, 2, HM_CH_UNEQUIP, -1) == HM_LOOK_BROWN && LK(4, 4, 1, 2, HM_CH_UNEQUIP, -1) == HM_LOOK_NORMAL,
              "look live: an Unequip mark is light brown, on the worn mask or another");
        CHECK(LK(HM_LENS, 4, 1, HM_LENS, HM_CH_EQUIP, -1) == HM_LOOK_BLUE && LK(HM_LENS, 4, 1, HM_LENS, HM_CH_UNEQUIP, -1) == HM_LOOK_BROWN, "look live: the marked Lens, Equip blue, Unequip light brown");
        CHECK(LK(4, 4, 0, 4, HM_CH_EQUIP, -1) == HM_LOOK_BLUE, "look live: an Equip mark on the armed hidden mask is blue");
        /* at the close (cursor = the item the release is on) */
        CHECK(LK(4, 4, 1, -1, 0, 4) == HM_LOOK_BLUE && LK(4, 4, 0, -1, 0, 4) == HM_LOOK_BROWN, "look close: a plain release on the current mask: nothing changes, worn blue, armed hidden light brown");
        CHECK(LK(HM_LENS, HM_LENS, 1, -1, 0, HM_LENS) == HM_LOOK_BLUE && LK(HM_LENS, HM_LENS, 0, -1, 0, HM_LENS) == HM_LOOK_BROWN, "look close: a plain release on the current Lens: Lens on blue, armed off light brown");
        CHECK(LK(2, 4, 1, -1, 0, 2) == HM_LOOK_BLUE && LK(4, 4, 1, -1, 0, 2) == HM_LOOK_NORMAL, "look close: a plain release on another mask: it is worn (blue), the old one normal");
        CHECK(LK(2, HM_LENS, 1, -1, 0, 2) == HM_LOOK_BLUE && LK(HM_LENS, HM_LENS, 1, -1, 0, 2) == HM_LOOK_NORMAL, "look close: a mask over the Lens on: the mask blue, the Lens normal");
        CHECK(LK(HM_LENS, 4, 1, -1, 0, HM_LENS) == HM_LOOK_BROWN && LK(4, 4, 1, -1, 0, HM_LENS) == HM_LOOK_NORMAL,
              "look close: a plain release on a Lens that is not on arms it off: light brown, not blue");
        CHECK(LK(HM_LENS, -1, 0, -1, 0, HM_LENS) == HM_LOOK_BROWN, "look close: a plain release on the Lens with no record: armed off, light brown");
        CHECK(LK(4, 4, 0, 4, HM_CH_EQUIP, 4) == HM_LOOK_BLUE, "look close: an Equip mark on the hidden current mask puts it on: blue");
        CHECK(LK(4, 4, 1, 4, HM_CH_UNEQUIP, 4) == HM_LOOK_BROWN && LK(2, 4, 1, 2, HM_CH_UNEQUIP, 2) == HM_LOOK_BROWN && LK(4, 4, 1, 2, HM_CH_UNEQUIP, 2) == HM_LOOK_NORMAL,
              "look close: an Unequip mark: the released mask armed hidden, light brown; the old worn one normal");
        CHECK(LK(HM_LENS, 4, 1, HM_LENS, HM_CH_EQUIP, HM_LENS) == HM_LOOK_BLUE && LK(HM_LENS, 4, 1, HM_LENS, HM_CH_UNEQUIP, HM_LENS) == HM_LOOK_BROWN && LK(4, 4, 1, HM_LENS, HM_CH_EQUIP, HM_LENS) == HM_LOOK_NORMAL,
              "look close: the Lens marked Equip is blue, Unequip light brown, the old mask normal");
        CHECK(LK(2, 4, 1, 4, HM_CH_UNEQUIP, 2) == HM_LOOK_BLUE && LK(4, 4, 1, 4, HM_CH_UNEQUIP, 2) == HM_LOOK_NORMAL, "look close: negative - a mark on another item than the release is dropped");
        CHECK(LK(-1, 4, 1, -1, 0, -1) == HM_LOOK_NORMAL && LK(-1, -1, 0, -1, 0, 4) == HM_LOOK_NORMAL, "look: negative - no item is normal");
        { /* every state, every cursor: at most one blue and one light brown; the looks match the release decision */
          int bad_one = 0, bad_agree = 0, rows = 0;
          for (int cur = -1; cur < HM_NTILE; cur++) for (int shown = 0; shown < 2; shown++) for (int mk = -1; mk < HM_NTILE; mk++) for (int ch = 0; ch < 2; ch++) for (int cursor = -1; cursor < HM_NTILE; cursor++) {
              int nb = 0, nr = 0, blue = -1, brown = -1;
              for (int it = 0; it < HM_NTILE; it++) { const int l = LK(it, cur, shown, mk, ch, cursor); if (l == HM_LOOK_BLUE) { nb++; blue = it; } if (l == HM_LOOK_BROWN) { nr++; brown = it; } }
              rows++;
              if (nb > 1 || nr > 1) bad_one++;
              if (cursor < 0) continue;
              const int rc = hm_release_final(mk, ch, cursor, cur);
              if (rc == HM_RC_NOTHING) { if (cur < 0 ? (nb || nr) : (shown ? (blue != cur || nr) : (brown != cur || nb))) bad_agree++; }
              else if (rc == HM_RC_LENS_ON) { if (blue != HM_LENS || nr) bad_agree++; }
              else if (rc == HM_RC_LENS_OFF || rc == HM_RC_MASK_OFF) { if (brown != cursor || nb) bad_agree++; }
              else if (cursor == HM_LENS) { if (brown != HM_LENS || nb) bad_agree++; }   /* a plain release on the Lens that is not current arms it off */
              else if (blue != cursor || nr) bad_agree++;   /* a plain release on a mask wears it */
          }
          CHECK(rows == (HM_NTILE + 1) * 2 * (HM_NTILE + 1) * 2 * (HM_NTILE + 1) && bad_one == 0, "looks: every state: at most one blue and at most one light brown");
          CHECK(bad_agree == 0, "looks: every state at a close agrees with the release decision"); }
#undef LK
        { /* a one-tile drawer: the glue now reads the record and sets the item there too; this is the chain it feeds (the glue itself has no host test) */
          int m, c;
          const int f = hm_first_choice(1, 1, 1);   /* the Lens alone, current and on */
          CHECK(f == HM_CH_UNEQUIP && hm_label_choice(-1, 0, HM_LENS, f) == HM_CH_UNEQUIP, "one tile: the Lens already on first shows Unequip, not Equip");
          hm_a_step(-1, 0, HM_LENS, f, &m, &c);
          CHECK(m == HM_LENS && c == HM_CH_UNEQUIP && hm_release_choice(m, c, HM_LENS) == HM_RC_LENS_OFF, "one tile: the first A marks the Lens Unequip, the release turns it off (reachable)");
          hm_a_step(m, c, HM_LENS, f, &m, &c);
          CHECK(c == HM_CH_EQUIP && hm_release_choice(m, c, HM_LENS) == HM_RC_LENS_ON, "one tile: a second A flips to Equip");
          const int g = hm_first_choice(1, 0, 0);   /* the Lens alone, off */
          hm_a_step(-1, 0, HM_LENS, g, &m, &c);
          CHECK(g == HM_CH_EQUIP && c == HM_CH_EQUIP && hm_release_choice(m, c, HM_LENS) == HM_RC_LENS_ON, "one tile: the Lens off first shows Equip, A keeps it, the release turns it on");
          const int h = hm_first_choice(0, 1, 1);   /* one mask alone, worn */
          hm_a_step(-1, 0, 4, h, &m, &c);
          CHECK(h == HM_CH_UNEQUIP && hm_release_choice(m, c, 4) == HM_RC_MASK_OFF, "one tile: a lone worn mask marks Unequip, the release arms it hidden");
          hm_a_step(-1, 0, -1, HM_CH_EQUIP, &m, &c);
          CHECK(hm_label_choice(-1, 0, -1, HM_CH_EQUIP) == HM_CH_EQUIP, "one tile: negative - no item (cur_item -1) never gets a mark of its own via the label"); }
        CHECK(hm_caption_tile(5, 1, 3, 12) == 3 && hm_caption_tile(0, 1, 7, 12) == 7, "caption tile: at an open the first caption names the tile the drawer opens on");
        CHECK(hm_caption_tile(5, 0, 3, 12) == 5 && hm_caption_tile(5, 1, -1, 12) == 5 && hm_caption_tile(5, 1, 12, 12) == 5,
              "caption tile: negative - a cursor move, no start tile, or one past the tile count keeps the game's index");
        CHECK(hm_prompt_holds(0x5000, 6, 0x5000, 6) && !hm_prompt_holds(0x5000, 5, 0x5000, 6) && !hm_prompt_holds(0x5008, 6, 0x5000, 6) && !hm_prompt_holds(0, 0, 0, 0),
              "prompt holds: pointer and length must both match; no wanted text never matches");
        CHECK(!hm_prompt_stale(HM_PR_BOTH, 1, 1) && hm_prompt_stale(HM_PR_BOTH, 0, 1) && hm_prompt_stale(HM_PR_BOTH, 1, 0) && hm_prompt_stale(HM_PR_BOTH, 0, 0) && !hm_prompt_stale(HM_PR_NONE, 0, 0),
              "prompt stale: both - set again when either box lost our text; nothing wanted is never stale");
        CHECK(!hm_prompt_stale(HM_PR_STICK, 1, 0) && hm_prompt_stale(HM_PR_STICK, 0, 0) && hm_prompt_stale(HM_PR_STICK, 0, 1),
              "prompt stale: stick alone - only the icon box matters, the label is the game's own");
        CHECK(hm_prompt_restored(0xE054) && !hm_prompt_restored(0xE055) && !hm_prompt_restored(0),
              "prompt restored: only the left stick confirms");
        CHECK(!hm_prompt_hide(1, 0xE054) && hm_prompt_hide(1, 0xE055) && hm_prompt_hide(1, 0) && !hm_prompt_hide(0, 0),
              "prompt hide: only after we touched the icon and the left stick is not confirmed");
    }
#endif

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

#if defined(HM_QUICK_TOGGLE) || defined(HHS_RUNTIME)   /* the close sound: the HSML builds only */
    /* another Quick Select drawer is open (R, Sync's L, the boots drawer): D-pad Up is the game's, whole press, no replay */
    CHECK(hm_gate(1, 0) == 1 && hm_gate(0, 0) == 0 && hm_gate(1, 1) == 0 && hm_gate(0, 1) == 0, "drawer guard: the gate is gameplay and no other drawer open");
    { reset(); uint32_t o = 0xFFFFFFFFu; int same = 1;
      for (int i = 0; i < 60; i++) { o = step(HM_UP | HM_STICKS, hm_gate(1, 1)); if (o != (HM_UP | HM_STICKS)) same = 0; }
      CHECK(same && s.phase == HM_PASS && s.opens == 0, "drawer guard: held Up with another drawer open passes untouched every frame, no open");
      for (int i = 0; i < 40; i++) { o = step(HM_UP, hm_gate(1, 1)); if (o != HM_UP) same = 0; }
      CHECK(same, "drawer guard: still untouched after a long hold (repeat reaches the game)");
      o = step(0, hm_gate(1, 1)); CHECK(o == 0 && s.phase == HM_IDLE, "drawer guard: the release is not turned into a replayed tap");
      for (int i = 0; i < 40; i++) { o = step(0, hm_gate(1, 1)); if (o != 0) same = 0; }
      CHECK(same && s.taps == 0, "drawer guard: no tap replayed after the release"); }
    { reset(); uint32_t o = 0;   /* a short press with another drawer open is not held back either (it would be hidden, then replayed, without the guard) */
      for (int i = 0; i < 3; i++) o = step(HM_UP, hm_gate(1, 1));
      CHECK(o == HM_UP, "drawer guard: a short press reaches the game at once");
      o = step(0, hm_gate(1, 1)); CHECK(o == 0 && s.taps == 0, "drawer guard: a short press release: nothing replayed"); }
    /* negative: the same press with no other drawer open is Masquerade's (hidden, then opens), so the guard bites */
    { reset(); uint32_t o = 0xFFFFFFFFu; for (int i = 0; i < 3; i++) o = step(HM_UP, hm_gate(1, 0));
      CHECK(!(o & HM_UP) && s.phase == HM_PENDING, "drawer guard (negative): without another drawer, Up is hidden as before");
      o = open_selector(); CHECK(s.phase == HM_OPEN && (o & HM_R), "drawer guard (negative): and the hold still opens the mask drawer"); }
    /* sticky flag: a drawer's close that no hook saw (cancel, Sync's own close) must not keep Up away from the mask drawer.
       The update runs once per pad (composite, children, stubs): the opening buttons are looked for across all calls, in time. */
    { const uint64_t W = 100000000ULL, F = 16000000ULL; uint64_t last = 0, t = F; int ok = 1;
      const uint32_t shoulders[] = { 1u << 12, 1u << 13, 1u << 14, 1u << 15, 1u << 17 };
      for (int i = 0; i < 5; i++) { last = 0; t += F; if (!hm_other_open(1, shoulders[i] | HM_UP, t, &last, W)) ok = 0; }
      CHECK(ok, "drawer guard: the flag stands while an opening button (L, R, ZL, ZR, D-pad Down) is held");
      last = 0; t = F; int kept = 1;   /* alternating pads: one carries L, the next only Up (and a stub carries 0), every frame, 2 s */
      for (int i = 0; i < 125; i++) { t += F; if (!hm_other_open(1, (1u << 13) | HM_UP, t, &last, W)) kept = 0;
        if (!hm_other_open(1, HM_UP, t, &last, W)) kept = 0; if (!hm_other_open(1, 0, t, &last, W)) kept = 0; }
      CHECK(kept, "drawer guard: pads without the button between pads with it do not drop the flag");
      int gone = 0; for (int i = 0; i < 10; i++) { t += F; if (!hm_other_open(1, HM_UP, t, &last, W)) { gone = 1; break; } }
      CHECK(gone, "drawer guard (sticky): the flag is dead once no pad had an opening button for 100 ms (cancel, then release)");
      CHECK(!hm_other_open(1, HM_UP | HM_B, t + 5 * F, &last, W) && !hm_other_open(1, 0, t + 50 * F, &last, W), "drawer guard (sticky): and stays dead");
      last = 0; CHECK(!hm_other_open(1, HM_UP, F, &last, W), "drawer guard (sticky): no opening button ever seen: no flag");
      last = 100 * F; CHECK(!hm_other_open(1, 0, 50 * F, &last, W), "drawer guard: a clock that went back (now < last) is not a fresh button, no wrap");
      last = 0; CHECK(!hm_other_open(0, 1u << 14, F, &last, W), "drawer guard: no flag, no other drawer");
      reset(); uint32_t o = 0xFFFFFFFFu; for (int i = 0; i < 3; i++) o = step(HM_UP, hm_gate(1, 0));
      CHECK(!(o & HM_UP) && s.phase == HM_PENDING, "drawer guard (sticky): a stuck flag after the shoulder is let go: Up is Masquerade's again");
      o = open_selector(); CHECK(s.phase == HM_OPEN && (o & HM_R), "drawer guard (sticky): and the hold opens the mask drawer"); }
    /* the close sound */
    CHECK(!hm_close_changed(3, 1, 3, 1, 0), "close sound: same mask, same shown state: unchanged");
    CHECK(hm_close_changed(3, 1, 4, 1, 0), "close sound: a different mask: changed");
    CHECK(hm_close_changed(3, 1, 3, 0, 0), "close sound: the same mask taken off: changed");
    CHECK(hm_close_changed(3, 0, 3, 1, 0), "close sound: the same mask put on: changed");
    CHECK(hm_close_changed(3, 1, 11, 0, 0), "close sound: the Lens armed: changed");
    CHECK(hm_close_changed(11, 1, 11, 1, 1), "close sound: a replayed tap with no record change: changed");
    CHECK(!hm_close_changed(-1, 0, -1, 0, 0), "close sound: nothing worn before and after: unchanged");
    CHECK(hm_close_local(0, 5, 7) == 7 && hm_close_local(0, 7, 7) == 7, "close local: unchanged gives w20");
    CHECK(hm_close_local(1, 5, 7) == 5, "close local: changed keeps a different local");
    CHECK(hm_close_local(1, 7, 7) != 7, "close local: changed with an equal local gives another value");
    CHECK(hm_close_local(1, 0, 0xFFFFFFFFu) == 0 && hm_close_local(1, 0xFFFFFFFFu, 0xFFFFFFFFu) != 0xFFFFFFFFu, "close local: edge values");
#endif

#ifdef HM_QUICK_TOGGLE
    /* the release sound (Quick Toggle): every row of hm_release_sound */
    { HmRelSound r;
      r = hm_release_sound(HM_RC_MASK_OFF, 4, 0, 1);   CHECK(r.act == HM_RS_SOUND && r.kind == HM_SND_MASK && r.before == 2, "release sound: Mask Unequip: the mask sound, state before 2");
      r = hm_release_sound(HM_RC_PLAIN, 4, 0, 1);      CHECK(r.act == HM_RS_SOUND && r.kind == HM_SND_MASK && r.before == 1, "release sound: a plain mask release (equips): mask, before 1");
      r = hm_release_sound(HM_RC_LENS_ON, HM_LENS, 0, 1);  CHECK(r.act == HM_RS_SOUND && r.kind == HM_SND_LENS && r.before == 1, "release sound: Lens Equip: Lens, before 1");
      r = hm_release_sound(HM_RC_LENS_OFF, HM_LENS, 0, 1); CHECK(r.act == HM_RS_SOUND && r.kind == HM_SND_LENS && r.before == 2, "release sound: Lens Unequip: Lens, before 2");
      r = hm_release_sound(HM_RC_PLAIN, HM_LENS, 0, 1);    CHECK(r.act == HM_RS_SOUND && r.kind == HM_SND_LENS && r.before == 2, "release sound: a plain release on the Lens: Lens, before 2");
      r = hm_release_sound(HM_RC_MASK_OFF, 4, 1, 1);   CHECK(r.act == HM_RS_PLAIN, "release sound: the A mark is the released item (A already sounded): plain close");
      r = hm_release_sound(HM_RC_LENS_OFF, HM_LENS, 1, 1); CHECK(r.act == HM_RS_PLAIN, "release sound: the Lens marked and released: plain close");
      r = hm_release_sound(HM_RC_MASK_OFF, 4, 0, 0);   CHECK(r.act == HM_RS_PLAIN, "release sound: nothing changed: plain close");
      r = hm_release_sound(HM_RC_NOTHING, 4, 0, 1);    CHECK(r.act == HM_RS_DOUBLE, "release sound: changed but the release carried nothing out: brief 01's double pop");
      r = hm_release_sound(HM_RC_PLAIN, -1, 0, 1);     CHECK(r.act == HM_RS_DOUBLE, "release sound: no released item: the double pop"); }
    /* the Lens's Equip label (the bytes the game's own text format takes) */
    { static const uint8_t game[] = { 'L','e','n','s' }, tail[] = " / Equip ";
      static const uint8_t on[9] = { 0x0e,0,0,3,0,2,0,3,0 }, off[9] = { 0x0e,0,0,3,0,2,0,0xff,0xff };
      uint8_t out[HM_PR_LENS_CAP]; uint8_t want[HM_PR_LENS_CAP]; uint32_t k = 0;
      memcpy(want + k, game, 4); k += 4; memcpy(want + k, tail, 9); k += 9; memcpy(want + k, on, 9); k += 9;
      memcpy(want + k, "Consumes magic.", 15); k += 15; memcpy(want + k, off, 9); k += 9; want[k++] = ' '; want[k++] = ' ';
      const int n = hm_prompt_lens_label(game, 4, out, sizeof out);
      CHECK(n == (int)k && !memcmp(out, want, k) && out[k] == 0, "lens label: game + ' / Equip ' + green on + 'Consumes magic.' + colour back + two spaces, zero after");
      uint8_t big[HM_PR_TEXT_MAX]; memset(big, 'x', sizeof big);
      CHECK(hm_prompt_lens_label(big, HM_PR_TEXT_MAX, out, HM_PR_TEXT_MAX + 45) == (int)(HM_PR_TEXT_MAX + 44) && hm_prompt_lens_label(big, HM_PR_TEXT_MAX, out, HM_PR_TEXT_MAX + 44) == -1 && HM_PR_LENS_CAP >= HM_PR_TEXT_MAX + 45,
            "lens label: the longest game text fits exactly; one byte less room refuses");
      CHECK(hm_prompt_lens_label(game, 0, out, sizeof out) == -1 && hm_prompt_lens_label(big, HM_PR_TEXT_MAX + 1, out, sizeof out) == -1 && hm_prompt_lens_label(game, 4, out, 40) == -1,
            "lens label: empty game text, too-long game text and a small buffer all refuse"); }
    /* the head slot bounce: when to hold the game's animate, when to fire, when to drop */
    { const int64_t S = 1000000000LL, ms = 1000000LL;
      CHECK(hm_hop_hold(S, S + 10 * ms, 1) == 1 && hm_hop_hold(S, S + 2000 * ms, 1) == 1, "hop hold: pending, 10 ms and exactly 2 s old, the item matches: hold");
      CHECK(hm_hop_hold(S, S + 2001 * ms, 1) == 0 && hm_hop_hold(0, S, 1) == 0 && hm_hop_hold(S, S + 10 * ms, 0) == 0 && hm_hop_hold(S, S - 1, 1) == 0,
            "hop hold: older than 2 s, nothing pending, another item, or a clock before the press: pass through");
      CHECK(hm_hop_step(0, S, 1) == HM_HOP_IDLE, "hop step: nothing due: idle");
      CHECK(hm_hop_step(S + 150 * ms, S + 100 * ms, 1) == HM_HOP_WAIT && hm_hop_step(S + 150 * ms, S + 100 * ms, 0) == HM_HOP_WAIT, "hop step: before the due time: wait");
      CHECK(hm_hop_step(S + 150 * ms, S + 150 * ms, 1) == HM_HOP_FIRE, "hop step: due and the guide part is back: fire");
      CHECK(hm_hop_step(S + 150 * ms, S + 200 * ms, 0) == HM_HOP_WAIT, "hop step: due, another guide part: wait");
      CHECK(hm_hop_step(S + 150 * ms, S + 150 * ms + 2000 * ms, 0) == HM_HOP_WAIT && hm_hop_step(S + 150 * ms, S + 150 * ms + 2001 * ms, 0) == HM_HOP_DROP,
            "hop step: due but never back: dropped after 2 s");
      CHECK(hm_hop_step(S + 150 * ms, S + 150 * ms + 3000 * ms, 1) == HM_HOP_DROP, "hop step: a match later than 2 s after due is dropped too"); }
#endif

    printf(fails ? "\n%d FAILED\n" : "\nall input checks passed\n", fails);
    return fails != 0;
}
