/* Hyrule Masquerade v1.3 - HSML edition (Longshot / Hookshot). Hyrule HUD Suite by PixelSage. MIT, see LICENSE and NOTICE.md.
 *
 * The released Lichii v1.0 (lichii/hm_module.c) is the reference: the same game
 * functions, the same decisions, the same input state machine (lichii/hm_input.c, compiled in unchanged). What differs is
 * only how it reaches the game:
 *   - Lichii patches instructions; HSML detours function starts and tells call sites apart by the caller's return address
 *     (x30) - every hook below is a "call" site of the game's own code, or a whole-function wrapper;
 *   - Lichii reads guest memory directly; here every read and write goes through hhs_u64/hhs_store* and every game call
 *     through hhs_call*; strings and buffers handed to the game live in guest memory (hhs_scratch, hhs_guest_copy).
 * Hold D-pad Up in gameplay: the game's own Quick Select opens as a mask drawer - one tile per mask the Happy Mask Shop has
 * unlocked (and the one held), each with its icon and its name, the cursor on the mask Link wears. Release after moving the
 * stick: that mask goes on, swapped into the single mask slot first if it is not the one held. B: cancel. Y (Square / X):
 * Mask On/Off, the game's own on/off at the drawer's close: the mask stays recorded, so the HUD mask icon stays (with no mask
 * recorded and one held, Y puts the held mask on). A pick is a swap like the Happy Mask Shop's: the picked shop mask is the
 * only one held afterwards (the other shop masks go back to the shop), and a hidden picked mask is put on. The drawer lists
 * what the shop itself offers (its own schedule). A tap of D-pad Up does nothing in gameplay (Mask On/Off is in the drawer);
 * in menus and events it is native.
 * Known: the Y guide in the drawer still reads "Sort". */
#include "hhs.h"
#include "hm_input.h"
#include <stdio.h>
#include <string.h>

/* the game's functions (main offsets; build e0f3ccfa, the same as the Lichii edition) */
enum {
    OWNED_COUNT = 0x5963E0, EQUIP_NAME = 0xA7ACD0, EQUIP_EVENT = 0x33AC230, ICON_REQUEST = 0xA73920,
    EQUIP_ARRAY = 0xA6F790,                        /* the container getter of array 1 (equipment) */
    SET_TRANSLATE = 0x20A3E0, SET_SCALE = 0xB29B20, SET_VISIBLE = 0x20AEA0,
    GAME_DATA_CELL = 0x4C7E180, GET_ENUM = 0x7E73D0,
    READ_EQUIPPED = 0xA7A860, MASK_VISIBLE = 0x2D04A0, CLEAR_MASK = 0x33A6A40, POUCH_STRUCT = 0x3BC0,
    POUCH_CELL = 0x4C7E0D0, PUSH_TO_POUCH = 0x110D570, ACTOR_INFO = 0x58ED10, ACTOR_POUCH_VALUE = 0x13FDD0,
    ITEM_ID = 0x33A6860, ITEM_USES_LABEL = 0x33A78C0, ITEM_LABEL = 0xA745F0, LABEL_DEFAULT = 0x4C7DAD0, STR_COPY = 0x2B5480,
    SET_FRAME = 0x2D2D90,                          /* (animation, float frame): Quick Toggle resets a drawer tile's icon frame */
    TEXT_INIT = 0xA66F70, TEXT_SET = 0xA6A950, TEXT_APPLY = 0xA67D30,
    OPEN_SETTER = 0x834960,                        /* the open check's last call: (object + 0x30, may open) */
    MASK_TOGGLE = 0x4B8420,                        /* the game's own mask on/off (no arguments; keeps the record) */
    REMOVE_FROM_POUCH = 0x33A4FA0,                 /* (pouch, &name, count, 0, 0, 0): the game's own add-or-remove action (Quick Toggle's swap) */
    GD_GET_BOOL = 0x20FD90, GD_GET_INT = 0x837070, /* GameData GetBool / GetInt: (manager, out, name hash) -> found */
};
/* the call sites' return addresses (guest; main + 0x80020000), as the generated detours see them */
#define RA(off) (HHS_MAIN + (uint64_t)(off))
#define MASK_MEMBER_HASH 0x300D8E63ULL
#define MASK_QUEST_HASH 0xEA010310ULL     /* the Happy Mask Shop quest (GameData enum; 3925934864) */
#define ICON_SCALE 0.62379748f
#define ICON_X 6.5143161f
#define ICON_Y -5.4285407f

/* the game's own (lifted) functions this file calls through to: the generated site table makes each one the mod's
   trampoline (a64_lookup returns this mod's orig for a hooked function, so a call never comes back into the detour) */
void f_8038a220(Ctx *c);   /* the controller update */
void f_833ab4c0(Ctx *c);   /* the UI manager update's callee */
void f_80a8f730(Ctx *c);   /* the list builder's container getter */
void f_80a8ef20(Ctx *c);   /* the entry getter */
void f_805b6af0(Ctx *c);   /* the list filter */
void f_80a8f690(Ctx *c);   /* the screen's array getter */
void f_81231c00(Ctx *c);   /* the shortcut assignment */
void f_80a95ef0(Ctx *c);   /* the slot setup (icon) */
void f_8022fd90(Ctx *c);   /* GameData GetBool (the sort setting) */
void f_851048a0(Ctx *c);   /* the list builder's unlock */
void f_833e8f50(Ctx *c);   /* the name refresh */
void f_83794350(Ctx *c);   /* the slide's set-selection */
void f_8331efa0(Ctx *c);   /* the Quick Select open check */
void f_80a8e0d0(Ctx *c);   /* the list builder (kind) */

#ifdef HM_QUICK_TOGGLE
#define NMASK 11   /* mask indices: 0..7 the shop masks, 8..10 the amiibo masks (listed only when held) */
#define MASK_W 25
#else
#define NMASK 8
#define MASK_W 24
#endif
static const char masks[NMASK][MASK_W] = {
    "Armor_Child_Mask_Keaton", "Armor_Child_Mask_Skull", "Armor_Child_Mask_Spooky", "Armor_Child_Mask_Bunny",
    "Armor_Child_Mask_Goron", "Armor_Child_Mask_Zora", "Armor_Child_Mask_Gerudo", "Armor_Child_Mask_Truth",
#ifdef HM_QUICK_TOGGLE
    "Armor_Child_Mask_Amiibo0", "Armor_Child_Mask_Amiibo1", "Armor_Child_Mask_Amiibo2",
#endif
};
static const uint32_t quest_steps[19] = {
    0x57b849f0, 0x17bfaa46, 0x60c72303, 0x08afca92, 0xeb62add9, 0x0e5afad8, 0x129d5e69, 0x99929480, 0x6f917dfe, 0x27f660fe,
    0xb2f4850c, 0x0b956482, 0x5cde171f, 0x21d6fa38, 0x57867810, 0x93fac001, 0xee867c27, 0xa594ed54, 0x4c0a63f4,
};

static HmInput input;
static volatile LONG gate_open, mask_mode, quest_step1, held_listed1, tile_count, icon_idx1, toggle_last1;
static volatile uint64_t mask_screen, input_ctl, last_pouch;
#ifdef HM_QUICK_TOGGLE
static uint8_t tile_mask[NMASK];
static uint64_t real_ent[NMASK];   /* the masks the list filter saw held in this build: the entry it was given, and which mask */
static uint8_t real_m[NMASK];
static uint32_t nreal;
static void note_real(int m, uint64_t ent) {
    for (uint32_t k = 0; k < nreal; k++) if (real_m[k] == (uint8_t)m) { real_ent[k] = ent; return; }
    if (nreal < NMASK) { real_ent[nreal] = ent; real_m[nreal++] = (uint8_t)m; }
}
#else
static uint8_t tile_mask[8];
#endif
#ifdef HM_QUICK_TOGGLE
static volatile LONG sort_recent;  /* the game's Sort setting read for the open drawer: 1 = By Recently Selected */
static uint8_t picks[NMASK];         /* the drawer's own pick list, latest first; lives until the game closes. Written in hm_assign, read in
                                      hm_tiles, maybe on different threads: a torn read can only reorder or duplicate (hm_order_tiles bounds
                                      npicks and dedupes), never break memory safety, so no lock. */
static uint32_t npicks;
static void note_pick(int m) {
    uint32_t at = npicks;
    for (uint32_t i = 0; i < npicks; i++) if (picks[i] == (uint8_t)m) { at = i; break; }
    if (at == npicks) { if (npicks < sizeof picks) npicks++; else at = npicks - 1; }
    for (uint32_t i = at; i > 0; i--) picks[i] = picks[i - 1];
    picks[0] = (uint8_t)m;
}
#endif
static uint32_t list_logged_open, sort_logged, count_logged, focus_logged;
static volatile LONG logs;
static uint64_t g_text_pane;       /* guest "T_Text_00" */
static volatile LONG build_kind;   /* the open check's list kind (w20), passed to the builder */
static uint64_t styled[16];        /* slots drawn as a mask frame: a stock slot again in the item menu */

static int plausible(uint64_t p) { return p >= 0x10000 && !(p & 7); }
static void mlog(const char *fmt, const char *s) {
    if (InterlockedIncrement(&logs) > 300) return;
    char b[160]; snprintf(b, sizeof b, fmt, s ? s : ""); hos_log("[masquerade] %s", b);
}
static int masq_on(void) {
    static int on = -1;
    if (on < 0) {
        on = hhs_env_on("HOS_HHS_MASQUERADE");
        if (on) {
            g_text_pane = hhs_guest_copy("T_Text_00");
#ifdef HM_QUICK_TOGGLE
            hos_log("[masquerade] v1.3 Quick Toggle + Amiibo ready (HSML edition): tap D-pad Up for mask on/off, hold for masks");
#else
            hos_log("[masquerade] v1.3 ready (HSML edition): hold D-pad Up for masks");
#endif
        }
        else hos_log("[masquerade] off (HOS_HHS_MASQUERADE=0)");
    }
    return on;
}

/* the mask index of a guest string, -1 when none */
static int mask_of(uint64_t str) {
    if (str < 0x10000) return -1;
    for (int m = 0; m < NMASK; m++) {
        const char *n = masks[m]; int i = 0;
        for (; n[i]; i++) if ((char)hhs_u8(str + i) != n[i]) break;
        if (!n[i] && !hhs_u8(str + i)) return m;
    }
    return -1;
}
/* a game string object {char *, capacity, chars} at guest address o (0x50 bytes) */
static uint64_t str_obj(uint64_t o, const char *s, const char *suffix) {
    char t[64]; snprintf(t, sizeof t, "%s%s", s, suffix ? suffix : "");
    hhs_store64(o, o + 0x0c); hhs_store32(o + 8, 0x40);
    for (size_t i = 0; i <= strlen(t) && i < 0x40; i++) hhs_store8(o + 0x0c + i, (uint8_t)t[i]);
    hhs_store8(o + 0x0c + 0x3f, 0);
    return o;
}
static int owned(Ctx *c, uint64_t pouch, uint64_t s, int m) {
    return (int32_t)(uint32_t)hhs_call5(c, OWNED_COUNT, pouch, str_obj(s, masks[m], 0), 1, 0, 0) >= 1;
}

/* ---- the shop quest ---------------------------------------------------------------------------------------------------- */
static int read_quest(Ctx *c, uint64_t s) {
    const uint64_t cell = hhs_u64(HHS_M(GAME_DATA_CELL)), mgr = plausible(cell) ? hhs_u64(cell) : 0;
    if (!plausible(mgr)) return -1;
    hhs_store32(s, 0);
    hhs_call5(c, GET_ENUM, mgr, s, MASK_QUEST_HASH, 0, 0);
    const uint32_t v = hhs_u32(s);
    for (int i = 0; i < 19; i++) if (quest_steps[i] == v) return i;
    return -1;
}
#ifdef HM_QUICK_TOGGLE
static volatile LONG amiibo_obtained;   /* bits 8..10: the game's IsGet flag is true (read at each list build) */
#endif
static volatile LONG shop_open;   /* the masks the Happy Mask Shop itself offers now (bit per mask), read at each list build */
/* a GameData value by name hash (s: 16 bytes of scratch); 0 = not read */
static int read_gd(Ctx *c, uint64_t s, uint64_t fn, uint32_t hash, uint32_t *v) {
    const uint64_t cell = hhs_u64(HHS_M(GAME_DATA_CELL)), mgr = plausible(cell) ? hhs_u64(cell) : 0;
    if (!plausible(mgr)) return 0;
    hhs_store64(s, 0);
    if (!(hhs_call5(c, fn, mgr, s, hash, 0, 0) & 1)) return 0;
    *v = hhs_u32(s);
    return 1;
}
static int unlocked(int m) { return (int)((shop_open >> m) & 1); }

/* ---- input: the controller update (call main+0x36A1D4) ----------------------------------------------------------------
   The game updates the controller first: its held word [ctl+0x114] (from the pad, stick bits ORed in), then pressed [+8]
   = held & ~prev and released [+0xC] = prev & ~held, prev being what [+0x114] held before - Masquerade's output of the
   frame before. Then the held word goes through the Lichii state machine, and pressed / released are made again from it;
   the hidden bits leave the repeat word [+0x10] too. Every reader after this call sees what the Lichii patch produced. */
void hm_input_update(Ctx *c) {
    const uint64_t ctl = c->x[0];
    const uint32_t prev = plausible(ctl) ? hhs_u32(ctl + 0x114) : 0;
    f_8038a220(c);
    if (!masq_on() || !plausible(ctl)) return;
    if (hhs_u8(ctl + 0x139) & 1) return;   /* the update's early exit: nothing was read this frame (Lichii's hook is past it) */
    if (input.phase != HM_IDLE && input_ctl && ctl != input_ctl) return;   /* another controller: untouched */
#ifdef HM_QUICK_TOGGLE
    if (hm_up_not_new(&input, hhs_u32(ctl + 0x114), prev)) return;   /* Up carried over from the update before: a derived controller's copy, not a press */
#endif
    input_ctl = ctl;
    const HmInput was = input;
    const uint32_t held = hhs_u32(ctl + 0x114);
    const uint32_t out = hm_input_step(&input, held, (uint64_t)hos_now_ns(), 200000000ULL, (int)gate_open);
    if (out != held) {
        hhs_store32(ctl + 0x114, out);
        hhs_store32(ctl + 0x08, out & ~prev);
        hhs_store32(ctl + 0x0C, prev & ~out);
        hhs_store32(ctl + 0x10, hhs_u32(ctl + 0x10) & ~(held & ~out));
    }
    if (input.opens != was.opens) mlog("D-pad Up held: opening the mask drawer%s", "");
    if (input.cancels != was.cancels) mlog("B: cancelled%s", "");
    if (input.toggles != was.toggles) mlog("Y: Mask On/Off%s", "");
}

#ifdef HM_QUICK_TOGGLE
static void qt_tick(Ctx *c);
#endif

/* ---- the gameplay gate: the UI manager update (call main+0x340A4B4) ---------------------------------------------------- */
void hm_ui(Ctx *c) {
    if (masq_on()) {
        const uint64_t screens = hhs_screens();
        InterlockedExchange(&gate_open, screens && hhs_hud_visible(c, screens) ? 1 : 0);
    }
    f_833ab4c0(c);
#ifdef HM_QUICK_TOGGLE
    if (masq_on()) qt_tick(c);
#endif
}

/* ---- the list builder in mask mode --------------------------------------------------------------------------------------- */
void hm_container(Ctx *c) {   /* call main+0xA6E150 */
    if (!masq_on()) { f_80a8f730(c); return; }
    const LONG was = mask_mode;
    InterlockedExchange(&mask_mode, input.phase == HM_OPEN || input.phase == HM_CANCELLED);
    if (mask_mode) {
        uint64_t sp0;
        const uint64_t s = hhs_scratch(c, &sp0, 0x100);
        InterlockedExchange(&quest_step1, s ? read_quest(c, s) + 1 : 0);
        {   /* the shop's own schedule (shop-rule.md): the quest step, the Keaton gate flag, the Truth hand-over scene, the owed shelf */
            uint32_t v = 0, flags = 0; int32_t owed = -1;
            if (s) {
                if (read_gd(c, s + 0x10, GD_GET_BOOL, 0x19898D14u, &v) && (v & 0xFF)) flags |= HM_SHOP_KEATON_OPEN;
                if (read_gd(c, s + 0x10, GD_GET_BOOL, 3306404271u, &v) && (v & 0xFF)) flags |= HM_SHOP_TRUTH_DEMO;
                if (read_gd(c, s + 0x10, GD_GET_INT, 3472691999u, &v)) owed = (int32_t)v;
            }
            LONG open = s ? (LONG)hm_shop_listed((int)quest_step1 - 1, flags, owed, 0) : 0;
#ifdef HM_QUICK_TOGGLE
            const uint64_t pc = hhs_u64(HHS_M(POUCH_CELL)), pouch = plausible(pc) ? hhs_u64(pc) : 0;
            /* an amiibo mask is listed when held (the builder's own entries carry only the first) or when the game marked it obtained (IsGet) */
            uint32_t held_a = 0, got_a = 0;
            if (s) {
                static const uint32_t isget[3] = { HM_ISGET_AMIIBO0, HM_ISGET_AMIIBO1, HM_ISGET_AMIIBO2 };
                for (int m = 8; m < NMASK; m++) {
                    if (plausible(pouch) && owned(c, pouch, s + 0x20, m)) held_a |= 1u << m;
                    if (read_gd(c, s + 0x10, GD_GET_BOOL, isget[m - 8], &v) && (v & 0xFF)) got_a |= 1u << m;
                }
            }
            InterlockedExchange(&amiibo_obtained, (LONG)got_a);
            open |= (LONG)hm_amiibo_listed(held_a, got_a);
#endif
            InterlockedExchange(&shop_open, open);
        }
        hhs_scratch_end(c, sp0);
        InterlockedExchange(&held_listed1, 0); InterlockedExchange(&tile_count, 0); InterlockedExchange(&icon_idx1, 0);
#ifdef HM_QUICK_TOGGLE
        nreal = 0;
#endif
        if (list_logged_open != input.opens + 1) {
            list_logged_open = input.opens + 1;
            char q[16]; snprintf(q, sizeof q, "%d", (int)quest_step1 - 1);
            mlog("list build: masks (shop quest step %s)", q);
        }
        /* the call goes on first (Hyrule Armory Sync's handler, later in HSML's chain, keeps its mode right: in the Lichii
           builds its call-site patch ran before this one), then the equipment array's container takes its place */
        const uint64_t a[8] = { c->x[0], c->x[1], c->x[2], c->x[3], c->x[4], c->x[5], c->x[6], c->x[7] };
        f_80a8f730(c);
        c->x[0] = hhs_call8(c, EQUIP_ARRAY, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
        return;
    }
    if (was) mlog("list build: items%s", "");
    f_80a8f730(c);
}
void hm_entry(Ctx *c) {   /* call main+0xA6E1B8 */
    if (masq_on() && mask_mode) c->x[1] = 1;
    f_80a8ef20(c);
}
void hm_filter(Ctx *c) {   /* call main+0xA6E1E4: (pouch, name object, slot, entry, age) -> list it */
    if (!masq_on() || !mask_mode) { f_805b6af0(c); return; }
    const uint64_t obj = c->x[1], str = plausible(obj) ? hhs_u64(obj) : 0;
    const int m = mask_of(str);
    uint64_t list = 0;
#ifdef HM_QUICK_TOGGLE
    const uint64_t entry = c->x[3];
#endif
    if (m >= 0) {
        last_pouch = c->x[0];
        const int own = (int32_t)(uint32_t)hhs_call5(c, OWNED_COUNT, c->x[0], obj, 1, 0, 0) >= 1;
        list = own || unlocked(m);   /* an amiibo mask the game marked obtained is in shop_open; the builder only shows held ones to this filter */
#ifdef HM_QUICK_TOGGLE
        if (own) { if (m < 8) InterlockedExchange(&held_listed1, m + 1); note_real(m, entry); }
#else
        if (own) InterlockedExchange(&held_listed1, m + 1);
#endif
    }
    c->x[0] = list;
}
void hm_sort(Ctx *c) {   /* call main+0xA6E174: the builder's sort-setting read */
    if (masq_on() && mask_mode) {
#ifdef HM_QUICK_TOGGLE
        /* the game's own setting is read (Y flips it); the builder still gets By Type, and hm_tiles orders the tiles by the pick list */
        const uint64_t out = c->x[1];   /* GetBool's slow path can clobber x1: keep the out pointer */
        f_8022fd90(c);
        sort_recent = (c->x[0] & 1) && (hhs_u8(out) & 1);
        if (sort_logged != input.opens + 1) { sort_logged = input.opens + 1; mlog("sort: setting read for the mask list%s", ""); }
#else
        if (sort_logged != input.opens + 1) { sort_logged = input.opens + 1; mlog("sort: normal type order for the mask list%s", ""); }
#endif
        c->x[0] = 0;
        return;
    }
    f_8022fd90(c);
}
/* call main+0xA6E254 (the builder's unlock, its lock still held; x19 = the builder): one tile per unlocked mask, in the
   shop's order, the held mask's real entry at its own place; each other tile a free-list node holding a copy of the held
   entry's record (as Armory Sync adds its Unequip blanks). Then the unlock (and Sync's own handler, chained). */
#ifdef HM_QUICK_TOGGLE
/* Quick Toggle's tiles. The builder holds one real entry per held mask (a shop mask, and any amiibo masks); the drawer lists the
   shop masks the shop offers, the one held, and the amiibo masks held, in By Type order (shop order, then amiibo slots) or by the
   pick list. Each real entry stays at its own mask's place (found by the entry the filter was given for it, else by call order);
   every other tile is a free-list node holding a copy of a real entry's record. If a real entry can't be told or the nodes run
   out, nothing is changed and the game's own list stands. */
static void qt_tiles(Ctx *c) {
    static const char *const why[] = { "", "entry count", "an entry not told", "capacity", "fewer tiles than entries", "too few spare nodes" };
    const uint64_t b = c->x[19], v = b + 0x498;
    const uint32_t count = hhs_u32(v), cap = hhs_u32(v + 4);
    const uint64_t entries = hhs_u64(v + 8);
    if (count < 1 || count > NMASK || !plausible(entries)) return;
    uint64_t ent[NMASK], rec[NMASK], nodes[NMASK];
    for (uint32_t j = 0; j < count; j++) { ent[j] = hhs_u64(entries + j * 8ULL); rec[j] = plausible(ent[j]) ? hhs_u64(ent[j]) : 0; }
    uint32_t got = 0;
    uint64_t node = hhs_u64(v + 0x10);
    while (got < NMASK && plausible(node)) { nodes[got++] = node; node = hhs_u64(node); }
    HmTilePlan p;
    const int r = hm_plan_tiles(ent, rec, count, cap, got, real_ent, real_m, nreal, (uint32_t)shop_open, sort_recent, picks, (int)npicks, &p);
    if (r != HM_PLAN_OK) { mlog("tiles: the game's list stays (%s)", why[r]); return; }
    const uint64_t record = hhs_u64(ent[0]);
    uint32_t used = 0;
    for (int i = 0; i < p.n; i++) {
        if (p.real[i] >= 0) hhs_store64(entries + i * 8ULL, ent[p.real[i]]);
        else { hhs_store64(nodes[used], record); hhs_store64(entries + i * 8ULL, nodes[used]); used++; }
        tile_mask[i] = p.order[i];
    }
    hhs_store64(v + 0x10, used < got ? nodes[used] : node);
    hhs_store32(v, (uint32_t)p.n);
    InterlockedExchange(&tile_count, (LONG)p.n);
    char t[16]; snprintf(t, sizeof t, "%d", p.n);
    mlog("tiles: the drawer shows %s masks", t);
}
#endif
void hm_tiles(Ctx *c) {
    if (masq_on() && mask_mode) {
#ifdef HM_QUICK_TOGGLE
        qt_tiles(c);
#else
        const uint64_t b = c->x[19], v = b + 0x498;
        const uint32_t count = hhs_u32(v), cap = hhs_u32(v + 4);
        const uint64_t entries = hhs_u64(v + 8);
        const int held = (int)held_listed1 - 1;
        if (count == 1 && held >= 0 && plausible(entries)) {
            uint8_t order[8]; uint32_t n = 0;
            for (int m = 0; m < 8; m++) if (m == held || unlocked(m)) order[n++] = (uint8_t)m;
            if (n > cap) n = cap;
            uint64_t nodes[8]; uint32_t got = 0;
            uint64_t node = hhs_u64(v + 0x10);
            while (got + 1 < n && plausible(node)) { nodes[got++] = node; node = hhs_u64(node); }
            if (got + 1 < n) n = got + 1;
            const uint64_t real = hhs_u64(entries), record = hhs_u64(real);
            uint32_t used = 0;
            for (uint32_t i = 0; i < n; i++) {
                if (order[i] == (uint8_t)held) hhs_store64(entries + i * 8ULL, real);
                else { hhs_store64(nodes[used], record); hhs_store64(entries + i * 8ULL, nodes[used]); used++; }
                tile_mask[i] = order[i];
            }
            hhs_store64(v + 0x10, node);
            hhs_store32(v, n);
            InterlockedExchange(&tile_count, (LONG)n);
            char t[16]; snprintf(t, sizeof t, "%u", n);
            mlog("tiles: the drawer shows %s masks", t);
        } else if (count == 1 && held >= 0) { tile_mask[0] = (uint8_t)held; InterlockedExchange(&tile_count, 1); }
#endif
    }
    f_851048a0(c);
}

/* the list build inside the open check (call main+0x32FF000; x1 = the list kind): noted for the open check */
void hm_build(Ctx *c) {
    InterlockedExchange(&build_kind, (LONG)(uint32_t)c->x[1]);
    f_80a8e0d0(c);
}
/* the open check (whole function, main+0x32FEFA0): it builds the list, then lets the Quick Select open only for more than
   one entry (kinds 0..2). A mask drawer of one mask opens too (Mask On/Off is useful with one): the check's last call is made
   again with "may open". The build runs inside the check, so mask mode is known after it. */
int hm_open_check(Ctx *c) {
    if (!masq_on()) return 0;
    const uint64_t obj = c->x[0];
    f_8331efa0(c);
    if (!mask_mode || (uint32_t)build_kind > 2 || !plausible(obj)) return 1;
    const uint64_t pc = hhs_u64(HHS_M(POUCH_CELL)), b = plausible(pc) ? hhs_u64(pc) : 0;
    if (plausible(b) && hhs_u32(b + 0x498) == 1) {
        hhs_call(c, OPEN_SETTER, obj + 0x30, 1);
        if (count_logged != input.opens + 1) { count_logged = input.opens + 1; mlog("open check: one mask listed, opening anyway%s", ""); }
    }
    return 1;
}

/* ---- the Quick Select screen ---------------------------------------------------------------------------------------------- */
void hm_array(Ctx *c) {   /* calls main+0x33C8C90 (open), 0x33C8F88, 0x33C9EB8, 0x33CA16C (the tile setup) -> 0xA6F690 */
    if (masq_on()) {
        const uint64_t lr = c->x[30];
        if (lr == RA(0x33CA170)) InterlockedExchange(&icon_idx1, plausible(c->x[20]) ? (LONG)hhs_u32(c->x[20]) + 1 : 0);
        if (mask_mode) {
            c->x[1] = 1;
            if (lr == RA(0x33C8C94)) mask_screen = c->x[19];
        } else if (lr == RA(0x33C8C94)) mask_screen = 0;
    }
    f_80a8f690(c);
}

/* the mask Link has set (index 0..7 a shop mask, 8..10 an amiibo mask, -1 none, -2 unreadable, -3 not one of ours) and whether it is shown */
static int current_mask(Ctx *c, uint64_t pouch, uint64_t s, int *shown) {
    const uint64_t cell = hhs_u64(HHS_M(GAME_DATA_CELL)), gd = plausible(cell) ? hhs_u64(cell) : 0;
    *shown = 0;
    if (!plausible(gd) || !plausible(pouch)) return -2;
    hhs_store64(s, 0);
    if (!(hhs_call5(c, READ_EQUIPPED, gd, s, pouch + POUCH_STRUCT, MASK_MEMBER_HASH, 0) & 1)) return -2;
    *shown = (int)(hhs_call(c, MASK_VISIBLE, pouch, 9) & 1);
    const uint64_t ptr = hhs_u64(s);
    if (ptr < 0x10000 || !hhs_u8(ptr)) return -1;
    const int m = mask_of(ptr);
    return m >= 0 ? m : -3;
}
/* PushToPouch as the game's own node: (pouch, &name, the actor's pouch value, count 1, 8, 0, 0, 0, stack byte 0). The ninth
   argument is the byte at the callee's stack pointer: the first byte of this hook's scratch, kept zero. */
static int push_mask(Ctx *c, uint64_t pouch, uint64_t s, int m) {
    const uint64_t name = str_obj(s + 0x20, masks[m], 0);
    const uint64_t info = hhs_call(c, ACTOR_INFO, name, 0);
    if (!plausible(info)) { mlog("swap: no actor data for %s", masks[m]); return 0; }
    hhs_store32(s + 0x80, 0);
    if (!(hhs_call(c, ACTOR_POUCH_VALUE, s + 0x80, info + 0x70) & 1)) { mlog("swap: no pouch value for %s", masks[m]); return 0; }
    const uint32_t value = hhs_u32(s + 0x80);
    hhs_store64(s, 0); hhs_store64(s + 8, 0);   /* (the stack byte) */
    hhs_call8(c, PUSH_TO_POUCH, pouch, str_obj(s + 0x20, masks[m], 0), value, 1, 8, 0, 0, 0);
    const int ok = owned(c, pouch, s + 0x20, m);
    mlog(ok ? "swap: %s is in the mask slot" : "swap: %s did not take", masks[m]);
    return ok;
}
static void mask_toggle(Ctx *c, uint64_t pouch, uint64_t s) {
    int shown = 0, m = current_mask(c, pouch, s + 0x90, &shown);
    if (m == -2) { mlog("Mask On/Off: the current mask could not be read%s", ""); return; }
    if (m == -3) { mlog("Mask On/Off: the current item is not one of the eight masks%s", ""); return; }
#ifdef HM_QUICK_TOGGLE
    if (m < 0) { mlog("Mask On/Off: no mask set yet%s", ""); return; }
    hhs_call(c, MASK_TOGGLE, 0, 0);   /* the game's own on/off: the record stays, so the HUD icon stays */
    mlog(shown ? "Mask On/Off: took off the mask%s" : "Mask On/Off: put on the mask%s", "");
    return;
#else
    /* Standard: the game's own on/off keeps the record, so the HUD icon stays */
    if (m >= 0) {
        hhs_call(c, MASK_TOGGLE, 0, 0);
        mlog(shown ? "Mask On/Off: took off %s" : "Mask On/Off: put on %s", masks[m]);
        return;
    }
    {   /* nothing recorded (a save the old Y hit): the mask held, if any, is put on and recorded */
        int h = (int)held_listed1 - 1;
        for (int o = 0; h < 0 && o < 8; o++) if (owned(c, pouch, s + 0x20, o)) h = o;
        if (h < 0) { mlog("Mask On/Off: no mask set yet%s", ""); return; }
        hhs_call5(c, EQUIP_NAME, pouch, str_obj(s + 0x20, masks[h], 0), 3, 0, 0);
        hhs_call5(c, EQUIP_EVENT, pouch, str_obj(s + 0x20, masks[h], 0), 1, 0, 0);
        int sh = 0;
        if (current_mask(c, pouch, s + 0x90, &sh) == h && !sh) hhs_call(c, MASK_TOGGLE, 0, 0);   /* it reads hidden: on */
        mlog("Mask On/Off: no mask recorded, put on %s", masks[h]);
        return;
    }
#endif
}
void hm_assign(Ctx *c) {   /* calls main+0x33C8ED4 (open), 0x33C9AB4 (close) -> 0x1211C00 */
    const uint64_t screen = c->x[19], lr = c->x[30];
    if (!masq_on() || !mask_screen || screen != mask_screen) { f_81231c00(c); return; }
    if (lr == RA(0x33C8ED8)) { mlog("blocked the open-time item assignment%s", ""); return; }
    const uint64_t pouch = c->x[0];
    uint64_t sp0; const uint64_t s = hhs_scratch(c, &sp0, 0x100);
    if (!s) { hhs_scratch_end(c, sp0); return; }
    if (input.toggle_req) { input.toggle_req = 0; input.equip_ok = 0; mask_toggle(c, pouch, s); hhs_scratch_end(c, sp0); return; }
    if (!input.equip_ok) { mlog("closed: nothing equipped (cancelled, Mask On/Off, or not aimed)%s", ""); hhs_scratch_end(c, sp0); return; }
    input.equip_ok = 0;
    const uint64_t slide = hhs_u64(screen + 0x68);
    const uint32_t sel = plausible(slide) ? hhs_u32(slide + 0x4c) : 8;
    const int m = sel < (uint32_t)tile_count ? tile_mask[sel] : mask_of(hhs_u64(screen + 0x2b0));
    if (m < 0 || !plausible(pouch)) { mlog("closed without a mask selected%s", ""); hhs_scratch_end(c, sp0); return; }
    int own = owned(c, pouch, s + 0x20, m);
    if (!own && !unlocked(m)) { mlog("not equipped: %s is not owned or unlocked", masks[m]); hhs_scratch_end(c, sp0); return; }
    if (!own && !push_mask(c, pouch, s, m)) { hhs_scratch_end(c, sp0); return; }
    hhs_call5(c, EQUIP_NAME, pouch, str_obj(s + 0x20, masks[m], 0), 3, 0, 0);
    hhs_call5(c, EQUIP_EVENT, pouch, str_obj(s + 0x20, masks[m], 0), 1, 0, 0);
    mlog("equipped %s", masks[m]);
#ifdef HM_QUICK_TOGGLE
    note_pick(m);
#endif
    for (int o = 0; o < 8 && m < 8; o++) {   /* a shop pick is a shop swap: every other shop mask held goes back (amiibo masks untouched) */
        if (o == m) continue;
        const int32_t n = (int32_t)(uint32_t)hhs_call5(c, OWNED_COUNT, pouch, str_obj(s + 0x20, masks[o], 0), 1, 0, 0);
        if (n < 1) continue;
        hhs_call8(c, REMOVE_FROM_POUCH, pouch, str_obj(s + 0x20, masks[o], 0), (uint64_t)n, 0, 0, 0, 0, 0);
        mlog("swap: returned %s to the shop", masks[o]);
    }
#ifdef HM_QUICK_TOGGLE
    if (m >= 8) {   /* an amiibo pick holds exactly one amiibo mask: every other one held and obtained (IsGet) goes out; one not obtained stays */
        uint32_t held_a = 0;
        for (int o = 8; o < NMASK; o++) if (owned(c, pouch, s + 0x20, o)) held_a |= 1u << o;
        const uint32_t out = hm_amiibo_returns(m, held_a, (uint32_t)amiibo_obtained);
        for (int o = 8; o < NMASK; o++) {
            if (!(out >> o & 1)) continue;
            const int32_t n = (int32_t)(uint32_t)hhs_call5(c, OWNED_COUNT, pouch, str_obj(s + 0x20, masks[o], 0), 1, 0, 0);
            if (n < 1) continue;
            hhs_call8(c, REMOVE_FROM_POUCH, pouch, str_obj(s + 0x20, masks[o], 0), (uint64_t)n, 0, 0, 0, 0, 0);
            mlog("swap: took out %s", masks[o]);
        }
    }
#endif
    {   /* a pick puts the mask on, even if the record was hidden before */
        int sh = 0; const int now = current_mask(c, pouch, s + 0x90, &sh);
        if (now == m && !sh) { hhs_call(c, MASK_TOGGLE, 0, 0); mlog("the picked mask was hidden: put on%s", ""); }
    }
    hhs_scratch_end(c, sp0);
}

#ifdef HM_QUICK_TOGGLE
/* Quick Toggle: when gameplay starts (the gate's rising edge) with no mask recorded and one of the eight shop masks held, the first
   held one (shelf / By Type order) is recorded as the drawer does, then hidden with the game's own on/off, so the HUD icon is there */
static void qt_tick(Ctx *c) {
    static LONG gate_was;
    const LONG g = gate_open, rising = g && !gate_was;
    gate_was = g;
    const uint64_t pc = hhs_u64(HHS_M(POUCH_CELL)), pouch = plausible(pc) ? hhs_u64(pc) : 0;
    if (!rising || !plausible(pouch)) return;
    uint64_t sp0; const uint64_t s = hhs_scratch(c, &sp0, 0x100);
    if (!s) { hhs_scratch_end(c, sp0); return; }
    int shown = 0;
    if (current_mask(c, pouch, s + 0x90, &shown) == -1) {
        for (int m = 0; m < 8; m++) {
            if (!owned(c, pouch, s + 0x20, m)) continue;
            hhs_call5(c, EQUIP_NAME, pouch, str_obj(s + 0x20, masks[m], 0), 3, 0, 0);
            hhs_call5(c, EQUIP_EVENT, pouch, str_obj(s + 0x20, masks[m], 0), 1, 0, 0);
            if (current_mask(c, pouch, s + 0x90, &shown) == m && shown) hhs_call(c, MASK_TOGGLE, 0, 0);
            mlog("no mask recorded at the start of gameplay: recorded %s, hidden", masks[m]);
            break;
        }
    }
    hhs_scratch_end(c, sp0);
}
#endif

/* the slot's icon part as an equipment frame (as Armory Sync draws its equipment) */
static void style_icon(Ctx *c, uint64_t slot, int equipment) {
    const uint64_t a = hhs_u64(slot + 0x20);
    if (!plausible(a)) return;
    const uint64_t lay = hhs_u64(a + 0x80);
    if (!plausible(lay) || hhs_u16(lay + 0x13c) != 23) return;
    const uint64_t root = hhs_u64(lay + 0x100);
    if (!root) return;
    hhs_call(c, SET_VISIBLE, root + 0xd10, 1);
    const float sc = equipment ? ICON_SCALE : 1.0f;
    hhs_call_xy(c, SET_SCALE, root + 0xd10, sc, sc);
    hhs_call_xy(c, SET_TRANSLATE, root + 0xd10, equipment ? ICON_X : 0.0f, equipment ? ICON_Y : 0.0f);
    if (!equipment) hhs_call(c, SET_VISIBLE, root + 0x630, 0);
}
/* a slot drawn as a mask frame is put back as a stock slot before its next item-menu setup (before the call: Hyrule Armory
   Sync, later in HSML's chain, styles its own equipment slots after it) */
static void unstyle(Ctx *c, uint64_t slot) {
    for (int i = 0; i < 16; i++) if (styled[i] == slot) { styled[i] = 0; style_icon(c, slot, 0); }
}
static void note_styled(uint64_t slot) {
    for (int i = 0; i < 16; i++) if (styled[i] == slot) return;
    for (int i = 0; i < 16; i++) if (!styled[i]) { styled[i] = slot; return; }
}
#define TILE_PATTERN 0x58   /* a tile's icon pattern animation */
void hm_icon(Ctx *c) {   /* call main+0x33CA28C -> 0xA75EF0: (slot, name object, item index or -1, ...) */
    const uint64_t slot = c->x[0], obj = c->x[1];
    if (!masq_on()) { f_80a95ef0(c); return; }
    if (!mask_mode) { unstyle(c, slot); f_80a95ef0(c); return; }
    const uint32_t idx = icon_idx1 ? (uint32_t)icon_idx1 - 1 : 8;
    const int m = (idx < (uint32_t)tile_count && tile_count > 1) ? tile_mask[idx] : plausible(obj) ? mask_of(hhs_u64(obj)) : -1;
    if (m < 0) { unstyle(c, slot); f_80a95ef0(c); return; }
    c->x[2] = 0xffffffffULL;   /* -1: no item texture is queued for this slot */
    f_80a95ef0(c);
    style_icon(c, slot, 1);
    note_styled(slot);
    {   /* the game's setup leaves a tile's icon frame alone for item -1, so a pooled tile kept its last frame (35 draws the amiibo logo) */
        const uint64_t pat = hhs_u64(slot + TILE_PATTERN);
        if (plausible(pat)) hhs_call_xy(c, SET_FRAME, pat, 0.0f, 0.0f);
    }
    const uint64_t part = hhs_u64(slot + 0x80);
    const uint64_t rep = plausible(part) ? hhs_u64(part + 0x30) : 0, sh = plausible(part) ? hhs_u64(part + 0x38) : 0;
    uint64_t sp0; const uint64_t s = hhs_scratch(c, &sp0, 0xc0);
    if (s) {
        if (plausible(rep)) hhs_call5(c, ICON_REQUEST, rep, str_obj(s, masks[m], 0), 1, 0, 0);
        if (plausible(sh)) hhs_call5(c, ICON_REQUEST, sh, str_obj(s + 0x60, masks[m], "_Sh"), 1, 0, 0);
    }
    hhs_scratch_end(c, sp0);
}

/* the name refresh (whole function, main+0x33C8F50; part, selection): the game's own refresh wrote the held mask's name on
   every copied tile; the tile's real mask is written the way the game does it - its message key (the actor name, or the
   label 0xA745F0 makes when the game says the item uses one), so the name is the game's own, in the game's language */
int hm_name(Ctx *c) {
    if (!masq_on() || !mask_mode || tile_count < 2 || !mask_screen || c->x[0] != mask_screen) return 0;
    const uint64_t screen = c->x[0]; const uint32_t sel = (uint32_t)c->x[1];
    f_833e8f50(c);
    if (sel >= (uint32_t)tile_count) return 1;
    const uint64_t lay = hhs_u64(screen + 0x20), pc = hhs_u64(HHS_M(POUCH_CELL)), pouch = plausible(pc) ? hhs_u64(pc) : 0;
    if (!plausible(lay) || !plausible(pouch)) return 1;
    const int m = tile_mask[sel];
    uint64_t sp0; const uint64_t s = hhs_scratch(c, &sp0, 0x1c0);
    if (s) {
        const uint64_t nm = str_obj(s + 0x10, masks[m], 0);
        const uint32_t id = (uint32_t)hhs_call(c, ITEM_ID, pouch, nm);
        const int uses_label = (hhs_call(c, ITEM_USES_LABEL, pouch, id) & 1) || id == 0x1e;
        const uint64_t desc = s + 0x100, key = s + 0x60;
        if (uses_label) {
            hhs_store64(s + 0x08, hhs_u64(HHS_M(LABEL_DEFAULT)));
            hhs_call5(c, ITEM_LABEL, pouch, s + 0x08, id, 0, 0);
            hhs_store64(key, key + 0x0c); hhs_store32(key + 8, 0x40); hhs_store8(key + 0x0c, 0);
            hhs_call(c, STR_COPY, key, s + 0x08);
            hhs_store8(key + 0x0c + 0x3f, 0);
        } else str_obj(key, masks[m], 0);
        hhs_call(c, TEXT_INIT, desc, 0);
        hhs_call(c, TEXT_SET, desc, key);
        hhs_call5(c, TEXT_APPLY, lay, g_text_pane, desc, 1, 0);
    }
    hhs_scratch_end(c, sp0);
    return 1;
}

/* the open's set-selection (calls main+0x33C8D18, 0x33C8EB8, 0x33C8F08 -> 0x3774350): the drawer starts on the mask Link
   wears (the one Mask On/Off took off, else the held one) */
void hm_select(Ctx *c) {
    if (masq_on() && mask_mode && tile_count > 1) {
        uint64_t sp0; const uint64_t s = hhs_scratch(c, &sp0, 0x40);
        int shown = 0, want = s ? current_mask(c, last_pouch, s, &shown) : -2;
        hhs_scratch_end(c, sp0);
        if (want < 0 && toggle_last1) want = (int)toggle_last1 - 1;
        if (want < 0) want = (int)held_listed1 - 1;
        for (LONG i = 0; i < tile_count; i++)
            if ((int)tile_mask[i] == want) {
                c->x[1] = (uint64_t)i;
                if (focus_logged != input.opens + 1) { focus_logged = input.opens + 1; mlog("focus: the drawer starts on %s", masks[want]); }
                break;
            }
    }
    f_83794350(c);
}
