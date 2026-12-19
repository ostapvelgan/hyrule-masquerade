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
 * Quick Toggle + Amiibo (HM_QUICK_TOGGLE) differs: a tap of D-pad Up is the game's own on/off for the quick slot's item, and the
 * drawer has one more tile, the Lens of Truth, last. A marks the tile under the cursor with Equip or Unequip (A again flips it, A on
 * another tile moves the mark; the drawer stays open, A is hidden from the game). Only the release of D-pad Up carries the mark out,
 * and only on the marked tile; B cancels, Y sorts. A mask's Equip wears it, its Unequip arms it hidden; the Lens's Equip arms it and
 * switches it on with the game's own toggle, its Unequip arms it off (and switches it off if it was on). A plain release changes
 * nothing on the current item, wears another mask, and arms the Lens off. The prompt reads "Select / Equip" or "Select / Unequip"
 * with the right stick and A. The tile looks (blue = worn or on after the release, light brown = armed but hidden or off, others
 * normal) are written by the mod; each A plays the tile's Assign animation and the game's assign sound. Hooks: Standard's 20 sites
 * plus 5 of this variant (hsml/variants/quick-toggle/sites.json): the shortcut screen's open (prompt), and, for the tile looks, the tile
 * setup's State call, the cursor update, and the close's State and Assign calls. The tile setup call, the cursor update and the close's two calls are
 * shared with the R drawer and Hyrule Armory Sync's L drawer; outside the mask drawer they run the game's own function and only
 * check for a colour of ours left on a tile (put back the game's own State colours if so).
 * Known: the Y guide in the drawer still reads "Sort" (Standard). */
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
#ifdef HM_QUICK_TOGGLE
enum {   /* the shortcut screen's prompt (the same functions Hyrule Armory Sync's right-stick prompt calls) */
    GRID_FIND_PANE = 0x43E1E0,                     /* (outer layout, pane path) -> pane */
    PANE_SET_TEXT = 0x439520,                      /* (text pane, text descriptor): keeps the descriptor's pointer, copies nothing */
    TEXT_FROM_LABEL = 0xA6B060,                    /* (text manager, out text, &file, &label): the game's own label lookup; used only to restore the layout's own label */
    TEXT_MANAGER_CELL = 0x4E982E0,
};
#endif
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
#define NNAMED 11  /* mask indices: 0..7 the shop masks, 8..10 the amiibo masks (listed only when held) */
#define NMASK 12   /* tiles: those, and the Lens of Truth as index 11 (HM_LENS; its name is the builder's, not in masks[]) */
#define MASK_W 25
#else
#define NNAMED 8
#define NMASK 8
#define MASK_W 24
#endif
static const char masks[NNAMED][MASK_W] = {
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
static uint64_t opener_seen;   /* hos_now_ns() of the last opening button on any pad */
static volatile LONG other_open;   /* another Quick Select drawer (R, Sync's L, boots) is open: Up is the game's */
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
#ifdef HM_QUICK_TOGGLE
/* the Lens of Truth: its name is the one the list builder offered this build (Armor_GlassTruth, or with Child_/Adult_); the tile exists only
   when the builder offered it AND OWNED_COUNT read >= 1 for it (lens_have). */
static char lens_nm[48];
static int lens_have;
static int open_tile = -1;          /* the tile the drawer opens on (hm_select sets it; the open-time caption refresh reads it) */
static int pr_first_logged;         /* the prompt's first successful set of this start has been logged */
/* A marks a choice (Equip / Unequip) on an item; the release of D-pad Up carries it out. The mark is by item (mask number or HM_LENS), one per open.
   rec_cur / rec_shown = the record as hm_select read it at this open (no new game read at A time); cur_item = the item under the cursor as
   hm_select / hm_name last saw it for this open. mk_seen = the a_presses already handled. */
static int mk_item = -1, mk_choice, cur_item = -1, rec_cur = -1, rec_shown;
static uint32_t mk_open, mk_seen;
/* The tile looks (slice 09). sp_tile[idx] = the tile the game itself passed to hm_icon for tile index idx in THIS open (cleared at the open), sp_tile_scr = the
   screen they belong to. sp_a_open = the open an A press was seen in; sp_snd / sp_asg = A presses whose sound / Assign animation is still to play.
   sp_close_a = an A press in this open and a release that carries it out: the close's Assign animation is skipped. fin_* = what the release of this open
   carries out (hm_assign sets it): the tile looks at the close come from it. fin_cursor = the item released on, -1 when no release is known (live view). */
static uint64_t sp_tile[16], sp_tile_scr;
static int sp_close_a;
static uint32_t sp_a_open, sp_snd, sp_asg;
static int fin_mk = -1, fin_ch = HM_CH_EQUIP, fin_cursor = -1;
static uint32_t fin_open;
static int first_of(int m) { return m < 0 ? HM_CH_EQUIP : hm_first_choice(m == HM_LENS, rec_cur == m, rec_shown); }
static void mark_sync(void) {
    const uint32_t op = input.opens + 1;
    if (mk_open != op) { mk_open = op; mk_item = -1; mk_seen = input.a_presses; }   /* a new open: no mark, and presses counted before it never apply to it */
    if (input.phase == HM_CANCELLED) { mk_item = -1; mk_seen = input.a_presses; return; }
    uint32_t n = input.a_presses - mk_seen;
    if (n > 64) n = 64;   /* a bound; the real count is one or two */
    mk_seen = input.a_presses;
    while (n--) {
        if (cur_item < 0) continue;   /* no tile known for this open: nothing to mark */
        int nm, nc;
        hm_a_step(mk_item, mk_choice, cur_item, first_of(cur_item), &nm, &nc);
        mk_item = nm; mk_choice = nc;
        sp_a_open = op; sp_snd = 1; sp_asg = 1;   /* the feedback of this press (one sound, one animation) is made by the next cursor update */
    }
}
/* the shortcut screen's prompt (right stick + A, "Select / Equip" or "Select / Unequip"): one guest block of ours (never freed): the icon text at +0, the Equip label at +32,
   the Unequip label at +128 (HM_PR_LABEL_CAP bytes of room each). pr_mode = what we wrote (HM_PR_BOTH / HM_PR_STICK). */
static uint64_t pr_buf, pr_icon_pane, pr_guide_pane, pr_guide_root, pr_file, pr_lbl_icon, pr_lbl_guide;
static uint64_t sc_screen, pr_outer, pr_screen, pr_orig_outer;
static volatile LONG sc_fresh, pr_written, pr_pending, pr_restore, pr_failed;
static uint32_t pr_done_open, sc_open, pr_applied_open, pr_icon_len, pr_label_len[2], pr_orig_len;   /* pr_label_len[choice]: the Equip label at pr_buf+32, the Unequip one at pr_buf+128 */
static int pr_mode = HM_PR_NONE;
/* the Lens's Equip label: its own guest block (never freed), built with the other two; pr_lens_len 0 = none (the build refused: the plain Equip label shows) */
static uint64_t pr_lens;
static uint32_t pr_lens_len;
/* the equipment sound on the pause screen's emitter (brief 02), the drawer emitter put to sleep at a close that posted it (woken at the next open),
   and the HUD item bounce: hop_pending_ns = a close changed the worn item (0 = none); hop_g / hop_due_ns = the HUD guide of the hop and when it is due */
static int64_t hop_pending_ns, hop_due_ns;
static uint64_t hop_g, drawer_slept;
static int rel_item = -1, rel_rc = HM_RC_NOTHING;   /* what this open's release carried out (assign_inner sets them) */
static int equip_sound(Ctx *c, uint32_t kind, uint32_t before);
static uint32_t keep_logged;        /* the open whose keep line is logged (once per open) */
static uint8_t pr_orig[HM_PR_TEXT_MAX];         /* the label's own bytes, as the game had them before our first change on pr_orig_outer (read at run time) */
#endif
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
            {
                static const uint8_t zero[256];
                pr_buf = hhs_guest_bytes(zero, sizeof zero);
                pr_lens = hhs_guest_bytes(zero, sizeof zero);
                pr_icon_pane = hhs_guest_copy("Pa_Guide_00/T_Icon_00"); pr_guide_pane = hhs_guest_copy("Pa_Guide_00/T_Guide_00");
                pr_guide_root = hhs_guest_copy("Pa_Guide_00"); pr_file = hhs_guest_copy("LayoutMsg/ShortCut_01");
                pr_lbl_icon = hhs_guest_copy("Pa_Guide_00-T_Icon_00"); pr_lbl_guide = hhs_guest_copy("Pa_Guide_00-T_Guide_00");
            }
#endif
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
    for (int m = 0; m < NNAMED; m++) {
        const char *n = masks[m]; int i = 0;
        for (; n[i]; i++) if ((char)hhs_u8(str + i) != n[i]) break;
        if (!n[i] && !hhs_u8(str + i)) return m;
    }
    return -1;
}
#ifdef HM_QUICK_TOGGLE
static int guest_str_is(uint64_t str, const char *n) {
    int i = 0;
    for (; n[i]; i++) if ((char)hhs_u8(str + i) != n[i]) return 0;
    return !hhs_u8(str + i);
}
/* 1 and the name copied to out (48 bytes) when the guest string is one of the Lens names the list builder may offer */
static int lens_name_of(uint64_t str, char *out) {
    static const char *const nm[3] = { "Armor_GlassTruth", "Armor_Child_GlassTruth", "Armor_Adult_GlassTruth" };
    if (str < 0x10000) return 0;
    for (int k = 0; k < 3; k++) if (guest_str_is(str, nm[k])) { snprintf(out, 48, "%s", nm[k]); return 1; }
    return 0;
}
static const char *mname(int m) { return m == HM_LENS ? (lens_have ? lens_nm : "Lens") : masks[m]; }
#define TNAME(m) mname(m)   /* a tile's name: the Lens's is the one the builder offered */
#else
#define TNAME(m) masks[m]
#endif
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
    hm_other_open(0, hhs_u32(ctl + 0x114), (uint64_t)hos_now_ns(), &opener_seen, 100000000ULL);   /* every pad counts for "an opening button is held", before any early exit below */
    if (hhs_u8(ctl + 0x139) & 1) return;   /* the update's early exit: nothing was read this frame (Lichii's hook is past it) */
    if (input.phase != HM_IDLE && input_ctl && ctl != input_ctl) return;   /* another controller: untouched */
#ifdef HM_QUICK_TOGGLE
    if (hm_up_not_new(&input, hhs_u32(ctl + 0x114), prev)) return;   /* Up carried over from the update before: a derived controller's copy, not a press */
#endif
    input_ctl = ctl;
    const HmInput was = input;
    const uint32_t held = hhs_u32(ctl + 0x114);
    /* every Quick Select drawer is held open by its button (L, R, ZL, ZR, D-pad Down). This runs once per pad (composite, children,
       stubs), and not every pad's held word carries the button, so it is looked for across pads in time: with none seen for 100 ms
       the flag is stale (a cancel or Sync's own close never reached main+0x33C9AB8) and dropped, so it can never stick */
    if (!hm_other_open(other_open ? 1 : 0, held, (uint64_t)hos_now_ns(), &opener_seen, 100000000ULL) && other_open) InterlockedExchange(&other_open, 0);
    const uint32_t out = hm_input_step(&input, held, (uint64_t)hos_now_ns(), 200000000ULL, hm_gate((int)gate_open, (int)other_open));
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
        const LONG g = screens && hhs_hud_visible(c, screens) ? 1 : 0;
        if (g && !gate_open) InterlockedExchange(&other_open, 0);   /* back in gameplay: a drawer's close was missed, never keep Up away from the mask drawer */
        InterlockedExchange(&gate_open, g);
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
#ifdef HM_QUICK_TOGGLE
        if (pr_done_open != input.opens + 1) {   /* every drawer open sets its own prompt */
            pr_done_open = input.opens + 1; InterlockedExchange(&pr_pending, 1);
            InterlockedExchange(&sc_fresh, 0); InterlockedExchange(&pr_restore, 0);   /* the first list build of an open: only an open method after it proves a layout; a pending restore is dropped (the apply handles a label still ours). Later builds of the same open (a sort) keep the proof */
        }
#endif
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
                for (int m = 8; m < NNAMED; m++) {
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
        nreal = 0; lens_have = 0;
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
#ifdef HM_QUICK_TOGGLE
    InterlockedExchange(&pr_pending, 0); InterlockedExchange(&sc_fresh, 0);   /* only an open method after this list build proves a layout */
    if (pr_written) InterlockedExchange(&pr_restore, 1);   /* a list that is not the mask drawer: the prompt is put back (once, in the tick) */
#endif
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
#ifdef HM_QUICK_TOGGLE
    else {   /* the Lens: listed only when offered AND OWNED_COUNT >= 1 (the same call on the same pouch and name object as for a mask) */
        char nm[48];
        if (lens_name_of(str, nm)) {
            last_pouch = c->x[0];
            const int cnt = (int32_t)(uint32_t)hhs_call5(c, OWNED_COUNT, c->x[0], obj, 1, 0, 0);
            if (hm_lens_listed(1, cnt)) { list = 1; snprintf(lens_nm, sizeof lens_nm, "%s", nm); lens_have = 1; note_real(HM_LENS, entry); }
        }
    }
#endif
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
    if (p.src < 0) {   /* a clone needs a source: check before the first store, so a refusal leaves the game's list as it was */
        for (int i = 0; i < p.n; i++)
            if (p.real[i] < 0) { mlog("tiles: no clone source, the game's list stays%s", ""); return; }
    }
    const uint64_t record = p.src >= 0 ? hhs_u64(ent[p.src]) : 0;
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
#ifdef HM_QUICK_TOGGLE
            if (lr == RA(0x33C8C94)) { memset(sp_tile, 0, sizeof sp_tile); sp_tile_scr = 0; sp_close_a = 0; sp_snd = 0; sp_asg = 0; }   /* this open's tiles are recorded afresh */
#endif
        } else if (lr == RA(0x33C8C94)) { mask_screen = 0; InterlockedExchange(&other_open, 1); }   /* a Quick Select that is not ours */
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
#ifdef HM_QUICK_TOGGLE
    if (m < 0 && lens_have && guest_str_is(ptr, lens_nm)) return HM_LENS;
#endif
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
    if (m == HM_LENS) { mlog("Mask On/Off: the Lens is the current item, left alone%s", ""); return; }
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
#ifdef HM_QUICK_TOGGLE
/* a release on the Lens tile (only ever for a tile the filter listed): arm it, or call nothing when it already is the record. Every call
   is one this variant makes already, on the same pouch: OWNED_COUNT, EQUIP_NAME, EQUIP_EVENT, MASK_TOGGLE (only if it reads shown). */
static int lens_release(Ctx *c, uint64_t pouch, uint64_t s, int cur) {   /* 1 = the Lens is the record, hidden or left as it was; 0 = it is not */
    if (!lens_have) { mlog("not equipped: the Lens was not offered as owned%s", ""); return 0; }
    if ((int32_t)(uint32_t)hhs_call5(c, OWNED_COUNT, pouch, str_obj(s + 0x20, lens_nm, 0), 1, 0, 0) < 1) {
        mlog("not equipped: the Lens count reads 0%s", ""); return 0;
    }
    if (hm_release_action(1, cur == HM_LENS) == HM_REL_NOTHING) {
        note_pick(HM_LENS);   /* the record was read back as the Lens just now */
        mlog("the Lens is already the record: nothing called%s", ""); return 1;
    }
    hhs_call5(c, EQUIP_NAME, pouch, str_obj(s + 0x20, lens_nm, 0), 3, 0, 0);
    hhs_call5(c, EQUIP_EVENT, pouch, str_obj(s + 0x20, lens_nm, 0), 1, 0, 0);
    int sh = 0, now = current_mask(c, pouch, s + 0x90, &sh);
    if (now == HM_LENS && sh) { hhs_call(c, MASK_TOGGLE, 0, 0); now = current_mask(c, pouch, s + 0x90, &sh); }
    if (hm_arm_ok(now == HM_LENS, sh)) { note_pick(HM_LENS); mlog("armed the Lens (record set, not shown)%s", ""); return 1; }
    mlog("the Lens did not arm: the record did not read back as set and hidden%s", "");
    return 0;
}
#endif
#ifdef HM_QUICK_TOGGLE
/* A in the open drawer, the cases that call no swap: the item is already armed or worn (hm_a_action: NOTHING, TAP, TOGGLE, ARM_TAP).
   The Lens is never switched on here: input.tap_req asks the input thread to replay the game's own D-pad Up tap. */
static void a_other(Ctx *c, uint64_t pouch, uint64_t s, int m, int cur, int act, int sh) {
    if (act == HM_A_NOTHING) {   /* the Lens on (it is the record and shown), or the armed, hidden item */
        if (cur == m) note_pick(m);
        if (m == HM_LENS && sh) mlog("A: the Lens is on: nothing called%s", ""); else mlog("A: already armed and hidden: nothing called%s", "");
        return;
    }
    if (act == HM_A_TAP) { note_pick(m); input.tap_req = 1; mlog("A: the Lens is armed: the game's toggle is replayed%s", ""); return; }
    if (act == HM_A_TOGGLE) {
        hhs_call(c, MASK_TOGGLE, 0, 0);
        int now_sh = 0; if (current_mask(c, pouch, s + 0x90, &now_sh) == m) note_pick(m);
        mlog("A: the worn mask taken off, stays armed%s", "");
    } else {   /* HM_A_ARM_TAP */
        if (lens_release(c, pouch, s, cur)) { input.tap_req = 1; mlog("A: the game's toggle is replayed for the Lens%s", ""); }
        else mlog("A: the Lens did not arm: nothing else changed%s", "");
    }
}
#endif
static void assign_inner(Ctx *c) {   /* calls main+0x33C8ED4 (open), 0x33C9AB4 (close) -> 0x1211C00 */
    const uint64_t screen = c->x[19], lr = c->x[30];
    if (!masq_on() || !mask_screen || screen != mask_screen) { f_81231c00(c); return; }
    if (lr == RA(0x33C8ED8)) { mlog("blocked the open-time item assignment%s", ""); return; }
    const uint64_t pouch = c->x[0];
    uint64_t sp0; const uint64_t s = hhs_scratch(c, &sp0, 0x100);
    if (!s) { hhs_scratch_end(c, sp0); return; }
    if (input.toggle_req) { input.toggle_req = 0; input.equip_ok = 0; mask_toggle(c, pouch, s); hhs_scratch_end(c, sp0); return; }
#ifdef HM_QUICK_TOGGLE
    mark_sync();   /* the A presses of this open, in order; the mark and its choice are carried out below, only when the cursor is still on that item */
    const int mk = mk_item, mkc = mk_choice;
    mk_item = -1;
    fin_open = input.opens + 1; fin_mk = -1; fin_ch = HM_CH_EQUIP; fin_cursor = -1;   /* nothing is carried out until the release below says what it does */
    sp_close_a = sp_a_open == input.opens + 1 && input.equip_ok;   /* an A press in this open and a release that carries out: the close's Assign animation is skipped */
#endif
    if (!input.equip_ok) { mlog("closed: nothing equipped (cancelled, Mask On/Off, or not aimed)%s", ""); hhs_scratch_end(c, sp0); return; }
    input.equip_ok = 0;
    const uint64_t slide = hhs_u64(screen + 0x68);
    const uint32_t sel = plausible(slide) ? hhs_u32(slide + 0x4c) : 8;
    const int m = sel < (uint32_t)tile_count ? tile_mask[sel] : mask_of(hhs_u64(screen + 0x2b0));
    if (m < 0 || !plausible(pouch)) { mlog("closed without a mask selected%s", ""); hhs_scratch_end(c, sp0); return; }
#ifdef HM_QUICK_TOGGLE
    int sh0 = 0; const int cur = current_mask(c, pouch, s + 0x90, &sh0);
    const int rc = hm_release_final(mk, mkc, m, cur);
    rel_item = m; rel_rc = rc;
    fin_mk = mk; fin_ch = mkc; fin_cursor = m;   /* the tile looks at the close */
    if (rc == HM_RC_NOTHING) {   /* a plain release on the current item: nothing to carry out, no game call, no pick counted */
        mlog("release on the current item: nothing changed%s", "");
        hhs_scratch_end(c, sp0); return;
    }
    const int arm = rc == HM_RC_MASK_OFF;   /* Mask Unequip: today's A (armed, hidden; the worn mask comes off and stays armed) */
    {
        if (rc == HM_RC_LENS_OFF) {   /* Lens Unequip: a release on the Lens (armed, off), then the replayed toggle when it was on */
            if (cur == -2) mlog("unequip: the record could not be read: nothing changed%s", "");
            else if (lens_release(c, pouch, s, cur)) {
                if (cur == HM_LENS && sh0) { input.tap_req = 1; mlog("unequip: the game's toggle is replayed for the Lens%s", ""); }
            } else mlog("unequip: the Lens did not arm: nothing else changed%s", "");
            hhs_scratch_end(c, sp0); return;
        }
        if (rc == HM_RC_LENS_ON || rc == HM_RC_MASK_OFF) {
            const int act = cur == -2 ? HM_A_NOTHING : hm_a_action(m == HM_LENS, cur == m, sh0);
            if (cur == -2) mlog("choice: the record could not be read: nothing changed%s", "");
            else if (act != HM_A_SWAP) a_other(c, pouch, s, m, cur, act, sh0);
            if (act != HM_A_SWAP) { hhs_scratch_end(c, sp0); return; }
        } else {
            if (m == HM_LENS) { lens_release(c, pouch, s, cur); hhs_scratch_end(c, sp0); return; }
            if (cur == HM_LENS) mlog("the Lens was %s: the mask replaces it", sh0 ? "on" : "off");
        }
    }
#endif
    int own = owned(c, pouch, s + 0x20, m);
    if (!own && !unlocked(m)) { mlog("not equipped: %s is not owned or unlocked", masks[m]); hhs_scratch_end(c, sp0); return; }
    if (!own && !push_mask(c, pouch, s, m)) { hhs_scratch_end(c, sp0); return; }
    hhs_call5(c, EQUIP_NAME, pouch, str_obj(s + 0x20, masks[m], 0), 3, 0, 0);
    hhs_call5(c, EQUIP_EVENT, pouch, str_obj(s + 0x20, masks[m], 0), 1, 0, 0);
    mlog("equipped %s", masks[m]);
#ifdef HM_QUICK_TOGGLE
    if (!arm) note_pick(m);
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
        for (int o = 8; o < NNAMED; o++) if (owned(c, pouch, s + 0x20, o)) held_a |= 1u << o;
        const uint32_t out = hm_amiibo_returns(m, held_a, (uint32_t)amiibo_obtained);
        for (int o = 8; o < NNAMED; o++) {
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
#ifdef HM_QUICK_TOGGLE
        if (arm) {   /* A arms hidden: the opposite of a release */
            int n2 = now;
            if (n2 == m && sh) { hhs_call(c, MASK_TOGGLE, 0, 0); n2 = current_mask(c, pouch, s + 0x90, &sh); }
            if (hm_arm_ok(n2 == m, sh)) { note_pick(m); mlog("A: armed %s (record set, not shown)", masks[m]); }
            else mlog("A: %s did not arm: the record did not read back as set and hidden", masks[m]);
        } else
#endif
        if (now == m && !sh) { hhs_call(c, MASK_TOGGLE, 0, 0); mlog("the picked mask was hidden: put on%s", ""); }
    }
    hhs_scratch_end(c, sp0);
}
/* The mask drawer's close: the close function (0x33C9AB4's caller) plays the double pop (mc_ChangeItem) only when its local [x29 + 0x1c] differs from
   the R item it read before (w20), else the plain close. As Hyrule Armory Sync's drawer does: the local is set from whether the worn mask or its shown
   state changed (or a replayed toggle was asked). A read that fails writes nothing: the game keeps its own sound for that close. */
void hm_assign(Ctx *c) {
    const uint64_t screen = c->x[19], lr = c->x[30];
    if (lr == RA(0x33C9AB8)) InterlockedExchange(&other_open, 0);   /* any Quick Select's close */
    if (lr != RA(0x33C9AB8) || !masq_on() || !mask_screen || screen != mask_screen) { assign_inner(c); return; }
    const uint64_t pouch = c->x[0], fp = c->x[29];
    const uint32_t w20 = (uint32_t)c->x[20];
    int b_sh = 0, a_sh = 0, b_item = -2, a_item = -2;
    uint64_t sp0; const uint64_t s = hhs_scratch(c, &sp0, 0x100);
    if (s) b_item = current_mask(c, pouch, s + 0x90, &b_sh);
    hhs_scratch_end(c, sp0);
#ifdef HM_QUICK_TOGGLE
    const uint32_t tap0 = input.tap_req;
    rel_item = -1; rel_rc = HM_RC_NOTHING;
#endif
    assign_inner(c);
    if (b_item == -2 || !plausible(fp)) { mlog("close sound: the game's own (record unreadable)%s", ""); return; }
    uint64_t sp1; const uint64_t s1 = hhs_scratch(c, &sp1, 0x100);
    if (s1) a_item = current_mask(c, pouch, s1 + 0x90, &a_sh);
    hhs_scratch_end(c, sp1);
    if (a_item == -2) { mlog("close sound: the game's own (record unreadable)%s", ""); return; }
#ifdef HM_QUICK_TOGGLE
    const int tap = input.tap_req && !tap0;
#else
    const int tap = 0;
#endif
    const int changed = hm_close_changed(b_item, b_sh, a_item, a_sh, tap);
#ifdef HM_QUICK_TOGGLE
    if (changed) hop_pending_ns = hos_now_ns();   /* the HUD item bounce (hm_head_using) */
    {
        /* this open's A mark is the item released on: the A press already sounded */
        const int a_done = fin_open == input.opens + 1 && fin_mk >= 0 && fin_mk == fin_cursor;
        const HmRelSound rs = hm_release_sound(rel_rc, rel_item, a_done, changed);
        if (rs.act == HM_RS_PLAIN) {
            hhs_store32(fp + 0x1c, w20);
            mlog(changed ? "close sound: plain (the A press sounded)%s" : "close sound: plain%s", "");
            return;
        }
        if (rs.act == HM_RS_SOUND && equip_sound(c, rs.kind, rs.before)) {
            hhs_store32(fp + 0x1c, w20);   /* the game's own double pop is not played: the Equipment sound was */
            const uint64_t dl = hhs_u64(screen + 0x18), de = plausible(dl) ? hhs_u64(dl + 0x198) : 0, dd = plausible(de) ? hhs_u64(de + 8) : 0;
            if (plausible(dd)) {   /* the drawer's emitter sleeps (bit 1 of byte +0x18) so the game's own close sound is silent; woken at the next open, only if we set it */
                const uint8_t f = hhs_u8(dd + 0x18);
                if (!(f & 2)) { hhs_store8(dd + 0x18, (uint8_t)(f | 2)); drawer_slept = dd; }
            }
            mlog("close sound: the Equipment sound%s", rs.kind == HM_SND_LENS ? " (Lens)" : " (mask)");
            return;
        }
    }
#endif
    hhs_store32(fp + 0x1c, hm_close_local(changed, hhs_u32(fp + 0x1c), w20));
    mlog(changed ? "close sound: change%s" : "close sound: plain%s", "");
}

#ifdef HM_QUICK_TOGGLE
/* ---- the shortcut screen's prompt ---------------------------------------------------------------------------------------
   The screen's open method (main 0x33F9500, x0 = the screen, its outer layout at [x0 + 0x28]) is an entry hook: it only records which
   screen and layout are live. The mask drawer shows the right stick and A ("Select / Equip" or "Select / Unequip") in the guide part "Pa_Guide_00" of that
   layout; every write is PANE_SET_TEXT on a text pane found with GRID_FIND_PANE on that outer layout (the same two calls Hyrule Armory
   Sync's right-stick prompt makes on the same panes). A call is made only on a layout the game's open method has just passed in, after the list build of the
   current open (sc_fresh), read at that moment from the screen it passed; never from a stored pointer alone (hm_prompt_may_*). */
static int prompt_drawer_open(void) { return input.phase == HM_OPEN; }   /* apply and keep: not during a cancel, the game is closing the screen */
static int prompt_open_ok(void) { return sc_open == input.opens + 1 && pr_done_open == input.opens + 1; }   /* the proven screen belongs to this open */
static int drawer_open(void) { return input.phase == HM_OPEN || input.phase == HM_CANCELLED; }   /* the condition hm_container uses for mask mode, read now */
static uint64_t pane_box(uint64_t pane) {   /* a text pane's text box, 0 when it is none: flags & 0x3c00000 == 0x800000 and a readable [[pane+8]+8] */
    if (!plausible(pane) || (hhs_u32(pane + 0xa8) & 0x3c00000u) != 0x800000u) return 0;
    const uint64_t a = hhs_u64(pane + 8), box = plausible(a) ? hhs_u64(a + 8) : 0;
    return plausible(box) ? box : 0;
}
/* the box's text pointer and byte length, and the first code point (UTF-8) */
static uint64_t box_read(uint64_t box, uint32_t *cp, uint32_t *len) {
    const uint64_t t = hhs_u64(box + 0xf0);
    *len = hhs_u32(box + 0x124); *cp = 0;
    if (t >= 0x10000) {
        const uint32_t b0 = hhs_u8(t), b1 = hhs_u8(t + 1), b2 = hhs_u8(t + 2);
        if (b0 < 0x80) *cp = b0; else if ((b0 & 0xF0) == 0xE0) *cp = ((b0 & 0xF) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
        else if ((b0 & 0xE0) == 0xC0) *cp = ((b0 & 0x1F) << 6) | (b1 & 0x3F);
    }
    return t;
}
/* 1 when the box holds the text we set (same pointer and byte length) */
static int box_is_ours(uint64_t box, uint64_t ptr, uint32_t len) {
    uint32_t cp, l; const uint64_t t = box_read(box, &cp, &l);
    return hm_prompt_holds(t, l, ptr, len);
}
/* the label we want on show now: the choice of the tile under the cursor (the marked item its choice, any other its first) */
static int want_choice(void) { return hm_label_choice(mk_item, mk_choice, cur_item, first_of(cur_item)); }
static uint64_t label_slot(int ch) { return pr_buf + (ch == HM_CH_UNEQUIP ? 128 : 32); }   /* where the plain Equip / Unequip labels are written */
static int lens_eq(int ch) { return ch == HM_CH_EQUIP && cur_item == HM_LENS && pr_lens && pr_lens_len; }   /* the Lens under the cursor, choice Equip: the label with "Consumes magic." */
static uint64_t label_ptr(int ch) { return lens_eq(ch) ? pr_lens : label_slot(ch); }
static uint32_t label_len(int ch) { return lens_eq(ch) ? pr_lens_len : pr_label_len[ch]; }
static int box_is_label(uint64_t box, int ch) { return box_is_ours(box, label_ptr(ch), label_len(ch)); }
static int box_is_any_label(uint64_t box) {   /* any of the three texts we write: the two plain labels and the Lens one */
    return box_is_ours(box, label_slot(HM_CH_EQUIP), pr_label_len[HM_CH_EQUIP]) || box_is_ours(box, label_slot(HM_CH_UNEQUIP), pr_label_len[HM_CH_UNEQUIP]) ||
           (pr_lens_len && box_is_ours(box, pr_lens, pr_lens_len));
}
/* set a text pane from a descriptor of ours: [0] = our persistent text, [8] = byte length, [0x10] = -1 (what TEXT_INIT leaves) */
static void prompt_put(Ctx *c, uint64_t pane, uint64_t s, uint64_t text, uint32_t len) {
    hhs_store64(s, text); hhs_store64(s + 8, len); hhs_store64(s + 0x10, ~0ull);
    hhs_call5(c, PANE_SET_TEXT, pane, s, 0, 0, 0);
}
/* a pane's text from a message label (the game's own text manager chain); s = 0x40 free scratch bytes; 1 when set */
static int prompt_label(Ctx *c, uint64_t pane, uint64_t s, uint64_t label) {
    const uint64_t cell = hhs_u64(HHS_M(TEXT_MANAGER_CELL)), holder = plausible(cell) ? hhs_u64(cell + 0x38) : 0, mgr = plausible(holder) ? hhs_u64(holder + 0xc8) : 0;
    if (!plausible(mgr)) return 0;
    hhs_store64(s, pr_file); hhs_store64(s + 8, label); hhs_store64(s + 0x10, 0);
    hhs_call(c, TEXT_INIT, s + 0x20, 0);
    const uint32_t rc = (uint32_t)hhs_call5(c, TEXT_FROM_LABEL, mgr, s + 0x20, s, s + 8, 0);
    if (rc != 0 || !hhs_u32(s + 0x28) || !hm_text_outside(hhs_u64(s + 0x20), s, s + 0x40)) return 0;
    hhs_call5(c, PANE_SET_TEXT, pane, s + 0x20, 0, 0, 0);
    return 1;
}
/* the layout's own icon and label back; only what is still ours is touched (Sync may own the icon by now); the left stick must read back,
   else the guide part is hidden, as Sync's delivered code does */
static void prompt_restore(Ctx *c, uint64_t outer, const char *why) {   /* outer: proven by the caller (the open method's screen, read now) */
    InterlockedExchange(&pr_written, 0);
    uint64_t sp; const uint64_t s = hhs_scratch(c, &sp, 0x80);
    if (!s) { hhs_scratch_end(c, sp); return; }
    const uint64_t pi = hhs_call(c, GRID_FIND_PANE, outer, pr_icon_pane), pg = hhs_call(c, GRID_FIND_PANE, outer, pr_guide_pane);
    const uint64_t bi = pane_box(pi), bg = pane_box(pg);
    int touched = 0;
    if (bi && box_is_ours(bi, pr_buf, pr_icon_len)) { touched = 1; prompt_label(c, pi, s, pr_lbl_icon); }
    if (bg && box_is_any_label(bg)) prompt_label(c, pg, s, pr_lbl_guide);   /* whatever the mode now: an earlier apply on this layout may have left our label */
    uint32_t cp = 0, len = 0;
    if (touched && bi) box_read(bi, &cp, &len);
    if (hm_prompt_hide(touched, cp)) {
        const uint64_t gr = hhs_call(c, GRID_FIND_PANE, outer, pr_guide_root);
        if (plausible(gr)) { hhs_call(c, SET_VISIBLE, gr, 0); mlog("prompt: the left stick is not confirmed, the guide part is hidden (%s)", why); }
    } else mlog("prompt: the layout's own prompt is back (%s)", why);
    hhs_scratch_end(c, sp);
}
/* write (or write again) our texts (the label only in the "both" mode); the bytes are already in our block */
static void prompt_set_both(Ctx *c, uint64_t pi, uint64_t pg, uint64_t s) {
    prompt_put(c, pi, s, pr_buf, pr_icon_len);
    if (pr_mode == HM_PR_BOTH) { const int w = want_choice(); prompt_put(c, pg, s + 0x40, label_ptr(w), label_len(w)); }
}
/* the boxes we wrote hold our texts, outside scratch */
static int prompt_check(uint64_t bi, uint64_t bg, uint64_t lo, uint64_t hi) {
    uint32_t cp, l;
    if (!box_is_ours(bi, pr_buf, pr_icon_len) || !hm_text_outside(box_read(bi, &cp, &l), lo, hi)) return 0;
    if (pr_mode != HM_PR_BOTH) return 1;
    return box_is_label(bg, want_choice()) && hm_text_outside(box_read(bg, &cp, &l), lo, hi);
}
/* the first set of this open: 1 when done (set, or refused for good), 0 when to be tried again next frame */
static int prompt_apply(Ctx *c) {
    const uint64_t screen = sc_screen;
    if (!sc_fresh || !prompt_drawer_open() || !prompt_open_ok()) return 0;   /* no read through a stored pointer before the flags hold */
    const uint64_t outer = plausible(screen) ? hhs_u64(screen + 0x28) : 0;
    if (!hm_prompt_may_apply(outer, sc_fresh, prompt_drawer_open(), prompt_open_ok())) return 0;
    if (pr_written && outer != pr_outer) InterlockedExchange(&pr_written, 0);   /* an earlier layout is gone: nothing to put back there */
    uint64_t sp; const uint64_t s = hhs_scratch(c, &sp, 0x100);
    if (!s) { hhs_scratch_end(c, sp); return 0; }
    const uint64_t pi = hhs_call(c, GRID_FIND_PANE, outer, pr_icon_pane), pg = hhs_call(c, GRID_FIND_PANE, outer, pr_guide_pane);
    const uint64_t bi = pane_box(pi), bg = pane_box(pg);
    if (!bi) { mlog("prompt: the icon pane is not a readable text pane, nothing written%s", ""); hhs_scratch_end(c, sp); return 1; }
    int label_ok = 0;
    if (bg) {   /* the game's own label as it stands now (read at run time; kept while our text is in the box) */
        uint32_t cp, len; const uint64_t t = box_read(bg, &cp, &len);
        const int ours_now = box_is_any_label(bg);
        if (!ours_now && t >= 0x10000 && len > 0 && len <= HM_PR_TEXT_MAX) {
            for (uint32_t i = 0; i < len; i++) pr_orig[i] = hhs_u8(t + i);
            pr_orig_len = len; pr_orig_outer = outer; label_ok = 1;
        } else if (ours_now && pr_orig_outer == outer && pr_orig_len > 0 && pr_orig_len <= HM_PR_TEXT_MAX) label_ok = 1;
    }
    int mode = hm_prompt_mode(1, label_ok, label_ok ? pr_orig_len : 0);
    uint8_t lb[2][HM_PR_LABEL_CAP]; int ln[2] = {0, 0};
    if (mode == HM_PR_BOTH) {
        ln[0] = hm_prompt_label(pr_orig, pr_orig_len, lb[0], sizeof lb[0], HM_CH_EQUIP);
        ln[1] = hm_prompt_label(pr_orig, pr_orig_len, lb[1], sizeof lb[1], HM_CH_UNEQUIP);
        if (ln[0] < 0 || ln[1] < 0) mode = HM_PR_STICK;
    }
    uint8_t lens_b[HM_PR_LENS_CAP]; int lens_n = 0;
    if (mode == HM_PR_BOTH) lens_n = hm_prompt_lens_label(pr_orig, pr_orig_len, lens_b, sizeof lens_b);   /* refused (<0): the Lens shows the plain Equip label */

    uint8_t icons[6]; const int in = hm_prompt_icons(mode, icons);
    if (in <= 0 || in > 6) { hhs_scratch_end(c, sp); return 1; }
    for (int i = 0; i < in; i++) hhs_store8(pr_buf + i, icons[i]);
    hhs_store8(pr_buf + in, 0);
    if (mode == HM_PR_BOTH) {
        for (int k = 0; k < 2; k++) {
            for (int i = 0; i < ln[k]; i++) hhs_store8(label_slot(k) + i, lb[k][i]);
            hhs_store8(label_slot(k) + ln[k], 0);   /* hm_prompt_label checked: ln + 1 <= HM_PR_LABEL_CAP */
        }
        if (lens_n > 0 && pr_lens) {
            for (int i = 0; i < lens_n; i++) hhs_store8(pr_lens + i, lens_b[i]);
            hhs_store8(pr_lens + lens_n, 0);
            pr_lens_len = (uint32_t)lens_n;
        } else pr_lens_len = 0;
    }
    pr_icon_len = (uint32_t)in; if (mode == HM_PR_BOTH) { pr_label_len[0] = (uint32_t)ln[0]; pr_label_len[1] = (uint32_t)ln[1]; }   /* in the stick-alone mode the length of our earlier label stays, so a restore still finds it */
    pr_mode = mode;
    pr_outer = outer; pr_screen = screen; pr_applied_open = input.opens + 1; InterlockedExchange(&pr_written, 1); InterlockedExchange(&pr_failed, 0);
    prompt_set_both(c, pi, pg, s);
    const int ok = prompt_check(bi, bg, s, s + 0x100);
    hhs_scratch_end(c, sp);
    if (mode == HM_PR_STICK) mlog("prompt: the label box is unreadable or its text does not fit: the right stick alone, the label stays%s", "");
    if (!ok) { mlog("prompt: read-back failed, restoring%s", ""); InterlockedExchange(&pr_failed, 1); prompt_restore(c, outer, "read-back failed"); }
    else if (!pr_first_logged) { pr_first_logged = 1; mlog("prompt: first set of this start: %s", mode == HM_PR_BOTH ? "both icons and the label" : "the right stick alone"); }
    return 1;
}
/* every frame while the mask drawer is open: both boxes must still hold our texts */
static void prompt_keep(Ctx *c) {
    const uint64_t screen = sc_screen;
    if (!sc_fresh || !prompt_drawer_open() || !prompt_open_ok() || pr_applied_open != input.opens + 1 || screen != pr_screen) return;   /* flags first: no read through a stored pointer otherwise */
    const uint64_t outer = plausible(screen) ? hhs_u64(screen + 0x28) : 0;
    if (!hm_prompt_may_keep(outer, sc_fresh, screen == pr_screen, outer == pr_outer, prompt_drawer_open(), pr_applied_open == input.opens + 1, prompt_open_ok())) return;
    const uint64_t pi = hhs_call(c, GRID_FIND_PANE, outer, pr_icon_pane), pg = hhs_call(c, GRID_FIND_PANE, outer, pr_guide_pane);
    const uint64_t bi = pane_box(pi), bg = pane_box(pg);
    if (!bi || (pr_mode == HM_PR_BOTH && !bg)) return;
    if (!hm_prompt_stale(pr_mode, box_is_ours(bi, pr_buf, pr_icon_len), pr_mode == HM_PR_BOTH ? box_is_label(bg, want_choice()) : 0)) return;
    uint64_t sp; const uint64_t s = hhs_scratch(c, &sp, 0x100);
    if (!s) { hhs_scratch_end(c, sp); return; }
    prompt_set_both(c, pi, pg, s);
    const int ok = prompt_check(bi, bg, s, s + 0x100);
    hhs_scratch_end(c, sp);
    if (keep_logged != input.opens + 1) { keep_logged = input.opens + 1; mlog(ok ? "prompt: a box had lost our text, set again%s" : "prompt: set again failed, restoring%s", ""); }
    if (!ok) { InterlockedExchange(&pr_failed, 1); prompt_restore(c, outer, "set again failed"); }
}
/* the per-frame part (from qt_tick): the one restore, then the first set of an open, then the keep */
static void prompt_tick(Ctx *c) {
    if (!pr_buf) return;
    if (pr_restore) {   /* (1) the restore waits for the open method of the open that follows the non-mask list build */
        if (!pr_written) InterlockedExchange(&pr_restore, 0);
        else if (sc_fresh && sc_screen == pr_screen) {   /* flags first: no read through a stored pointer otherwise */
            const uint64_t screen = sc_screen, outer = plausible(screen) ? hhs_u64(screen + 0x28) : 0;
            if (hm_prompt_may_restore(outer, sc_fresh, screen == pr_screen, outer == pr_outer, pr_written)) { InterlockedExchange(&pr_restore, 0); prompt_restore(c, outer, "a list that is not the mask drawer"); }
        }
    }
    if (pr_pending && !drawer_open()) InterlockedExchange(&pr_pending, 0);   /* the drawer is closed: the next open's list build sets it again */
    if (pr_pending) { if (prompt_apply(c)) InterlockedExchange(&pr_pending, 0); }   /* (2) */
    else if (pr_written && !pr_failed) prompt_keep(c);   /* (3) */
}
/* the shortcut screen's open method (main 0x33F9500), an ENTRY hook: this runs first, then the game's own method; it only records */
void hm_shortcut_open(Ctx *c) {
    if (!masq_on()) return;
    if (drawer_slept) {   /* the drawer's emitter was put to sleep at the last close: awake again, only if the bit is still set (it is ours) */
        if (plausible(drawer_slept)) { const uint8_t f = hhs_u8(drawer_slept + 0x18); if (f & 2) hhs_store8(drawer_slept + 0x18, (uint8_t)(f & ~2)); }
        drawer_slept = 0;
    }
    const uint64_t screen = c->x[0];
    if (!plausible(screen)) { sc_screen = 0; sc_fresh = 0; return; }
    const uint64_t outer = hhs_u64(screen + 0x28);
    sc_screen = screen; sc_open = pr_done_open; sc_fresh = 1;
    if (pr_written && (screen != pr_screen || outer != pr_outer)) {   /* another screen or layout: the old one may be gone, nothing is called on it; this one is set */
        InterlockedExchange(&pr_written, 0); InterlockedExchange(&pr_restore, 0);
        if (drawer_open()) InterlockedExchange(&pr_pending, 1);
    }
}
#endif

#ifdef HM_QUICK_TOGGLE
/* ---- the mask drawer's tile looks (blue worn / light brown armed and hidden / normal) --------------------------------------------
   A tile of the drawer is a PaItemBtn_00 layout (layout type 23 at [lay+0x13c]); its frame colours are three vec3s in two value blocks of
   its root: [root+4*0xb0+8]+0x10 and +0x20, and [root+5*0xb0+8]+0x20. Game addresses (vma - 0x80020000 = main):
   TILE_STATE_SET 0x33BCE60 (vma 0x833dce60): the tile's State setter (tile, 0/1); called from 0x33CA504 (the setup) and 0x33C9B9C (the close)
   TILE_ASSIGN_PLAY 0x33BCF90 (vma 0x833dcf90): plays the tile's Assign animation (tile); called from 0x33C9BA4 (the close)
   GRID_SLOT_AT 0x1505A40 (vma 0x81525a40): (list, k) -> list slot, whose key is at [slot+0xa0]
   TILE_AT 0x377BEB0 (vma 0x8379beb0): (grid, key) -> tile, called by the game at 0x33C9B8C; the tile's key at [tile+0x20] equals the key
   SOUND_POST 0xAA65D0 (vma 0x80ac65d0): (sound object, name, ...) with the result buffer in x8, called by the game at 0x33C9BE0
   frame float: [[[tile+0x38]+0x20]+0x18] (the read 0x2D2B70 does: ldr s0,[x0,#0x18]) */
enum { TILE_STATE_SET = 0x33BCE60, TILE_ASSIGN_PLAY = 0x33BCF90, GRID_SLOT_AT = 0x1505A40, TILE_AT = 0x377BEB0, SOUND_POST = 0xAA65D0, SOUND_NAME = 0x3D40DC1 };
/* The pause menu's Equipment sound: the pause screen (vptr main+0x4bebaa8) is found in the UI screen manager's list ([main+0x4e84518]: array [mgr+0x10],
   count u32 [mgr+8]); its emitter E = [[screen+0x198]+8]. The sound's variant is read from two properties on E, measured (spike, brief 02):
   u32 [E+0x180] = the kind (the game writes the tile's kind: mask 12, Lens 22) and u32 [E+0x184] = the state before the press (1 = unequipped, the press
   equips; 2 = equipped, the press unequips). E sleeps while bit 1 (value 2) of byte [E+0x18] is set: it is cleared for the one post and put back. */
#define HM_SOUND_EQUIP_NAME "button_decide_EquipmentMenu_Impl"
static int equip_sound(Ctx *c, uint32_t kind, uint32_t before) {
    static uint64_t nm;
    if (!nm) nm = hhs_guest_copy(HM_SOUND_EQUIP_NAME);
    const uint64_t mgr = hhs_u64(HHS_M(0x4e84518)), arr = plausible(mgr) ? hhs_u64(mgr + 0x10) : 0;
    const uint32_t cnt = plausible(mgr) ? hhs_u32(mgr + 8) : 0;
    uint64_t pl = 0;
    for (uint32_t i = 0; plausible(arr) && i < cnt && i < 256; i++) {
        const uint64_t o = hhs_u64(arr + 8ull * i);
        if (plausible(o) && hhs_u64(o) == HHS_M(0x4bebaa8)) { pl = o; break; }
    }
    const uint64_t pc = pl ? hhs_u64(pl + 0x198) : 0, pe = plausible(pc) ? hhs_u64(pc + 8) : 0;
    if (!nm || !plausible(pe)) return 0;
    uint64_t sp0; const uint64_t buf = hhs_scratch(c, &sp0, 0x40);
    if (!buf) { hhs_scratch_end(c, sp0); return 0; }   /* nothing written yet */
    hhs_store32(pe + 0x180, kind); hhs_store32(pe + 0x184, before);
    const uint64_t x8 = c->x[8];
    c->x[8] = buf;
    const uint8_t f0 = hhs_u8(pe + 0x18);
    if (f0 & 2) hhs_store8(pe + 0x18, (uint8_t)(f0 & ~2));
    hhs_call_at5(c, HHS_M(SOUND_POST), pe, nm, 0, 0, 0);
    if (f0 & 2) hhs_store8(pe + 0x18, (uint8_t)(hhs_u8(pe + 0x18) | 2));
    c->x[8] = x8;
    hhs_scratch_end(c, sp0);
    return 1;
}
/* The stock functions are called through a64_lookup (the original of a hooked function), not through generated f_<vma> stubs:
   the stub generator scans this file's text whatever the #ifdef, so a written f_<vma> would add a stub to the Standard DLL. */
#define HM_STOCK(vma) a64_lookup(vma##ULL)(c)

/* the three looks' values, bit-exact: [state 0 normal, state 1 light brown, blue][vec3][word] */
static const uint32_t BL_S[3][3][3] = {
    { {0x3d21fb3c, 0x3ca63434, 0x3bc6354b}, {0x3b9c87fe, 0x3b46eb61, 0x3b33070b}, {0x3db59110, 0x3d73c210, 0x3d2796b2} },
    { {0x3e3ce703, 0x3d810b66, 0x3c89afa0}, {0x3e99e0e1, 0x3e29186a, 0x3cf2212d}, {0x3e0ae377, 0x3cc5e63b, 0x3b46eb61} },
    { {0x3ca0a0a1, 0x3ca0a0a1, 0x3dd8d8d9}, {0x3d171965, 0x3ddb2eee, 0x3ebb8577}, {0x3e10a753, 0x3e8014c0, 0x3f469c49} },
};
static uint32_t bl_open;   /* the open (id = opens + 1) the per-open state below belongs to */
static int bl_reflog, bl_lflog, bl_flog;   /* a refusal / leftover / frame read already logged in this open */
static void bl_sync_open(void) {
    const uint32_t id = input.opens + 1;
    if (bl_open == id) return;
    bl_open = id; bl_reflog = 0; bl_lflog = 0; bl_flog = 0;
}
static int sp_not_ready(uint64_t screen) {   /* nonzero: the drawer's screen is not in a state the cursor update has finished with */
    if (!masq_on() || !mask_mode || !mask_screen || screen != mask_screen) return 1;
    if (!prompt_drawer_open() || !prompt_open_ok() || sp_tile_scr != mask_screen || tile_count < 2) return 1;
    const uint64_t a = hhs_u64(screen + 0x60), b = hhs_u64(screen + 0x20), d = hhs_u64(screen + 0x18);
    if (!a || hhs_u32(a + 0x10)) return 1;
    if (!b || hhs_u8(b + 0x3a) != 2) return 1;
    if (!d || ((hhs_u8(d + 0x1a5) >> 7) & 1) || hhs_u8(d + 0x1a6) != 2) return 1;
    return hhs_u8(screen + 0x29c) & 1;
}
/* the tile k of the open list, read fresh from the game's own lists; its layout root in *rootp; 0 when any link is not proven */
static uint64_t fresh_tile(Ctx *c, uint64_t screen, int k, uint64_t *rootp) {
    const uint64_t slide = hhs_u64(screen + 0x68), lt = hhs_u64(screen + 0x20);
    if (!plausible(slide) || !plausible(lt)) return 0;
    const uint64_t list = hhs_u64(slide + 0x30), grid = hhs_u64(lt + 0x28);
    if (!plausible(list) || !plausible(grid) || k < 0 || (uint32_t)k >= hhs_u32(list + 0x124)) return 0;
    const uint64_t gs = hhs_call(c, GRID_SLOT_AT, list, (uint64_t)k);
    if (!plausible(gs)) return 0;
    const uint64_t key = hhs_u64(gs + 0xa0);
    if (!plausible(key)) return 0;
    const uint64_t tile = hhs_call(c, TILE_AT, grid, key);
    if (!plausible(tile) || hhs_u64(tile + 0x20) != key) return 0;
    const uint64_t lay = hhs_u64(key + 0x80);
    if (!plausible(lay) || hhs_u16(lay + 0x13c) != 23) return 0;
    const uint64_t root = hhs_u64(lay + 0x100);
    if (!root) return 0;
    *rootp = root;
    return tile;
}
static void bl_refuse(const char *why) {
    if (bl_reflog) return;
    bl_reflog = 1;
    mlog("tile looks: no write (%s)", why);
}
/* which of the three looks a vec3's words are, -1 when none */
static int bl_class(const uint32_t *w, int j) {
    for (int s = 0; s < 3; s++) if (w[0] == BL_S[s][j][0] && w[1] == BL_S[s][j][1] && w[2] == BL_S[s][j][2]) return s;
    return -1;
}
/* the three vec3s of a root, read now: 9 words in w, 0 when a block is not plausible or a vec3 is none of the known looks */
static int bl_read(uint64_t root, uint32_t w[9], uint64_t a[3], int cls[3]) {
    const uint64_t b4 = hhs_u64(root + 4 * 0xb0 + 8), b5 = hhs_u64(root + 5 * 0xb0 + 8);
    if (!plausible(b4) || !plausible(b5)) return 0;
    a[0] = b4 + 0x10; a[1] = b4 + 0x20; a[2] = b5 + 0x20;
    for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) w[j * 3 + i] = hhs_u32(a[j] + 4 * i);
    for (int j = 0; j < 3; j++) { cls[j] = bl_class(w + 3 * j, j); if (cls[j] < 0) return 0; }
    return 1;
}
static void bl_write(const uint64_t a[3], const int cls[3], int want) {
    for (int j = 0; j < 3; j++) {
        if (cls[j] == want) continue;
        for (int i = 0; i < 3; i++) hhs_store32(a[j] + 4 * i, BL_S[want][j][i]);
    }
}
static void bl_look(uint64_t root, int want) {
    uint32_t w[9]; uint64_t a[3]; int cls[3];
    if (want < 0 || want > 2) return;
    if (!bl_read(root, w, a, cls)) { bl_refuse("the tile's colours are not known"); return; }
    bl_write(a, cls, want);
}
static void bl_one(Ctx *c, uint64_t screen, int k, int want) {
    uint64_t root = 0;
    const uint64_t tile = fresh_tile(c, screen, k, &root);
    if (!tile || tile != sp_tile[k]) { bl_refuse("the tile is not the recorded one"); return; }
    bl_look(root, want);
}
static void bl_tick(Ctx *c, uint64_t screen) {
    bl_sync_open();
    for (int k = 0; k < 16 && k < tile_count; k++)
        if (sp_tile[k]) bl_one(c, screen, k, hm_tile_look(tile_mask[k], rec_cur, rec_shown, mk_item, mk_choice, -1));
}
/* The opening frames: the tile looks are written straight onto the tiles this open recorded, proven the way the setup hook proves its tile
   (its key, a type 23 layout, its root), without the cursor update's ready checks. The first frames of an open are not "ready", and the
   game's own select / cursor-state calls leave the opening cursor tile at its normal look until the ready update's bl_tick re-applies it. */
static void bl_early(void) {
    if (!masq_on() || !mask_mode || !mask_screen || sp_tile_scr != mask_screen || tile_count < 2 || !prompt_drawer_open()) return;
    bl_sync_open();
    mark_sync();
    for (int k = 0; k < 16 && k < tile_count; k++) {
        const uint64_t tl = sp_tile[k];
        if (!tl) continue;
        const uint64_t key = hhs_u64(tl + 0x20);
        if (!plausible(key)) continue;
        const uint64_t lay = hhs_u64(key + 0x80);
        if (!plausible(lay) || hhs_u16(lay + 0x13c) != 23) continue;
        const uint64_t root = hhs_u64(lay + 0x100);
        if (!root) continue;
        bl_look(root, hm_tile_look(tile_mask[k], rec_cur, rec_shown, mk_item, mk_choice, -1));
    }
}
static int bl_final(int k) {   /* the look a tile ends the open with: the release's, when this open has one */
    if (fin_open == input.opens + 1) return hm_tile_look(tile_mask[k], rec_cur, rec_shown, fin_mk, fin_ch, fin_cursor);
    return hm_tile_look(tile_mask[k], rec_cur, rec_shown, -1, HM_CH_EQUIP, -1);
}
static int bl_ready_close(void) { return masq_on() && mask_mode && bl_open == input.opens + 1 && mask_screen && sp_tile_scr == mask_screen; }
static void bl_close(Ctx *c) {   /* before the game's close State call: every tile's final look */
    if (!bl_ready_close()) return;
    for (int k = 0; k < 16 && k < tile_count; k++) if (sp_tile[k]) bl_one(c, mask_screen, k, bl_final(k));
}
static void bl_reapply(Ctx *c, uint64_t tl) {   /* after the game's close State / Assign call: the tile the game passed gets its final look again */
    (void)c;
    if (!bl_ready_close()) return;
    for (int k = 0; k < 16 && k < tile_count; k++) {
        if (sp_tile[k] != tl) continue;
        const uint64_t key = hhs_u64(tl + 0x20);
        if (!plausible(key)) return;
        const uint64_t lay = hhs_u64(key + 0x80);
        if (!plausible(lay) || hhs_u16(lay + 0x13c) != 23) return;
        const uint64_t root = hhs_u64(lay + 0x100);
        if (!root) return;
        bl_look(root, bl_final(k));
        return;
    }
}
/* outside the mask drawer a tile the stock State call has just set must carry that State's colours: if it carries one of ours instead
   (a pooled tile left blue or brown), the State's values are written; a colour that is none of the known looks is never written */
static void bl_leftover(uint64_t tl, int n) {
    if (n != 0 && n != 1) return;
    const uint64_t key = hhs_u64(tl + 0x20);
    if (!plausible(key)) return;
    const uint64_t lay = hhs_u64(key + 0x80);
    if (!plausible(lay) || hhs_u16(lay + 0x13c) != 23) return;
    const uint64_t root = hhs_u64(lay + 0x100);
    if (!root) return;
    uint32_t w[9]; uint64_t a[3]; int cls[3];
    if (!bl_read(root, w, a, cls)) {
        if (!bl_lflog) { bl_lflog = 1; mlog("tile looks: a tile outside the drawer was left as it is%s", ""); }
        return;
    }
    bl_write(a, cls, n);
}
static int hm_tile_frame(uint64_t tl) {   /* the tile's current State frame, 0 or 1 */
    const uint64_t an = hhs_u64(tl + 0x38);
    if (!plausible(an)) return 0;
    const uint64_t in = hhs_u64(an + 0x20);
    if (!plausible(in)) return 0;
    const uint32_t bits = hhs_u32(in + 0x18);
    float f; memcpy(&f, &bits, sizeof f);
    if (f > -0.01f && f < 0.01f) return 0;
    if (f > 0.99f && f < 1.01f) return 1;
    bl_sync_open();
    if (!bl_flog) { bl_flog = 1; mlog("tile looks: a tile's frame is not 0 or 1, read as 0%s", ""); }
    return 0;
}
static int tile_index(uint64_t tl) {
    if (!tl) return -1;
    for (int k = 0; k < 16; k++) if (sp_tile[k] == tl) return k;
    return -1;
}
/* the cursor update (main+0x33C9270, replace): the game's own update first, then this frame's A feedback and tile looks */
int hm_grid_update(Ctx *c) {
    const uint64_t screen = c->x[0];
    HM_STOCK(0x833e9270);
    if (sp_not_ready(screen)) { if (screen == mask_screen) bl_early(); return 1; }
    mark_sync();
    if (sp_asg) {   /* an A press: the Assign animation on the cursor tile, once per press */
        sp_asg = 0;
        int ck = -1;
        for (int k = 0; k < 16 && k < tile_count; k++) if (sp_tile[k] && cur_item >= 0 && tile_mask[k] == cur_item) { ck = k; break; }
        if (ck >= 0) {
            uint64_t root = 0;
            const uint64_t tile = fresh_tile(c, screen, ck, &root);
            if (tile && tile == sp_tile[ck]) hhs_call(c, TILE_ASSIGN_PLAY, tile, 0);
        }
    }
    bl_tick(c, screen);
    if (sp_snd) {   /* an A press: the Equipment sound of the marked item; the game's own mc_ChangeItem sound on the drawer's emitter if that cannot be posted */
        sp_snd = 0;
        if (mk_item >= 0 && equip_sound(c, mk_item == HM_LENS ? HM_SND_LENS : HM_SND_MASK, mk_choice == HM_CH_EQUIP ? 1 : 2)) {
            mlog("A sound: the Equipment sound%s", mk_choice == HM_CH_EQUIP ? " (equip)" : " (unequip)");
        } else {
            const uint64_t d = hhs_u64(screen + 0x18), e = plausible(d) ? hhs_u64(d + 0x198) : 0, obj = plausible(e) ? hhs_u64(e + 8) : 0;
            uint64_t sp0; const uint64_t buf = hhs_scratch(c, &sp0, 0x40);
            if (buf && plausible(obj)) {
                const uint64_t x8 = c->x[8];
                c->x[8] = buf;
                hhs_call_at5(c, HHS_M(SOUND_POST), obj, HHS_M(SOUND_NAME), 0, 0, 0);
                c->x[8] = x8;
            }
            hhs_scratch_end(c, sp0);
            mlog("A sound: the drawer's own (the Equipment sound could not be posted)%s", "");
        }
    }
    return 1;
}
/* the close's State call (main+0x33C9B9C -> 0x33BCE60) and Assign call (0x33C9BA4 -> 0x33BCF90), on the tile the game passed */
void hm_close_state(Ctx *c) {
    if (masq_on() && mask_mode && sp_tile_scr == mask_screen && tile_index(c->x[0]) >= 0) c->x[1] = (uint64_t)hm_tile_frame(c->x[0]);
    bl_close(c);
    const uint64_t tl = c->x[0];
    HM_STOCK(0x833dce60);
    bl_reapply(c, tl);
}
/* The HUD item bounce (brief 02). The close of a drawer that changed the worn item leaves a pending hop. The HUD guide's update (0x2D4970, x0 = the guide G)
   calls SetUsing(up item [G+0x68], using [G+0x120], animate) at 0x2D4D94: the first such call after the close, for the item the HUD shows, is passed animate = 0
   (the item changes without its bounce), and the bounce itself is made 150 ms later from the entry hook of the same update function (never from a stored
   pointer: x0 must be G again). The timing decisions are hm_hop_hold / hm_hop_step. */
void hm_head_using(Ctx *c) {
    if (masq_on() && hop_pending_ns) {
        const uint64_t g = c->x[19];
        const int64_t now = hos_now_ns();
        if (hm_hop_hold(hop_pending_ns, now, plausible(g) && hhs_u64(g + 0x68) == c->x[0])) {
            c->x[2] = 0;
            hop_g = g; hop_due_ns = now + HM_HOP_DELAY_NS; hop_pending_ns = 0;
            mlog("bounce: the HUD item changes without its animation, the bounce follows%s", "");
        } else if (now - hop_pending_ns > HM_HOP_HOLD_NS) hop_pending_ns = 0;   /* too old: dropped */
    }
    HM_STOCK(0x833dacf0);
}
void hm_head_update(Ctx *c) {
    if (!hop_due_ns) return;   /* most frames: this one comparison */
    const int64_t now = hos_now_ns();
    const int st = hm_hop_step(hop_due_ns, now, c->x[0] == hop_g);
    if (st == HM_HOP_WAIT) return;
    hop_due_ns = 0;
    if (st != HM_HOP_FIRE) { mlog("bounce: dropped (the HUD guide did not come back)%s", ""); return; }
    const uint64_t g = hop_g, up = plausible(g) ? hhs_u64(g + 0x68) : 0;
    if (!plausible(up)) return;
    hhs_call_at5(c, HHS_M(0x33BACF0), up, hhs_u8(g + 0x120), 1, 0, 0);
    mlog("bounce: done%s", "");
}
void hm_close_assign(Ctx *c) {
    if (masq_on() && mask_mode && sp_close_a) return;   /* an A press in this open: the close's Assign animation is skipped */
    const uint64_t tl = c->x[0];
    HM_STOCK(0x833dcf90);
    bl_reapply(c, tl);
}
#endif

#ifdef HM_QUICK_TOGGLE
/* Quick Toggle: when gameplay starts (the gate's rising edge) with no mask recorded and one of the eight shop masks held, the first
   held one (shelf / By Type order) is recorded as the drawer does, then hidden with the game's own on/off, so the HUD icon is there */
static void qt_tick(Ctx *c) {
    static LONG gate_was;
    const LONG g = gate_open, rising = g && !gate_was;
    gate_was = g;
    const uint64_t pc = hhs_u64(HHS_M(POUCH_CELL)), pouch = plausible(pc) ? hhs_u64(pc) : 0;
    mark_sync();
    prompt_tick(c);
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
#ifdef HM_QUICK_TOGGLE
    if (m == HM_LENS && !lens_have) { unstyle(c, slot); f_80a95ef0(c); return; }   /* no name offered: the game's own icon for its own entry, no call that takes a name */
#endif
    c->x[2] = 0xffffffffULL;   /* -1: no item texture is queued for this slot */
    f_80a95ef0(c);
    style_icon(c, slot, 1);
    note_styled(slot);
#ifdef HM_QUICK_TOGGLE
    {   /* the drawer's tile, recorded for the looks: only a tile whose layout the game has built as a type 23 layout with a root */
        const uint64_t ta = hhs_u64(slot + 0x20), tlay = plausible(ta) ? hhs_u64(ta + 0x80) : 0;
        if (plausible(tlay) && hhs_u16(tlay + 0x13c) == 23 && hhs_u64(tlay + 0x100) && idx < 16 && mask_screen) {
            for (int j = 0; j < 16; j++) if (sp_tile[j] == slot) sp_tile[j] = 0;
            sp_tile[idx] = slot; sp_tile_scr = mask_screen;
        }
    }
#endif
    {   /* the game's setup leaves a tile's icon frame alone for item -1, so a pooled tile kept its last frame (35 draws the amiibo logo) */
        const uint64_t pat = hhs_u64(slot + TILE_PATTERN);
        if (plausible(pat)) hhs_call_xy(c, SET_FRAME, pat, 0.0f, 0.0f);
    }
    const uint64_t part = hhs_u64(slot + 0x80);
    const uint64_t rep = plausible(part) ? hhs_u64(part + 0x30) : 0, sh = plausible(part) ? hhs_u64(part + 0x38) : 0;
    uint64_t sp0; const uint64_t s = hhs_scratch(c, &sp0, 0xc0);
    if (s) {
        if (plausible(rep)) hhs_call5(c, ICON_REQUEST, rep, str_obj(s, TNAME(m), 0), 1, 0, 0);
        if (plausible(sh)) hhs_call5(c, ICON_REQUEST, sh, str_obj(s + 0x60, TNAME(m), "_Sh"), 1, 0, 0);
    }
    hhs_scratch_end(c, sp0);
}

#ifdef HM_QUICK_TOGGLE
/* a tile setup's State call (main+0x33CA504 -> 0x33BCE60): in the mask drawer the State is the tile's current frame and the tile's look
   follows; in any other drawer a tile left blue or brown is put back to the State the game passed */
void hm_tile_equip(Ctx *c) {
    const int mode = masq_on() && mask_mode && sp_tile_scr == mask_screen;
    const uint64_t tl = c->x[0];
    const int k = mode ? tile_index(tl) : -1;
    if (k >= 0) { mark_sync(); c->x[1] = (uint64_t)hm_tile_frame(tl); }
    const int stn = (int)c->x[1];
    HM_STOCK(0x833dce60);
    if (!mode) { if (masq_on()) bl_leftover(tl, stn); return; }
    if (k < 0 || k >= tile_count) return;
    bl_sync_open();
    const uint64_t key = hhs_u64(tl + 0x20);
    if (!plausible(key)) return;
    const uint64_t lay = hhs_u64(key + 0x80);
    if (!plausible(lay) || hhs_u16(lay + 0x13c) != 23) return;
    const uint64_t root = hhs_u64(lay + 0x100);
    if (!root) return;
    bl_look(root, hm_tile_look(tile_mask[k], rec_cur, rec_shown, mk_item, mk_choice, -1));
}
#endif

/* the name refresh (whole function, main+0x33C8F50; part, selection): the game's own refresh wrote the held mask's name on
   every copied tile; the tile's real mask is written the way the game does it - its message key (the actor name, or the
   label 0xA745F0 makes when the game says the item uses one), so the name is the game's own, in the game's language */
int hm_name(Ctx *c) {
    if (!masq_on() || !mask_mode || tile_count < 2 || !mask_screen || c->x[0] != mask_screen) return 0;
    const uint64_t screen = c->x[0];
#ifdef HM_QUICK_TOGGLE
    /* the open's own refresh (returns to main+0x33C8D28, 0x33C8EE4, 0x33C8F18) comes right after the select call and carries the game's index:
       it names the tile the drawer opens on (hm_select's), not that index */
    const uint64_t lr = c->x[30];
    const int open_site = lr == RA(0x33C8D28) || lr == RA(0x33C8EE4) || lr == RA(0x33C8F18);
    const uint32_t sel = (uint32_t)hm_caption_tile((int)c->x[1], open_site, open_tile, (int)tile_count);
#else
    const uint32_t sel = (uint32_t)c->x[1];
#endif
    f_833e8f50(c);
    if (sel >= (uint32_t)tile_count) return 1;
#ifdef HM_QUICK_TOGGLE
    mark_sync();   /* presses before this move belong to the tile the cursor leaves */
    cur_item = (int)tile_mask[sel];   /* the tile under the cursor for this open: the label and the A mark read it */
#endif
    const uint64_t lay = hhs_u64(screen + 0x20), pc = hhs_u64(HHS_M(POUCH_CELL)), pouch = plausible(pc) ? hhs_u64(pc) : 0;
    if (!plausible(lay) || !plausible(pouch)) return 1;
    const int m = tile_mask[sel];
#ifdef HM_QUICK_TOGGLE
    if (m == HM_LENS && !lens_have) return 1;   /* no name offered: the game's own refresh wrote the Lens entry's own name */
#endif
    uint64_t sp0; const uint64_t s = hhs_scratch(c, &sp0, 0x1c0);
    if (s) {
        const uint64_t nm = str_obj(s + 0x10, TNAME(m), 0);
        const uint32_t id = (uint32_t)hhs_call(c, ITEM_ID, pouch, nm);
        const int uses_label = (hhs_call(c, ITEM_USES_LABEL, pouch, id) & 1) || id == 0x1e;
        const uint64_t desc = s + 0x100, key = s + 0x60;
        if (uses_label) {
            hhs_store64(s + 0x08, hhs_u64(HHS_M(LABEL_DEFAULT)));
            hhs_call5(c, ITEM_LABEL, pouch, s + 0x08, id, 0, 0);
            hhs_store64(key, key + 0x0c); hhs_store32(key + 8, 0x40); hhs_store8(key + 0x0c, 0);
            hhs_call(c, STR_COPY, key, s + 0x08);
            hhs_store8(key + 0x0c + 0x3f, 0);
        } else str_obj(key, TNAME(m), 0);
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
#ifdef HM_QUICK_TOGGLE
    open_tile = -1;   /* set below when the cursor tile is chosen; the open-time caption reads it */
    cur_item = -1; rec_cur = -1; rec_shown = 0;   /* this open's own record and cursor item (set below) */
#endif
    if (masq_on() && mask_mode && tile_count > 1) {
        uint64_t sp0; const uint64_t s = hhs_scratch(c, &sp0, 0x40);
        int shown = 0, want = s ? current_mask(c, last_pouch, s, &shown) : -2;
        hhs_scratch_end(c, sp0);
#ifdef HM_QUICK_TOGGLE
        rec_cur = want; rec_shown = shown;   /* the record as the drawer opens; the first choice of an item is read from it */
#endif
        if (want < 0 && toggle_last1) want = (int)toggle_last1 - 1;
        if (want < 0) want = (int)held_listed1 - 1;
#ifdef HM_QUICK_TOGGLE
        {
            const int at = hm_cursor_tile(want, tile_mask, (int)tile_count);
            if (at >= 0) {
                c->x[1] = (uint64_t)at; open_tile = at; cur_item = (int)tile_mask[at];
                if (focus_logged != input.opens + 1) { focus_logged = input.opens + 1; mlog("focus: the drawer starts on %s", mname(want)); }
            }
        }
#else
        for (LONG i = 0; i < tile_count; i++)
            if ((int)tile_mask[i] == want) {
                c->x[1] = (uint64_t)i;
                if (focus_logged != input.opens + 1) { focus_logged = input.opens + 1; mlog("focus: the drawer starts on %s", masks[want]); }
                break;
            }
#endif
    }
#ifdef HM_QUICK_TOGGLE
    else if (masq_on() && mask_mode && tile_count == 1) {   /* a one-tile drawer: the cursor cannot move, but A and the label still need the record and the item */
        uint64_t sp0; const uint64_t s = hhs_scratch(c, &sp0, 0x40);
        int shown = 0; const int rec = s ? current_mask(c, last_pouch, s, &shown) : -2;
        hhs_scratch_end(c, sp0);
        rec_cur = rec; rec_shown = shown; cur_item = (int)tile_mask[0];
    }
#endif
    f_83794350(c);
#ifdef HM_QUICK_TOGGLE
    bl_early();   /* the tiles may have been set up before this select: the record is known now */
#endif
}
