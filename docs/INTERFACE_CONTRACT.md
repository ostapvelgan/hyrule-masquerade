# Hyrule Masquerade v1.0: shared behaviour contract (Lichii and Longshot/Hookshot)

Both implementations follow this contract, so the mod looks and behaves the same everywhere.
- **Codex:** owns the Lichii build (Codex's Lichii workspace; snapshot in `vendor/`).
- **Claude:** owns the recomp build (this repository), an HSML package installed through Hyrule
  HUD Suite Manager.

The user's order: Lichii working first, then the recomp HSML release. Neither side edits the other's workspace;
shared code is taken as hash-recorded snapshots (`vendor/codex-<date>/PROVENANCE.json`).

## 1. Delivery

| Platform | Package | Install |
|---|---|---|
| Lichii | `Hyrule Masquerade v1.0 (Lichii).zip` (Codex) | the emulator's mod folder |
| Longshot / Hookshot | `Hyrule Masquerade v1.0 (HSML).zip`: DLL, `hhs-package.json`, NOTICES | Hyrule HUD Suite Manager (`hhs-package/1`), no rebuild |

The user decided that the recomp edition is the HSML package. No native install-and-rebuild package is planned for
Longshot/Hookshot. Codex's native installer work stays preserved as research.

## 2. Controls

| Input | Behaviour |
|---|---|
| D-pad Up tap (released before 200 ms) | The game's own D-pad Up action, unchanged (replayed or passed through) |
| D-pad Up held 200 ms | Opens the selector; the right stick aims |
| Release D-pad Up | Equips the aimed mask, or unequips on the Unequip tile; nothing when nothing is aimed |
| B while open | Cancels: the current mask is kept; Up must be released before a new session |
| Right stick while open | Aims only; the camera does not move (stick input is consumed for the session) |

Thresholds are as in `hm_selector` (hold 200 ms, stick hysteresis and deadzone). The selector never opens when gameplay
input is unavailable: cutscene or event running, loading, another menu or the pause screen open, a text box, the HUD
hidden. The recomp uses the suite's tested gate, `hhs_hud_visible`: event manager idle, PlayerStatus screen open.

## 3. Content

There are nine tiles: the eight regular masks (category 9) and Unequip.

| Tile | Mask | Actor |
|---|---|---|
| 1 | Keaton Mask | as `hm_actors[]` |
| 2 | Skull Mask | as `hm_actors[]` |
| 3 | Spooky Mask | as `hm_actors[]` |
| 4 | Bunny Hood | as `hm_actors[]` |
| 5 | Goron Mask | as `hm_actors[]` |
| 6 | Zora Mask | as `hm_actors[]` |
| 7 | Gerudo Mask | as `hm_actors[]` |
| 8 | Mask of Truth | as `hm_actors[]` |
| center | Unequip | none |

- **Masks not owned** show as locked. They are never selectable and never granted.
- **Owned masks Link can't wear now** (age, or the native visibility rule) show as ineligible and can't be equipped.
- **The current mask** is marked.
- **amiibo masks** (category 10) are not listed.
- **An unknown current actor** is preserved, never cleared by accident.

## 4. Equipment (the game's own functions only; main-relative, build E0F3CCFA)

Codex's `hm_equipment`:

| Function | Main offset |
|---|---|
| owned count | `0x5963E0` |
| current actor | `0xA7A860` |
| visibility, category 9 | `0x2D04A0` |
| equip | `0xA7ACD0` |
| change notification | `0x33AC230` |
| clear | `0x33A6A40` |

Rules:
- Commits happen only on the UI/game owner's thread, after the state is checked again at commit time.
- No progression or ownership writes, ever.
- Hyrule Armory Sync also hooks `0xA7ACD0`. Both chain through HSML, and neither replaces the other.

## 5. The HUD (the open design question)

**Option A, Codex's original plan:** an own 3×3 overlay using the game's mask artwork in place. It needs a pane
construction and teardown lifetime per platform.

**Option B, recomp proposal:** the game's own Quick Select, switched to a mask list. This is what Hyrule Armory Sync
does for equipment:
- swap the list's array and filter;
- position the tiles and move the cursor itself;
- equip through `0xA7ACD0`.

This gives native artwork, animation and navigation. It needs:
- a way to open the Quick Select from D-pad Up: input injection of the shoulder hold, or calling its open routine;
- a 3×3 tile layout and Unequip blank (Sync already does two rows with blanks);
- mode exclusivity with Sync: each mod acts only in its own mode, and both pass everything else through.

Both options draw the same nine tiles in the same 3×3 order and use the same controls. The choice is made after live
evidence on each platform. Option B may suit both platforms if Lichii's Quick Select can be driven the same way.

## 6. Coexistence

Must work alongside:
- HUD of Time, Always-On Rupee Counter;
- Hyrule Armory and Armory Sync (L drawer);
- Infinite Magic, Full Magic Radiance.

Rules:
- No HUD panel overlaps the clock, Rupee counter or Armory frames.
- D-pad Up holds belong to Masquerade; L belongs to Sync; R stays the game's Quick Select.

On the recomp, coexistence is tested with all six suite mods installed (the HSML test game).

## 7. Evidence levels (always stated separately)

1. static analysis
2. compiles
3. automated tests pass
4. HSML loaded the DLL (`hsml.log` "running")
5. behaviour verified in gameplay

## 8. Recomp status (2026-11-22)

- **Probe 0.1 (`Hyrule Masquerade Probe`):** read-only, built and packaged (`dist/`), and qualifies on Hookshot 3.0.2
  and Longshot 3.0.0.
  - It is installed in the isolated Hookshot test game alongside the six suite mods.
  - It logs the controller words and stick, and Codex's equipment snapshot.
  - It needs one play session to confirm the D-pad Up and B bits on the recomp, and that the equipment snapshot matches
    what the save really has.
- **Per-frame attachment:** a callee hook on `f_833ab4c0`, filtered to the UI update's return address `0x8342A4B8`
  (main+0x340A4B4). This is Codex's v0.2 UI point, reached through HSML.

Pending decisions:
- the release license for Masquerade;
- HUD option A or B, after the probe and an Option B feasibility check.
