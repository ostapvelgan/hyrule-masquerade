/* Hyrule Masquerade (recomp, HSML) - read-only probe 0.1.
 *
 * Purpose: live evidence on Longshot / Hookshot before any selector is enabled:
 *   - the controller words and right-stick floats as the UI thread sees them (to confirm D-pad Up and B bits here;
 *     Codex's Lichii trace saw Up 0x00010000, B 0x00000002 in the input function's [x19+0x104]);
 *   - Codex's equipment service snapshot (owned / eligible / current / visible masks, Link's age) in a real context.
 * Attachment: the UI manager update f_8342a460 calls f_833ab4c0 at main+0x340A4B4 every frame (right after Hyrule
 * Armory's site); the runtime hooks that callee for this return address only. The game's call runs first, unchanged.
 * Changes nothing in the game: reads, the game's own query functions (owned count, current mask, visibility) on a scratch
 * stack below the guest SP that is restored, and hsml.log lines. Never equips, clears or writes game state.
 * HOS_HM_PROBE=0 turns it off. */
#include "hhs_rt.h"
#include "hhs.h"
#include "hm_native_game.h"
#include "hm_mask_catalog.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void f_833ab4c0(Ctx *c);   /* the UI update's call at main+0x340A4B4 (generated stub: this mod's original) */

enum { CONTROLLER_CELL = 0x4C7EF30, PLAYER_CELL = 0x4C7E2A8, LINE_LIMIT = 400, SNAP_LIMIT = 40 };
static const uint32_t slots[3] = {0xb0, 0xd0, 0xd8};

static struct {
    int on, lines, snaps;
    uint32_t last[3][8];
    float last_rx, last_ry;
    int64_t up_since_ns, last_snap_ns;
    int up_snapped;
} P = {-1};

static void line(const char *fmt, ...) {
    if (P.lines >= LINE_LIMIT) return;
    char b[480];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    P.lines++;
    hhs_rt_log("%s", b);
    if (P.lines == LINE_LIMIT) hhs_rt_log("probe: line limit reached (%d); quiet from here", LINE_LIMIT);
}
static uint64_t controller(int i) {
    const uint64_t cell = hhs_u64(HHS_M(CONTROLLER_CELL));
    const uint64_t ctl = cell ? hhs_u64(cell) : 0;
    return ctl ? hhs_u64(ctl + slots[i]) : 0;
}
static void snapshot(Ctx *c, const char *why) {
    if (P.snaps >= SNAP_LIMIT) return;
    HmEquipmentState st; memset(&st, 0, sizeof st);
    const uint64_t player = hhs_u64(hhs_u64(HHS_M(PLAYER_CELL)));
    const int age = player ? hhs_u8(player + 0x5c0) : -1;
    const int ok = hm_native_mask_snapshot(c, hm_mask_age_allow, 1, &st);
    P.snaps++;
    line("snapshot (%s): ok=%d build_id_match=%d age_byte=%d owned=%02x eligible=%02x current=%u visible=%u",
         why, ok, hm_native_main_matches(), age, st.owned, st.eligible, (unsigned)st.current, (unsigned)st.visible);
}

void hm_rt_frame(Ctx *c) {
    f_833ab4c0(c);   /* the game's own call first, unchanged */
    if (P.on < 0) {
        P.on = hhs_env_on("HOS_HM_PROBE");
        line("Hyrule Masquerade probe 0.1 %s (read-only; HOS_HM_PROBE); build id %s", P.on ? "on" : "off", hos_main_build_id);
    }
    if (!P.on) return;
    const int64_t now = hos_now_ns();
    uint32_t up_any = 0;
    for (int i = 0; i < 3; i++) {
        const uint64_t p = controller(i);
        if (!p) continue;
        uint32_t w[8];
        for (int k = 0; k < 8; k++) w[k] = hhs_u32(p + 0x100 + 4 * k);
        if (memcmp(w, P.last[i], sizeof w)) {
            line("ctl%d +100..11c: %08x %08x %08x %08x %08x %08x %08x %08x", i, w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]);
            memcpy(P.last[i], w, sizeof w);
        }
        up_any |= (w[1] | w[5]) & 0x10000u;   /* (+0x104 as on Lichii; +0x114 as Sync's hold mask) */
        if (i == 0) {
            const float rx = hhs_bits_f32(hhs_u32(p + 0x128)), ry = hhs_bits_f32(hhs_u32(p + 0x12c));
            if ((rx - P.last_rx) * (rx - P.last_rx) + (ry - P.last_ry) * (ry - P.last_ry) > 0.09f) {
                line("ctl0 right stick +128/+12c: %.2f %.2f", (double)rx, (double)ry);
                P.last_rx = rx; P.last_ry = ry;
            }
        }
    }
    if (up_any) {
        if (!P.up_since_ns) { P.up_since_ns = now; P.up_snapped = 0; }
        else if (!P.up_snapped && now - P.up_since_ns >= 200000000LL) { P.up_snapped = 1; snapshot(c, "D-pad Up held 200 ms"); }
    } else if (P.up_since_ns) {
        line("D-pad Up released after %lld ms", (long long)((now - P.up_since_ns) / 1000000));
        P.up_since_ns = 0;
    }
    if (now - P.last_snap_ns >= 20000000000LL) { P.last_snap_ns = now; snapshot(c, "every 20 s"); }
}
