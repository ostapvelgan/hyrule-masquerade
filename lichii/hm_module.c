/* Hyrule Masquerade (Lichii) test 0.2 - the module's handlers (an independent implementation; nothing from Mask Menu
 * Unlock). Hold D-pad Up: the game's own Quick Select opens in "mask mode": the equipment array (where the eight masks
 * live, EquipmentArray/12) filtered to the masks Link owns and can wear, with their own icons; on release the aimed mask
 * is equipped with the game's own equip-by-name and change notification. Hyrule Armory Sync stays in charge of L.
 *
 * Every hook is a function entry the suite's Armory Sync does not patch (Sync patches the call sites), so the two chain:
 * outside mask mode each handler continues the game's own code exactly (the stub replays the entry instruction).
 * The dispatcher (glue.s) passes the saved registers r[0..30]; a handler returns
 *   HM_CONTINUE (run the native function), HM_RETURN (return to the caller, x0 = r[0]) or HM_TAIL (jump to *target). */
#include <stdint.h>
#include <stddef.h>
#include "hm_input.h"

#ifndef HM_DIAG
#define HM_DIAG 1   /* test-round traces; release builds: -DHM_DIAG=0 */
#endif

enum { HM_CONTINUE = 0, HM_RETURN = 1, HM_TAIL = 2 };

/* ---- the build's addresses (main-relative, build E0F3CCFA; checked against the game's code by build_lichii.py) ---- */
enum {
    SITE_INPUT = 0x36A358, SITE_UI = 0x338B4C0, SITE_CONTAINER = 0xA6F730, SITE_ENTRY = 0xA6EF20, SITE_ARRAY = 0xA6F690,
    SITE_FILTER = 0x596AF0, SITE_ASSIGN = 0x1211C00, SITE_ICON = 0xA75EF0,
    LR_UI = 0x340A4B8, LR_CONTAINER = 0xA6E154, LR_ENTRY = 0xA6E1BC, LR_FILTER = 0xA6E1E8,
    LR_ARRAY_OPEN = 0x33C8C94, LR_ARRAY_2 = 0x33C8F8C, LR_ARRAY_3 = 0x33C9EBC, LR_ARRAY_4 = 0x33CA170,
    LR_ASSIGN_OPEN = 0x33C8ED8, LR_ASSIGN_CLOSE = 0x33C9AB8, LR_ICON = 0x33CA290,
    SITE_SORT = 0x20FD90, LR_SORT = 0xA6E178, SITE_COUNT = 0x32FF014,
    GAME_DATA_CELL = 0x4C7E180, GET_ENUM = 0x7E73D0,
    READ_EQUIPPED = 0xA7A860, MASK_VISIBLE = 0x2D04A0, CLEAR_MASK = 0x33A6A40, POUCH_STRUCT = 0x3BC0,  /* (Codex's service) */
    SITE_GUIDE = 0x208350, LR_GUIDE = 0x33F9594,               /* the sort panes' setup, called at the Quick Select's open */
    POUCH_CELL = 0x4C7E0D0, PUSH_TO_POUCH = 0x110D570,          /* the game's own PushToPouch node routine */
    ACTOR_INFO = 0x58ED10, ACTOR_POUCH_VALUE = 0x13FDD0,       /* its per-actor argument: info + 0x70 */
    SITE_TILES = 0xA6E250, SITE_NAME = 0x33C8F50,                /* the builder's last step (lock held); the name refresh */
    ITEM_ID = 0x33A6860, ITEM_USES_LABEL = 0x33A78C0, ITEM_LABEL = 0xA745F0, LABEL_DEFAULT = 0x4C7DAD0, STR_COPY = 0x2B5480,
    LR_SELECT_NONE = 0x33C8D1C, LR_SELECT_MISS = 0x33C8EBC, LR_SELECT_FOUND = 0x33C8F0C,   /* the open's starting tile */
    NAME_RESOLVE = 0x43C4A0,                                   /* (name path, layout, &out layout): steps into parts at '/' */
    MSG_SET = 0xA6AFE0, GUIDE_TEXT = 0xA67D10, MOVE_HIGHLIGHT = 0x33C9800,   /* message (file, label); a guide's T_Guide_00 */
    FIND_PANE = 0x43E1E0, TEXT_INIT = 0xA66F70, TEXT_SET = 0xA6A950, TEXT_APPLY = 0xA67D30,   /* (Armory Sync's label path) */          /* GameData manager; GetEnum(mgr, &value_hash, key_hash) */                  /* the list builder reads the Quick Select sort setting */
    EQUIP_ARRAY = 0xA6F790,                                    /* the container getter of array 1 (equipment) */
    OWNED_COUNT = 0x5963E0, EQUIP_NAME = 0xA7ACD0, EQUIP_EVENT = 0x33AC230, ICON_REQUEST = 0xA73920,
    SET_TRANSLATE = 0x20A3E0, SET_SCALE = 0xB29B20, SET_VISIBLE = 0x20AEA0,
    EVENT_CELL = 0x4C7E090, EVENT_RUNNING = 0xBCC100, SCREEN_CELL = 0x4C7E098, FIND_PLAYER_STATUS = 0x837240,
    SCREEN_OPEN = 0xA687F0,
};
#define PLAYER_STATUS_HASH 0x5C7F1C3CULL   /* Murmur3("PlayerStatus_00") */
#define MASK_MEMBER_HASH 0x300D8E63ULL     /* the equipped-mask member of the pouch struct */
#define MASK_QUEST_HASH 0xEA010310ULL     /* (= 3925934864, the save-data list's Hash) */      /* the Happy Mask Shop quest: GameData enum (NotReady .. Complete) */
#define ICON_SCALE 0.62379748f             /* the equipment frame scale Armory Sync uses (0x3f1fd130) */
#define ICON_X 6.5143161f                  /* (0x40d07507) */
#define ICON_Y -5.4285407f                 /* (0xc0adb6db) */

/* stub layout: build_lichii.py writes the same order; the dispatcher gets the stub's address in x17 */
extern uint64_t hm_main;          /* main's base (hm_init) */
extern const uint32_t hm_stub_offsets[15];


/* (characters, not pointers: the module has no relocations, so an absolute pointer table would point at link-time
   addresses; a 2-D array is reached PC-relative) */
static const char masks[8][24] = {
    "Armor_Child_Mask_Keaton", "Armor_Child_Mask_Skull", "Armor_Child_Mask_Spooky", "Armor_Child_Mask_Bunny",
    "Armor_Child_Mask_Goron", "Armor_Child_Mask_Zora", "Armor_Child_Mask_Gerudo", "Armor_Child_Mask_Truth",
};

/* the quest's 19 steps, as Murmur3 hashes of their names (GetEnum returns the value's hash) */
static const uint32_t quest_steps[19] = {
    0x57b849f0, 0x17bfaa46, 0x60c72303, 0x08afca92, 0xeb62add9, 0x0e5afad8, 0x129d5e69, 0x99929480, 0x6f917dfe, 0x27f660fe,
    0xb2f4850c, 0x0b956482, 0x5cde171f, 0x21d6fa38, 0x57867810, 0x93fac001, 0xee867c27, 0xa594ed54, 0x4c0a63f4,
};
/* the first quest step at which each mask (in masks[] order) can be borrowed at the shop: Keaton at Ready, Skull once
   Keaton is paid (Step01_Hint), Spooky after Skull (Step03_Hint), Bunny after Spooky (Step05_Hint), the other four
   after the Bunny Hood is paid (Step07_Hint) */
static const uint8_t unlock_step[8] = { 1, 3, 7, 11, 15, 15, 15, 15 };
static volatile int32_t quest_step1;          /* quest step + 1, read at each mask list build; 0 = unknown */

/* the names shown on the item-name line for each tile (English; the game's own names come from its messages) */
static const char mask_titles[8][16] = { "Keaton Mask", "Skull Mask", "Spooky Mask", "Bunny Hood", "Goron Mask", "Zora Mask",
                                          "Gerudo Mask", "Mask of Truth" };

static HmInput input;
/* the current mask list's tiles: tile i shows mask tile_mask[i]; only the held mask is a real pouch entry, the others are
   copies of its record that Masquerade adds under the builder's lock (as Armory Sync adds its Unequip blanks) */
static uint8_t tile_mask[8];
static volatile uint32_t tile_count;
static volatile int32_t held_listed1;        /* the mask the filter listed from the pouch, + 1 (0 none) */
static volatile uint64_t last_pouch;
static volatile uint32_t icon_idx1;          /* the tile index the slot setup (0x33CA110) is drawing, + 1 */
static uint32_t icon_logs, focused_open;
static volatile uint32_t text_logs;
static uint32_t pane_logs;         /* the pouch the latest mask list build used */
static uint32_t last_mask1;                  /* the mask Mask On/Off last took off, + 1 (0 = none) */
static volatile uint32_t gate_open;          /* the UI thread's verdict: plain gameplay, HUD up, no event */
static volatile uint32_t mask_mode;          /* the current list build is Masquerade's */
static volatile uint64_t mask_screen;        /* the Quick Select screen opened in mask mode */
static uint32_t log_lines;
static uint64_t input_ctl;                    /* the controller whose D-pad Up press is being handled */
static uint32_t prev_held, press_logs;
static uint32_t r_active;                     /* (diagnostic) R is held in the word the game sees, native or injected */
static uint32_t seen[40], seen_n, trace_sessions;
static uint64_t ctls[4];
static uint32_t last_held[4], change_logs, sync_logged;
static uint32_t list_logged_open, list_builds, sort_logged, count_logged;   /* (opens + 1 of the logged open; 0 = none) */

/* ---- small helpers ------------------------------------------------------------------------------------------------- */
static uint64_t M(uint32_t off) { return hm_main + off; }
static int plausible(uint64_t p) { return p >= 0x10000 && !(p & 7); }
static uint64_t rd64(uint64_t a) { return *(volatile uint64_t *)a; }
static uint32_t rd32(uint64_t a) { return *(volatile uint32_t *)a; }
static uint16_t rd16(uint64_t a) { return *(volatile uint16_t *)a; }
static uint8_t rd8(uint64_t a) { return *(volatile uint8_t *)a; }
static void wr64(uint64_t a, uint64_t v) { *(volatile uint64_t *)a = v; }
static void wr32(uint64_t a, uint32_t v) { *(volatile uint32_t *)a = v; }
static size_t slen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }

void hm_log(const char *s) {
    if (log_lines >= 900) return;
    log_lines++;
    register const char *x0 __asm__("x0") = s;
    register size_t x1 __asm__("x1") = slen(s);
    __asm__ volatile("svc #0x27" : "+r"(x0), "+r"(x1) : : "memory");   /* OutputDebugString */
}
static void log_name(const char *head, uint64_t str) {
    char b[128]; size_t n = 0;
    for (const char *h = head; *h && n < 64; ) b[n++] = *h++;
    for (int i = 0; str && i < 48; i++) { const char ch = (char)rd8(str + i); if (!ch) break; b[n++] = (ch < 0x20 || ch > 0x7e) ? '.' : ch; }
    b[n] = 0;
    hm_log(b);
}

static void log_hex(const char *head, uint64_t v, const char *tail) {
    char b[112]; size_t n = 0;
    for (const char *h = head; *h && n < 80; ) b[n++] = *h++;
    int started = 0;
    for (int i = 15; i >= 0; i--) {
        const int d = (int)(v >> (i * 4) & 15);
        if (d || started || i == 0) { started = 1; b[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); }
    }
    for (const char *t = tail; t && *t && n < 110; ) b[n++] = *t++;
    b[n] = 0;
    hm_log(b);
}

/* (diagnostic) while R is held for the game: each Masquerade hook, once per caller, with its return address */
static const char hook_names[13][12] = { "input", "ui", "container", "entry", "array", "filter", "assign", "icon", "sort", "count", "guide", "tiles", "name" };
static void trace(int hook, uint64_t lr) {
    if (!HM_DIAG) return;
    if (!r_active || hook < 2 || trace_sessions > 12) return;
    const uint32_t off = (lr >= hm_main && lr < hm_main + 0x3C47000) ? (uint32_t)(lr - hm_main) : 0x0FFFFFFFu;
    const uint32_t key = (uint32_t)hook << 28 | (off & 0x0FFFFFFFu);
    for (uint32_t i = 0; i < seen_n; i++) if (seen[i] == key) return;
    if (seen_n < 40) seen[seen_n++] = key;
    char head[48] = "[masquerade] trace: "; size_t n = 20;
    for (const char *h = hook_names[hook]; *h; ) head[n++] = *h++;
    const char *mid = off == 0x0FFFFFFFu ? " from outside main, lr 0x" : " from main+0x";
    for (const char *h = mid; *h && n < 46; ) head[n++] = *h++;
    head[n] = 0;
    log_hex(head, off == 0x0FFFFFFFu ? lr : off, mask_mode ? " (mask mode)" : "");
}

typedef uint64_t (*Fn5)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef uint64_t (*Fn8)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef void (*FnXY)(uint64_t, float, float);
typedef uint64_t (*Fn9)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
static uint64_t call5(uint32_t off, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e) { return ((Fn5)M(off))(a, b, c, d, e); }

/* the mask index of a guest string, -1 when none */
static int mask_of(uint64_t str) {
    if (str < 0x10000) return -1;
    for (int m = 0; m < 8; m++) {
        const char *n = masks[m]; int i = 0;
        for (; n[i]; i++) if ((char)rd8(str + i) != n[i]) break;
        if (!n[i] && !rd8(str + i)) return m;
    }
    return -1;
}

/* a game string object {char *, capacity} with its characters right after it */
typedef struct { uint64_t ptr; uint32_t cap; char buf[0x40]; } StrObj;
static void str_set(StrObj *o, const char *s, const char *suffix) {
    size_t n = 0;
    for (; s[n] && n < 0x30; n++) o->buf[n] = s[n];
    for (size_t k = 0; suffix && suffix[k] && n < 0x3f; k++) o->buf[n++] = suffix[k];
    o->buf[n] = 0;
    o->ptr = (uint64_t)o->buf; o->cap = 0x40;
}

/* ---- input (main+0x36A358) and the gate (UI update, main+0x338B4C0 called from 0x340A4B4) ----------------------------- */
static uint64_t ticks(void) { uint64_t v; __asm__ volatile("mrs %0, cntpct_el0" : "=r"(v)); return v; }
static uint64_t freq(void) { uint64_t v; __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(v)); return v ? v : 19200000; }

static void log_bits(const char *head, uint32_t v) {
    char b[64]; size_t n = 0;
    for (const char *h = head; *h && n < 48; ) b[n++] = *h++;
    for (int i = 7; i >= 0; i--) { const int d = (int)(v >> (i * 4) & 15); b[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); }
    b[n] = 0;
    hm_log(b);
}

static void on_input(uint64_t *r) {
    const uint64_t ctl = r[19];
    int idx = -1;
    for (int i = 0; i < 4; i++) {
        if (ctls[i] == ctl) { idx = i; break; }
        if (!ctls[i]) { ctls[i] = ctl; idx = i; if (HM_DIAG) log_hex("[masquerade] controller seen: 0x", ctl, ""); break; }
    }
    if (HM_DIAG && idx >= 0) {   /* (diagnostic 0.4: every change of each controller's held word, before Masquerade touches it) */
        const uint32_t h = (uint32_t)r[8] & ~HM_STICKS;
        if (h != last_held[idx] && change_logs < 300) {
            change_logs++;
            char head[40] = "[masquerade] ctl#0 held 0x"; head[17] = (char)('0' + idx);
            log_hex(head, h, "");
        }
        last_held[idx] = h;
    }
    if (HM_DIAG && !sync_logged && gate_open) {   /* (the controllers Armory Sync reads L from: [[[main+0x4C7EF30]] + 0xB0/0xD0/0xD8]) */
        sync_logged = 1;
        const uint64_t a = rd64(M(0x4C7EF30)), b = plausible(a) ? rd64(a) : 0;
        if (plausible(b)) {
            log_hex("[masquerade] sync controller +0xB0: 0x", rd64(b + 0xB0), "");
            log_hex("[masquerade] sync controller +0xD0: 0x", rd64(b + 0xD0), "");
            log_hex("[masquerade] sync controller +0xD8: 0x", rd64(b + 0xD8), "");
        } else hm_log("[masquerade] sync controller cell not readable");
    }    if (input.phase != HM_IDLE && input_ctl && ctl != input_ctl) return;   /* another controller: untouched */
    input_ctl = ctl;
    const HmInput was = input;
    const uint32_t held = (uint32_t)r[8];
    if (HM_DIAG && input.phase == HM_OPEN && press_logs < 40) {   /* (diagnostic: buttons newly pressed while the selector is open) */
        const uint32_t pressed = held & ~prev_held & ~HM_STICKS & ~HM_UP;
        if (pressed) { press_logs++; log_bits("[masquerade] pressed in the selector: bits 0x", pressed); }
    }
    prev_held = held;
    const uint32_t out = hm_input_step(&input, held, ticks(), freq() / 5, gate_open);
    r[8] = (r[8] & ~0xffffffffULL) | out;
    const uint32_t r_now = (out & HM_R) != 0;
    if (r_now && !r_active) {
        trace_sessions++; seen_n = 0;
        if (trace_sessions <= 12) log_hex(input.phase == HM_OPEN ? "[masquerade] trace: R held (injected for D-pad Up), word 0x" : "[masquerade] trace: R held (the player's own), word 0x", out, "");
    } else if (!r_now && r_active && trace_sessions <= 12) {
        log_hex("[masquerade] trace: R released; distinct hook callers seen: ", seen_n, "");
        if (input.opens + 1 == list_logged_open) log_hex("[masquerade] trace: mask list builds during this open: ", list_builds, "");
    }
    r_active = r_now;    if (input.opens != was.opens) hm_log("[masquerade] D-pad Up held: opening the mask selector (R)");
    if (input.taps != was.taps) hm_log("[masquerade] D-pad Up tap: nothing (Mask On/Off is Y in the selector)");
    if (input.cancels != was.cancels) hm_log("[masquerade] B: cancelled (the current mask stays)");
    if (input.toggles != was.toggles) hm_log("[masquerade] Y: Mask On/Off - closing the selector");
    if (input.phase == HM_TOGGLE_TAP && was.phase != HM_TOGGLE_TAP) hm_log("[masquerade] Mask On/Off: replaying the game's D-pad Up");
    if (input.closes != was.closes) hm_log(input.equip_ok ? "[masquerade] released: equipping the aimed mask" : "[masquerade] released without aiming: nothing changes");
}
static int read_quest(void);
static int unlocked(int m);

/* Add one mask to the inventory as the game's PushToPouch node does (count 1, no get-demo). 1 = it is owned afterwards. */
static int push_mask(uint64_t pouch, int m) {
    StrObj o; str_set(&o, masks[m], 0);
    const uint64_t info = call5(ACTOR_INFO, (uint64_t)&o, 0, 0, 0, 0);
    if (!plausible(info)) { log_name("[masquerade] add: no actor data for ", (uint64_t)o.buf); return 0; }
    uint32_t value = 0;
    if (!(call5(ACTOR_POUCH_VALUE, (uint64_t)&value, info + 0x70, 0, 0, 0) & 1)) { log_name("[masquerade] add: no pouch value for ", (uint64_t)o.buf); return 0; }
    str_set(&o, masks[m], 0);
    ((Fn9)M(PUSH_TO_POUCH))(pouch, (uint64_t)&o, value, 1, 8, 0, 0, 0, 0);
    str_set(&o, masks[m], 0);
    const int owned = (int32_t)(uint32_t)call5(OWNED_COUNT, pouch, (uint64_t)&o, 1, 0, 0) >= 1;
    log_name(owned ? "[masquerade] added to the inventory: " : "[masquerade] add did not take: ", (uint64_t)o.buf);
    return owned;
}

/* Once per open, when the shortcut cursor is ready (Armory Sync's checks of the stock cursor update): the Y guide is written
   again, because the screen's own open steps put "Sort" back after the sort-window setup where it is first written. */
static void set_guide(uint64_t screen, int mask);
static volatile uint64_t guide_outer;
static uint32_t ready_open;
static void when_ready(void) {
    const uint64_t part = mask_screen;
    if (!mask_mode || !part || tile_count < 2 || ready_open == input.opens + 1) return;
    if (input.phase != HM_OPEN && input.phase != HM_CANCELLED) return;
    const uint64_t a = rd64(part + 0x60), b = rd64(part + 0x20), d = rd64(part + 0x18);
    if (!plausible(a) || rd32(a + 0x10) || !plausible(b) || rd8(b + 0x3a) != 2 || !plausible(d) || (rd8(d + 0x1a5) >> 7 & 1) ||
        rd8(d + 0x1a6) != 2 || (rd8(part + 0x29c) & 1))
        return;   /* not ready yet: tried again next frame */
    ready_open = input.opens + 1;
    set_guide(part, 1);   /* (the part's inner layout holds the guides the player sees) */
}
static void on_ui(void) {
    /* the suite's HUD gate (hhs_hud_visible): EventMgr idle, no event running, the PlayerStatus screen open */
    uint32_t ok = 0;
    const uint64_t ec = rd64(M(EVENT_CELL)), ev = plausible(ec) ? rd64(ec) : 0;
    if (plausible(ev) && !(rd32(ev + 0xb8) >> 14 & 1) && !(call5(EVENT_RUNNING, ev, 0, 0, 0, 0) & 1)) {
        const uint64_t sc = rd64(M(SCREEN_CELL)), screens = plausible(sc) ? rd64(sc) : 0;
        if (plausible(screens)) {
            const uint64_t ps = call5(FIND_PLAYER_STATUS, screens, PLAYER_STATUS_HASH, 0, 0, 0);
            if (plausible(ps) && (rd8(ps + 0x1a8) & 1)) ok = call5(SCREEN_OPEN, ps, 0, 0, 0, 0) & 1;
        }
    }
    gate_open = ok;
    when_ready();

}

/* (diagnostic, once per open) why the quest could not be read: getter result and the value hash it returned */
static uint32_t quest_diag_open;
static void quest_diag(uint32_t ok, uint32_t v) {
    if (quest_diag_open == input.opens + 1) return;
    quest_diag_open = input.opens + 1;
    log_hex(ok == 0xC0 ? "[masquerade] quest: GameData manager not reachable" : ok ? "[masquerade] quest: unknown step, value hash 0x" : "[masquerade] quest: getter returned false, value 0x", v, "");
}

/* the Happy Mask Shop quest step, -1 when unreadable */
static int read_quest(void) {
    /* as the game's own callers: x0 = [[main+0x4C7E180]] (the cell holds a pointer to the manager pointer) */
    const uint64_t cell = rd64(M(GAME_DATA_CELL)), mgr = plausible(cell) ? rd64(cell) : 0;
    if (!plausible(mgr)) { quest_diag(0xC0, 0); return -1; }
    uint32_t v = 0;
    const uint32_t ok = (uint32_t)call5(GET_ENUM, mgr, (uint64_t)&v, MASK_QUEST_HASH, 0, 0) & 1;
    for (int i = 0; i < 19; i++) if (quest_steps[i] == v) return i;
    quest_diag(ok, v);
    return -1;
}
static int unlocked(int m) { const int q = quest_step1 - 1; return q >= 0 && q >= unlock_step[m]; }

/* ---- the Quick Select in mask mode -------------------------------------------------------------------------------------- */
static int on_container(uint64_t *r, uint64_t *target) {
    const uint32_t was = mask_mode;
    mask_mode = input.phase == HM_OPEN || input.phase == HM_CANCELLED;
    if (mask_mode) { quest_step1 = read_quest() + 1; held_listed1 = 0; tile_count = 0; icon_idx1 = 0; icon_logs = 0; text_logs = 0; }
    if (mask_mode && list_logged_open != input.opens + 1) {
        list_logged_open = input.opens + 1; list_builds = 0;
        hm_log("[masquerade] list build: masks (equipment array)");
        log_hex("[masquerade] Happy Mask Shop quest step (+1) ", quest_step1, quest_step1 == 0 ? " (unreadable: owned masks only)" : "");
    }
    if (mask_mode) list_builds++;
    else if (!mask_mode && was) hm_log("[masquerade] list build: items");
    if (!mask_mode) return HM_CONTINUE;
    *target = M(EQUIP_ARRAY);   /* same x0: the equipment array's container */
    (void)r;
    return HM_TAIL;
}

static int on_filter(uint64_t *r) {
    /* (pouch, name object, slot, pouch-table entry, age flag) -> list it */
    const uint64_t obj = r[1];
    const uint64_t str = plausible(obj) ? rd64(obj) : 0;
    const int m = mask_of(str);
    uint64_t list = 0;
    if (m >= 0) {
        last_pouch = r[0];
        const int owned = (int32_t)(uint32_t)call5(OWNED_COUNT, r[0], obj, 1, 0, 0) >= 1;   /* owned, as the game's own filter asks */
        list = owned || unlocked(m);
        if (owned) held_listed1 = m + 1;
        if (list_builds <= 1) log_name(owned ? "[masquerade] listed " : list ? "[masquerade] listed (unlocked at the shop, added when chosen) " : "[masquerade] not unlocked yet: ", str);
    }
    r[0] = list;   /* (the eight regular masks are usable at both ages: the game's PouchTable) */
    return HM_RETURN;
}


/* At the builder's last step (main+0xA6E250, its lock still held; x19 = the builder): one tile per unlocked mask, in the
   shop's order, the held mask's real entry at its own place. Each extra tile is a free-list node holding a copy of the held
   entry's record, so the game realizes it as an ordinary button; Masquerade's table says which mask it really is. */
static void build_tiles(uint64_t b) {
    const uint64_t v = b + 0x498;
    const uint32_t count = rd32(v), cap = rd32(v + 4);
    const uint64_t entries = rd64(v + 8);
    const int held = held_listed1 - 1, q = quest_step1 - 1;
    tile_count = 0;
    if (count != 1 || held < 0 || !plausible(entries)) {
        log_hex("[masquerade] tiles: none added; the list holds ", count, held < 0 ? " entries and no held mask" : " entries");
        if (count == 1 && held >= 0) { tile_mask[0] = (uint8_t)held; tile_count = 1; }
        return;
    }
    uint8_t order[8]; uint32_t n = 0;
    for (int m = 0; m < 8; m++) {
        const int un = unlocked(m);
        if (m == held || un) order[n++] = (uint8_t)m;
        char line[64] = "[masquerade] tile decision step "; size_t k = 32;
        line[k++] = (char)('0' + (q < 0 ? 0 : q / 10)); line[k++] = (char)('0' + (q < 0 ? 0 : q % 10)); line[k++] = ' ';
        const char *tail = m == held ? "held: " : un ? "unlocked: " : "locked: ";
        while (*tail) line[k++] = *tail++;
        line[k] = 0;
        if (HM_DIAG) log_name(line, (uint64_t)masks[m]);
    }
    if (n > cap) n = cap;
    uint64_t nodes[8]; uint32_t got = 0;
    uint64_t node = rd64(v + 0x10);
    while (got + 1 < n && plausible(node)) { nodes[got++] = node; node = rd64(node); }   /* (read every link before writing) */
    if (got + 1 < n) n = got + 1;
    const uint64_t real = rd64(entries), record = rd64(real);
    uint32_t used = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (order[i] == (uint8_t)held) wr64(entries + i * 8ULL, real);
        else { wr64(nodes[used], record); wr64(entries + i * 8ULL, nodes[used]); used++; }
        tile_mask[i] = order[i];
    }
    wr64(v + 0x10, node);   /* the free list now starts after the nodes taken */
    wr32(v, n);
    tile_count = n;
    log_hex("[masquerade] tiles: the selector shows masks: ", n, "");
}

/* the item-name line for a tile: the game's own name refresh (0x33C8F50) wrote the held mask's name on every copy; this
   writes the tile's real mask the same way the game does - its message key, so the name is the game's own, localized one:
   the actor name itself, or (when the game says the item uses one) the label from 0xA745F0 */
static void label_tile(uint64_t screen, uint32_t sel) {
    if (sel >= tile_count || tile_count < 2) return;
    const uint64_t lay = rd64(screen + 0x20), pc = rd64(M(POUCH_CELL)), pouch = plausible(pc) ? rd64(pc) : 0;
    if (!plausible(lay) || !plausible(pouch)) return;
    const int m = tile_mask[sel];
    StrObj nm; str_set(&nm, masks[m], 0);
    const uint32_t id = (uint32_t)call5(ITEM_ID, pouch, (uint64_t)&nm, 0, 0, 0);
    const int uses_label = (call5(ITEM_USES_LABEL, pouch, id, 0, 0, 0) & 1) || id == 0x1e;
    uint64_t desc[16] __attribute__((aligned(16)));
    for (int i = 0; i < 16; i++) desc[i] = 0;
    StrObj key;
    if (uses_label) {
        uint64_t out = rd64(M(LABEL_DEFAULT));
        call5(ITEM_LABEL, pouch, (uint64_t)&out, id, 0, 0);
        key.ptr = (uint64_t)key.buf; key.cap = 0x40; key.buf[0] = 0;
        call5(STR_COPY, (uint64_t)&key, (uint64_t)&out, 0, 0, 0);
        key.buf[0x3f] = 0;
    } else {
        str_set(&key, masks[m], 0);
    }
    call5(TEXT_INIT, (uint64_t)desc, 0, 0, 0, 0);
    call5(TEXT_SET, (uint64_t)desc, (uint64_t)&key, 0, 0, 0);
    call5(TEXT_APPLY, lay, (uint64_t)"T_Text_00", (uint64_t)desc, 1, 0);
}
static uint64_t gamedata(void) { const uint64_t c = rd64(M(GAME_DATA_CELL)); return plausible(c) ? rd64(c) : 0; }

/* the mask Link has set (index, -1 none, -2 unreadable, -3 not one of the eight) and whether it is shown */
static int current_mask(uint64_t pouch, int *shown) {
    const uint64_t gd = gamedata();
    *shown = 0;
    if (!plausible(gd) || !plausible(pouch)) return -2;
    uint64_t ptr = 0;
    if (!(call5(READ_EQUIPPED, gd, (uint64_t)&ptr, pouch + POUCH_STRUCT, MASK_MEMBER_HASH, 0) & 1)) return -2;
    *shown = (int)(call5(MASK_VISIBLE, pouch, 9, 0, 0, 0) & 1);   /* (category 9: the regular masks) */
    if (ptr < 0x10000 || !rd8(ptr)) return -1;
    const int m = mask_of(ptr);
    return m >= 0 ? m : -3;
}

/* Mask On/Off (Y in the selector), at the selector's close: off when a mask is shown, else on again */
static void mask_toggle(uint64_t pouch) {
    int shown = 0;
    int m = current_mask(pouch, &shown);
    if (m == -2) { hm_log("[masquerade] Mask On/Off: the current mask could not be read"); return; }
    if (m == -3) { hm_log("[masquerade] Mask On/Off: the current item is not one of the eight masks; nothing changed"); return; }
    if (m == -1 && last_mask1) { m = (int)last_mask1 - 1; shown = 0; }   /* (taken off earlier: put that one back) */
    if (m < 0) { hm_log("[masquerade] Mask On/Off: no mask set yet - choose one in the selector first"); return; }
    StrObj o; str_set(&o, masks[m], 0);
    if (shown) {
        call5(CLEAR_MASK, pouch, (uint64_t)&o, 0, 0, 0);
        last_mask1 = (uint32_t)m + 1;
        log_name("[masquerade] Mask On/Off: took off ", (uint64_t)o.buf);
    } else {
        call5(EQUIP_NAME, pouch, (uint64_t)&o, 3, 0, 0);
        call5(EQUIP_EVENT, pouch, (uint64_t)&o, 1, 0, 0);
        log_name("[masquerade] Mask On/Off: put on ", (uint64_t)o.buf);
    }
    int now = 0;
    const int after = current_mask(pouch, &now);
    log_hex(now ? "[masquerade] Mask On/Off: now shown; mask index " : "[masquerade] Mask On/Off: now hidden; mask index ", (uint64_t)(int64_t)after, "");
}

/* The game's own writes of the Y guide's text (TEXT_APPLY 0xA67D30, also reached from the guide helper 0xA67D10) are
   caught in mask mode: whatever it writes to the Sort guide's T_Guide_00 is replaced by Masquerade's message. The Sort
   guide's part layout is found with the game's name resolver; Masquerade's own writes skip the substitution. */
static const char guide_path[] = "Pa_Guide_00/T_Guide_00";   /* (in [part + 0x20]: the Y guide, icon glyph 4 at 0x33CA7C0) */
static uint64_t guide_desc[16] __attribute__((aligned(16)));
static volatile uint32_t guide_desc_ready, guide_writing;
static volatile uint64_t guide_part;          /* the layout that holds the Sort guide's T_Guide_00 */
static int same_name(uint64_t name, const char *t) {
    for (int i = 0; i < 64; i++) { const char c = (char)rd8(name + i); if (c != t[i]) return 0; if (!c) return 1; }
    return 0;
}
static int text_hook(uint64_t *r) {
    if (!mask_mode || guide_writing || (input.phase != HM_OPEN && input.phase != HM_CANCELLED && input.phase != HM_DONE)) return HM_CONTINUE;
    const uint64_t lay = r[0], name = r[1];
    if (!plausible(lay) || name < 0x10000) return HM_CONTINUE;
    int guide = 0;   /* (diagnostic) the first guide-related writes of each open */
    for (int i = 0; i < 40 && rd8(name + i); i++) if (rd8(name + i) == 'G' && rd8(name + i + 1) == 'u') { guide = 1; break; }
    if (HM_DIAG && guide && text_logs < 24) {
        text_logs++;
        log_name("[masquerade] text write: ", name);
        log_hex("[masquerade]   from lr main+0x", r[30] - hm_main, lay == guide_part ? " (the Sort guide's layout)" : lay == guide_outer ? " (the outer layout)" : "");
    }
    if (!guide_desc_ready) return HM_CONTINUE;
    const int sort = (guide_part && lay == guide_part && same_name(name, "T_Guide_00")) ||
                     (guide_outer && lay == guide_outer && same_name(name, guide_path));
    if (!sort) return HM_CONTINUE;
    r[2] = (uint64_t)guide_desc;
    if (text_logs < 24) { text_logs++; hm_log("[masquerade] text write to the Sort guide: replaced"); }
    return HM_CONTINUE;
}

/* The Y guide reads "Sort" (LayoutMsg/ShortCut_01, Pa_Guide_01). In mask mode it shows the game's own "Unequip" (the pause
   menu's head-gear guide) or "Equip"; the item menu gets "Sort" back. The pane is reached the way the game names panes in
   parts: "Pa_Guide_01/T_Guide_00" from the screen's outer layout (the name resolver 0x43C4A0 steps into a part at '/'),
   and it is looked up (read only) before any text is written. */
static uint32_t guide_changed;
static volatile uint64_t guide_outer;          /* the shortcut screen's outer layout, noted at the sort-window setup */
static void guide_text(uint64_t outer, const char *file, const char *label) {
    uint64_t desc[16] __attribute__((aligned(16)));
    for (int i = 0; i < 16; i++) desc[i] = 0;
    const char *f = file, *l = label;
    call5(TEXT_INIT, (uint64_t)desc, 0, 0, 0, 0);
    if (!(call5(MSG_SET, (uint64_t)desc, (uint64_t)&f, (uint64_t)&l, 1, 0) & 1)) { hm_log("[masquerade] guide: the game message was not found"); return; }
    guide_desc_ready = 0;   /* the same message, kept for the substitution of the game's own writes */
    for (int i = 0; i < 16; i++) guide_desc[i] = 0;
    call5(TEXT_INIT, (uint64_t)guide_desc, 0, 0, 0, 0);
    if (call5(MSG_SET, (uint64_t)guide_desc, (uint64_t)&f, (uint64_t)&l, 1, 0) & 1) guide_desc_ready = 1;
    uint64_t part = 0;
    call5(NAME_RESOLVE, (uint64_t)guide_path, outer, (uint64_t)&part, 0, 0);
    if (plausible(part)) guide_part = part;
    guide_writing = 1;
    call5(TEXT_APPLY, outer, (uint64_t)guide_path, (uint64_t)desc, 1, 0);
    guide_writing = 0;
}
static void set_guide(uint64_t screen, int mask) {
    if (!plausible(screen)) return;
    if (!mask && !guide_changed) return;
    /* the guides the player sees are in [owner + 0x20]: the shortcut part's inner layout, where the game itself writes
       "Pa_Guide_00/T_Icon_00" (0x33CA7C0) and "T_Sort_00" (0x33CA830); [screen + 0x28] holds another, unseen copy */
    const uint64_t outer = rd64(screen + 0x20);
    if (plausible(outer)) guide_outer = outer;
    if (HM_DIAG && mask && plausible(outer) && pane_logs < 2) {   /* (diagnostic) the guide panes of both layouts */
        pane_logs++;
        static const char names[7][24] = { "Pa_Guide_00", "Pa_Guide_01", "Pa_Guide_02", "Pa_Guide_00/T_Guide_00",
                                           "Pa_Guide_01/T_Guide_00", "Pa_Guide_02/T_Guide_00", "T_Sort_00" };
        const uint64_t lays[2] = { outer, rd64(screen + 0x28) };
        for (int k = 0; k < 2; k++) {
            if (!plausible(lays[k])) continue;
            for (int i = 0; i < 7; i++) {
                const uint64_t p = call5(FIND_PANE, lays[k], (uint64_t)names[i], 0, 0, 0);
                log_name(k ? (p ? "[masquerade] pane in [x+0x28] found: " : "[masquerade] pane in [x+0x28] missing: ")
                           : (p ? "[masquerade] pane in [x+0x20] found: " : "[masquerade] pane in [x+0x20] missing: "), (uint64_t)names[i]);
            }
        }
    }
    if (!plausible(outer) || !plausible(call5(FIND_PANE, outer, (uint64_t)guide_path, 0, 0, 0))) {
        if (mask) hm_log("[masquerade] guide: Pa_Guide_01/T_Guide_00 was not found (left as it is)");
        return;
    }
    if (!mask) { guide_text(outer, "LayoutMsg/ShortCut_01", "Pa_Guide_01-T_Guide_00"); guide_changed = 0; guide_desc_ready = 0; hm_log("[masquerade] guide: Sort (item menu)"); return; }
    int shown = 0;
    const int m = current_mask(last_pouch, &shown);
    if (m >= 0 && shown) guide_text(outer, "LayoutMsg/PlusMenu_00", "Pa_Equip_00-Pa_HeadEquip_00-Pa_Guide_00-T_Guide_00");
    else guide_text(outer, "LayoutMsg/MenuOverlay_00", "Guide_Equip");
    guide_changed = 1;
    hm_log(m >= 0 && shown ? "[masquerade] guide: Unequip" : "[masquerade] guide: Equip");
}
static int on_assign(uint64_t *r) {
    const uint64_t screen = r[19], lr = r[30];
    if (!mask_screen || screen != mask_screen) return HM_CONTINUE;
    if (lr == M(LR_ASSIGN_OPEN)) { hm_log("[masquerade] blocked the open-time item assignment"); return HM_RETURN; }
    if (input.toggle_req) { input.toggle_req = 0; input.equip_ok = 0; mask_toggle(r[0]); return HM_RETURN; }
    if (!input.equip_ok) { hm_log("[masquerade] closed: nothing equipped (cancelled, Mask On/Off, or not aimed)"); return HM_RETURN; }
    input.equip_ok = 0;
    const uint64_t pouch = r[0];
    const uint64_t slide = rd64(screen + 0x68);
    const uint32_t sel = plausible(slide) ? rd32(slide + 0x4c) : 8;
    const int m = sel < tile_count ? tile_mask[sel] : mask_of(rd64(screen + 0x2b0));   /* the cursor's tile (hovered name as a fallback) */
    if (m < 0 || !plausible(pouch)) { hm_log("[masquerade] closed without a mask selected"); return HM_RETURN; }
    StrObj o; str_set(&o, masks[m], 0);
    int owned = (int32_t)(uint32_t)call5(OWNED_COUNT, pouch, (uint64_t)&o, 1, 0, 0) >= 1;
    if (!owned && !unlocked(m)) { hm_log("[masquerade] not equipped: not owned and not unlocked"); return HM_RETURN; }
    if (!owned) {   /* swap on pick: the chosen mask replaces the held one in the single mask slot */
        log_name("[masquerade] swap: into the mask slot: ", (uint64_t)masks[m]);
        owned = push_mask(pouch, m);
        if (!owned) return HM_RETURN;
        str_set(&o, masks[m], 0);
    }
    call5(EQUIP_NAME, pouch, (uint64_t)&o, 3, 0, 0);
    call5(EQUIP_EVENT, pouch, (uint64_t)&o, 1, 0, 0);
    log_name(owned ? "[masquerade] equipped " : "[masquerade] equipped (from the shop list) ", (uint64_t)o.buf);
    if (!owned) {
        str_set(&o, masks[m], 0);
        const int now_owned = (int32_t)(uint32_t)call5(OWNED_COUNT, pouch, (uint64_t)&o, 1, 0, 0) >= 1;
        hm_log(now_owned ? "[masquerade] it is now in the inventory" : "[masquerade] worn, but the game does not count it as owned");
    }
    return HM_RETURN;
}

/* the slot's icon part as an equipment frame (as Armory Sync draws its equipment) or back to the stock item slot */
static void style_icon(uint64_t slot, int equipment) {
    const uint64_t a = rd64(slot + 0x20);
    if (!plausible(a)) return;
    const uint64_t lay = rd64(a + 0x80);
    if (!plausible(lay) || rd16(lay + 0x13c) != 23) return;
    const uint64_t root = rd64(lay + 0x100);
    if (!root) return;
    call5(SET_VISIBLE, root + 0xd10, 1, 0, 0, 0);
    const float sc = equipment ? ICON_SCALE : 1.0f;
    ((FnXY)M(SET_SCALE))(root + 0xd10, sc, sc);
    ((FnXY)M(SET_TRANSLATE))(root + 0xd10, equipment ? ICON_X : 0.0f, equipment ? ICON_Y : 0.0f);
    if (!equipment) call5(SET_VISIBLE, root + 0x630, 0, 0, 0, 0);
}

static int on_icon(uint64_t *r, uint64_t native) {
    /* (slot, name object, item index or -1, ...): not filtered by the caller (Armory Sync calls this as a sub-call) */
    const uint64_t slot = r[0], obj = r[1], lr = r[30];
    const uint32_t idx = icon_idx1 ? icon_idx1 - 1 : 8;   /* (noted by the array hook in the same tile setup) */
    if (HM_DIAG && mask_mode && icon_logs < 24) { icon_logs++; log_hex("[masquerade] icon: tile index ", idx, idx < tile_count ? "" : " (out of range: the name is used)"); }
    const int m = !mask_mode ? -1 : (idx < tile_count && tile_count > 1) ? tile_mask[idx] : plausible(obj) ? mask_of(rd64(obj)) : -1;
    if (m < 0) {
        if (lr != M(LR_ICON)) return HM_CONTINUE;   /* not the Quick Select's own call */
        r[0] = ((Fn8)native)(r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]);
        style_icon(slot, 0);                         /* a slot that drew a mask before is a stock item slot again */
        return HM_RETURN;
    }
    r[2] = 0xffffffffULL;   /* -1: no item texture is queued for this slot */
    r[0] = ((Fn8)native)(r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]);
    style_icon(slot, 1);
    const uint64_t part = rd64(slot + 0x80);
    const uint64_t rep = plausible(part) ? rd64(part + 0x30) : 0, sh = plausible(part) ? rd64(part + 0x38) : 0;
    StrObj a, b;
    str_set(&a, masks[m], 0); str_set(&b, masks[m], "_Sh");
    if (plausible(rep)) call5(ICON_REQUEST, rep, (uint64_t)&a, 1, 0, 0);
    if (plausible(sh)) call5(ICON_REQUEST, sh, (uint64_t)&b, 1, 0, 0);
    return HM_RETURN;
}

/* ---- the dispatcher's C side ---------------------------------------------------------------------------------------- */
uint64_t hm_handle(uint64_t *r, uint64_t stub, uint64_t *target) {
    const uint64_t off = stub - hm_main, lr = r[30];
    for (int k = 2; k < 8; k++) if (off == hm_stub_offsets[k]) { trace(k, lr); break; }
    *target = stub + 8;   /* HM_CONTINUE: the stub's replay of the entry instruction, then the rest of the function */
    if (off == hm_stub_offsets[0]) { on_input(r); return HM_CONTINUE; }
    if (off == hm_stub_offsets[1]) { on_ui(); return HM_CONTINUE; }   /* (its only caller is 0x340A4B4, directly or through Edge-to-Edge's bridge, whose return address is in its own module) */
    if (off == hm_stub_offsets[2]) return lr == M(LR_CONTAINER) ? on_container(r, target) : HM_CONTINUE;
    if (off == hm_stub_offsets[3]) { if (mask_mode && lr == M(LR_ENTRY)) r[1] = 1; return HM_CONTINUE; }
    if (off == hm_stub_offsets[4]) {
        /* the per-tile setup 0x33CA110 calls the array at 0x33CA16C with x20 = its index object (it overwrites x20 with an
           item id before the icon call, so the index is noted here for the icon hook) */
        if (lr == M(LR_ARRAY_4)) icon_idx1 = plausible(r[20]) ? rd32(r[20]) + 1 : 0;
        if (mask_mode && (lr == M(LR_ARRAY_OPEN) || lr == M(LR_ARRAY_2) || lr == M(LR_ARRAY_3) || lr == M(LR_ARRAY_4))) {
            r[1] = 1;
            if (lr == M(LR_ARRAY_OPEN)) mask_screen = r[19];
        } else if (lr == M(LR_ARRAY_OPEN)) {
            mask_screen = 0;
            if (guide_changed) set_guide(r[19], 0);   /* the item menu: the game's own "Sort" again */
        }
        return HM_CONTINUE;
    }
    if (off == hm_stub_offsets[5]) return (mask_mode && lr == M(LR_FILTER)) ? on_filter(r) : HM_CONTINUE;
    if (off == hm_stub_offsets[6]) return (lr == M(LR_ASSIGN_OPEN) || lr == M(LR_ASSIGN_CLOSE)) ? on_assign(r) : HM_CONTINUE;
    if (off == hm_stub_offsets[7]) return on_icon(r, stub + 8);
    if (off == hm_stub_offsets[14]) return text_hook(r);
    if (off == hm_stub_offsets[13]) {   /* set-selection (slide, index, ...): at the open, start on the held mask's tile */
        if (mask_mode && tile_count > 1 && (lr == M(LR_SELECT_NONE) || lr == M(LR_SELECT_MISS) || lr == M(LR_SELECT_FOUND))) {
            int shown = 0, want = current_mask(last_pouch, &shown);   /* the mask set on Link (shown or not) */
            if (want < 0 && last_mask1) want = (int)last_mask1 - 1;    /* (taken off with Mask On/Off: that one) */
            if (want < 0) want = held_listed1 - 1;                    /* (nothing set: the pouch's mask) */
            for (uint32_t i = 0; i < tile_count; i++)
                if ((int)tile_mask[i] == want) { r[1] = i; log_hex("[masquerade] focus: the open starts on tile ", i, ""); break; }
        }
        return HM_CONTINUE;
    }
    if (off == hm_stub_offsets[11]) {   /* the builder's last step: x19 = the builder, its lock held */
        if (mask_mode) build_tiles(r[19]);
        return HM_CONTINUE;
    }
    if (off == hm_stub_offsets[12]) {   /* the name refresh (part, selection): the game's own first, then the tile's name */
        if (!mask_mode || tile_count < 2 || !mask_screen || r[0] != mask_screen) return HM_CONTINUE;
        const uint64_t screen = r[0]; const uint32_t sel = (uint32_t)r[1];
        r[0] = ((Fn8)(stub + 8))(r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]);
        label_tile(screen, sel);
        return HM_RETURN;
    }
    if (off == hm_stub_offsets[10]) {
        if (1) return HM_CONTINUE;   /* (0.19: the guide is written from the ready step, into the inner layout) */
        const uint64_t screen = r[19];   /* (still the caller's: the entry instruction is pacibsp) */
        r[0] = ((Fn8)(stub + 8))(r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]);   /* the native setup first */
        set_guide(screen, mask_mode);
        return HM_RETURN;
    }
    if (off == hm_stub_offsets[9]) {
        /* the Quick Select open check (main+0x32FF010): it opens only for more than one entry. A mask list may hold a single
           mask (and Mask On/Off is useful with one): count 1 is read as 2. x8 = the list builder; resumes at the cmp. */
        const uint32_t count = plausible(r[8]) ? rd32(r[8] + 0x498) : 0;
        if (!mask_mode || count != 1) return HM_CONTINUE;
        if (count_logged != input.opens + 1) { count_logged = input.opens + 1; hm_log("[masquerade] open check: one mask listed, opening anyway"); }
        r[8] = 2;
        *target = M(SITE_COUNT + 4);
        return HM_TAIL;
    }
    if (off == hm_stub_offsets[8]) {
        /* (as Armory Sync does for its list) the builder's normal type order: with the player's custom Quick Select sort on,
           the builder would order the list by the item sort table, where there are no masks, and the screen would not open */
        if (!mask_mode || lr != M(LR_SORT)) return HM_CONTINUE;
        if (sort_logged != input.opens + 1) { sort_logged = input.opens + 1; hm_log("[masquerade] sort: normal type order for the mask list"); }
        r[0] = 0;
        return HM_RETURN;
    }
    return HM_CONTINUE;
}
