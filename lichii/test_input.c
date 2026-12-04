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
    /* amiibo masks (bits 8..10 of the listed word) come after the shop masks, in slot order; By Type = index order */
    {
        uint8_t out[11], by[11], t2[11]; int n;
        n = hm_type_order(0, out);
        CHECK(n == 0, "amiibo: nothing listed, nothing in the drawer");
        n = hm_type_order(0x7FFu, out);
        { const uint8_t want[11] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
          CHECK(n == 11 && !memcmp(out, want, 11), "amiibo: all eight shop masks, then Amiibo0, 1, 2"); }
        n = hm_type_order(hm_shop_listed(8, 0, -1, 0) | (1u << 10) | (1u << 8), out);
        { const uint8_t want[4] = { 1, 2, 8, 10 };
          CHECK(n == 4 && !memcmp(out, want, 4), "amiibo: shop masks per schedule, then the held amiibo masks in slot order"); }
        n = hm_type_order(1u << 9, out);
        CHECK(n == 1 && out[0] == 9, "amiibo: only the middle slot held, listed alone");
        n = hm_type_order(0x800u | 0xF800u, out);
        CHECK(n == 0, "amiibo: bits past slot 10 are not masks");
        /* By Recently Selected: picks (amiibo ones too) first, latest first, then the rest By Type */
        n = hm_type_order(0x2u | 0x4u | 0x100u | 0x400u, by);
        { const uint8_t pk[3] = { 10, 2, 7 };
          int k = hm_order_tiles(by, n, pk, 3, 1, t2);
          const uint8_t want[4] = { 10, 2, 1, 8 };
          CHECK(k == 4 && !memcmp(t2, want, 4), "amiibo: Recently Selected puts a picked amiibo mask first");
          k = hm_order_tiles(by, n, pk, 3, 0, t2);
          const uint8_t wt[4] = { 1, 2, 8, 10 };
          CHECK(k == 4 && !memcmp(t2, wt, 4), "amiibo: By Type ignores the picks, amiibo masks last"); }
        n = hm_type_order(0x7FFu, out);
        CHECK(n == 11 && hm_type_order(0x6FFu, out) == 10, "amiibo: negative - a missing amiibo mask leaves the list");
    }
    /* the tile plan (pure): the builder carries only the held shop mask and the first held amiibo mask */
    {
        HmTilePlan pl; int r;
        const uint64_t ent[2] = { 0x1000, 0x2000 }, rec[2] = { 0x9000, 0x9000 }, re[2] = { 0x1000, 0x2000 };
        const uint8_t rm[2] = { 3, 8 };
        const uint32_t all = 0x7FFu;   /* the shop offers every shop mask; all three amiibo masks held */
        r = hm_plan_tiles(ent, rec, 2, 11, 9, re, rm, 2, all, 0, 0, 0, &pl);
        { const uint8_t want[11] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
          const int8_t rl[11] = { -1, -1, -1, 0, -1, -1, -1, -1, 1, -1, -1 };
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
          const uint8_t want[11] = { 10, 8, 0, 1, 2, 3, 4, 5, 6, 7, 9 };
          const int8_t rl[11] = { -1, 1, -1, -1, -1, 0, -1, -1, -1, -1, -1 };
          (void)rl;
          CHECK(r == HM_PLAN_OK && pl.n == 11 && !memcmp(pl.order, want, 11) && pl.real[0] == -1 && pl.real[1] == 1 && pl.real[5] == 0,
                "plan: Recently Selected with amiibo picks: a cloned amiibo tile first, the real ones follow their masks"); }
        r = hm_plan_tiles(ent, rec, 2, 11, 9, re, rm, 2, all & ~0x700u, 0, 0, 0, &pl);
        CHECK(r == HM_PLAN_OK && pl.n == 9 && pl.order[8] == 8, "plan: no extra amiibo bits keeps only the real amiibo entry");
        r = hm_plan_tiles(ent, rec, 0, 11, 9, re, rm, 2, all, 0, 0, 0, &pl);
        CHECK(r == HM_PLAN_COUNT, "plan: no entries falls back");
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
