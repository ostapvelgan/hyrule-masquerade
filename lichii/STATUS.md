# 2026-11-22: Lichii v1.0 RELEASE built; HSML port started

**Release:** `lichii/release/Hyrule Masquerade v1.0 (Lichii).zip`, folder 'Hyrule Masquerade', built with `build_lichii.py --release`.
- It is test 0.20 with `HM_DIAG=0` (no test traces) and the ready line 'v1.0'.
- The README lists the Sort label as a known issue; license CC BY-NC-ND 4.0 (proposed, matching the user's self-authored mods); ripDZL research credited, nothing copied.
- The emulator tests pass on the release ZIP (`python test_module.py <zip>`).
- Not published: awaiting the user's review. Focus on the worn mask (new in 0.20) has not been confirmed in game.

**HSML port, findings so far:**
- Runtime hook kinds (`hhs_rt.h`): ENTRY, ENTRY_REPLACE, CALLEE (the function hooked, the handler filters `c->x[30]`, e.g. Sync's entry `0x80a8ef20` checks `x30 == 0x80a8e1bc`), and CALLSITES. Guest address = main + `0x80020000`.
- **Input** (no mid-function hooks):
  - wrap the per-controller call at `0x36A1D4` (target `0x36A220`) and run the native update first;
  - then held' = `hm_input_step(held)` into `[ctl+0x114]`;
  - recompute pressed `[ctl+8] = held' & ~prev` and released `[ctl+0xC] = prev & ~held'`, where prev is last frame's output (native reads it from `+0x114` at entry);
  - clear the hidden bits in repeat `[ctl+0x10]`.
- **Other hooks:** container, entry, array, filter, assign, icon, sort, guide, name, select and text become CALLEE hooks on those functions, filtered by x30 as on Lichii (check that Sync's call-site handlers keep x30).
- **Mid-function hooks still to map:** tiles (Lichii `0xA6E250`; option: callee on the unlock target with x30 `0xA6E258`, which Sync also hooks as a call site) and the count check (`0x32FF014`; option: replace the open check `0x32FEFA0`, or rely on tiles making count > 1).
- **Then:** `mods.json` entry, a sites JSON, `packages/masquerade.json` (template: `runtime/packages/time.json`), `build.ps1 -Config`, `make-package.ps1`, and a play test on Longshot/Hookshot.

---

# Hyrule Masquerade, Lichii test 0.20 (2026-11-22)

**0.19 in game:** it opens on Truth and still says Sort.
- Opens on Truth: after a swap, the slot holds Truth, but equipping an 'owned' Bunny needs no swap (the owned count says yes), so Link wears Bunny while the slot keeps Truth. The focus targeted the slot's mask.
- Label: in `[part+0x20]`, `Pa_Guide_01` does not exist. `Pa_Guide_00` does, and the game sets its icon to glyph 4 (`0x33CA7C0`).

**0.20:**
- Focus on the worn mask (READ_EQUIPPED), then the one taken off with Mask On/Off, then the slot's mask.
- The label is written to `Pa_Guide_00/T_Guide_00` in `[part+0x20]`.
- Diagnostic: which Pa_Guide_0x, `/T_Guide_00` and `T_Sort_00` panes exist in `[x+0x20]` and `[x+0x28]` (read-only finds, the first two opens).

---

# Hyrule Masquerade, Lichii test 0.19 (2026-11-22)

**0.18 log:** the game never writes the Sort guide after the open; its only guide write is `Pa_Guide_00/T_Icon_00`, from `0x33CA7C0`, into **`[part+0x20]`**. `0x33CA830` writes `T_Sort_00` there too.
- So the visible guides are in the part's inner layout. `[screen+0x28]` holds an unseen copy, which is why every earlier write 'succeeded' with no visible change.
- 0.19 writes `Pa_Guide_01/T_Guide_00` in `[mask_screen+0x20]` at the ready step. The item menu's array-open restores Sort in the same layout.
- The text-hook substitution now keys on that layout; the sort-window hook is a pass-through.

---

# Hyrule Masquerade, Lichii test 0.18 (2026-11-22)

**0.17:** both writes succeeded per the log (found, applied), but the screen still says Sort, so the game rewrites the guide later.

**0.18:** hook 15 at `TEXT_APPLY 0xA67D30` (pacibsp; stub in udf `0x1DAAC`). It is called for every game text write; outside mask mode it returns at once (emulator-tested).
- In mask mode, any write to the Sort guide has its text swapped (`x2` = a static copy of Masquerade's message). It matches either the part layout from `NAME_RESOLVE(Pa_Guide_01/T_Guide_00, outer, &part)` with pane `T_Guide_00`, or the outer layout with the full path.
- Diagnostic: the first 24 guide-named writes of each open are logged with their return address.
- Masquerade's own writes are skipped (`guide_writing`).

---

# Hyrule Masquerade, Lichii test 0.17 (2026-11-22)

**0.16 in game: the user confirms everything works** (tiles, icons, names, swap, Mask On/Off, focus on the held mask) **except the Sort label.**
- The log showed the ready-time write failing, because `mask_screen` is the tile grid, not the screen that owns the guide.
- 0.17 notes the outer layout (`[x19+0x28]` at the sort-window setup) and writes the label to it again when the cursor is ready.

**Next (user):** the HSML recomp edition for Longshot/Hookshot, as an hhs-package for Hyrule HUD Suite Manager; production release soon.

---

# Hyrule Masquerade, Lichii test 0.16 (2026-11-22)

**0.15 in game:** the log shows 'guide: Equip/Unequip' and 'focus: tile 3', but on screen it still says Sort and the highlight is on tile 0. The game rewrites both after Masquerade's writes.

**Open selection (static):** `0x33C8C40` reads the button's assigned item (`0x17B6E0`). It then calls set-selection `0x3774350(slide, index, 0, 0, 1)`, which stores `[slide+0x4C]` and scrolls the native list, at one of three places:
- `0x33C8D18`: no assigned item, index 0;
- `0x33C8F08`: index of the matching entry;
- `0x33C8EB8`: not found, index 0.

**0.16:**
- Hook 14 at `0x3774350` (stub in udf `0x181CC`). For return addresses `0x33C8D1C`, `0x33C8EBC` and `0x33C8F0C` in mask mode, x1 becomes the held mask's tile, so the game itself selects, scrolls and highlights it.
- The guide is written again once the cursor-ready checks pass (per-frame UI hook, once per open).

**Not verified in game.**

---

# Hyrule Masquerade, Lichii test 0.15 (2026-11-22)

**0.13 in game:** still Sort ('guide not found': this screen has no guide-object array). Focus set the selection (the name followed) but the highlight stayed on tile 0: it was done at the first name refresh, before the cursor was ready.

**Fixes:**
- **Label:** the name resolver `0x43C4A0` splits on '/' and steps into part layouts, so the target is `Pa_Guide_01/T_Guide_00` from the outer layout `[screen+0x28]`.
  - It is looked up with FIND_PANE first (read only), then the game's message goes in with TEXT_APPLY.
  - Sort is restored on the next item-menu open.
- **Focus:** done from the per-frame UI hook once Armory Sync's ready checks pass, and once per open. The checks: `[part+0x60]+0x10 == 0`, `[part+0x20]+0x3A == 2`, `[part+0x18]` bit 7 of `+0x1A5` clear and `+0x1A6 == 2`, bit 0 of `part+0x29C` clear, and the slot count `[[slide+0x30]+0x124]` equal to the tiles.
  - The move itself: the selection, `MOVE_HIGHLIGHT`, then the name refresh.

**Not verified in game.**

---

# Hyrule Masquerade, Lichii test 0.13 (2026-11-22)

**0.12 in game: icons and names are perfect** (user). Remaining: the Sort label, and focus on the held mask at open.

**Messages** (USen Mals in the game's RomFS, zstd dictionary `zs.zsdic` from `Pack/ZsDic.pack.zs`; MSBT text is UTF-8):
- ShortCut_01: `Pa_Guide_00` = Select, **`Pa_Guide_01` = Sort**, `Pa_Guide_02` = Back.
- Equip: `LayoutMsg/MenuOverlay_00` : `Guide_Equip`.
- Unequip: `LayoutMsg/PlusMenu_00` : `Pa_Equip_00-Pa_HeadEquip_00-Pa_Guide_00-T_Guide_00`.

**Text API:** the text system only shows messages by key, so plain text gives MsgNotFound.
- `TEXT_INIT(desc)`, then `0xA6AFE0(desc, &file, &label, 1)`, then `0xA67D10(guide, desc)` (= `TEXT_APPLY([guide+0x20], T_Guide_00, desc, 1, 0)`).
- Guides live in the screen's guide array (`+0x5E8/+0x5F0`, or `+0x2E0/+0x2E8`).

**0.13:**
- At the open (hook 0x208350, return address 0x33F9594), the code picks the array with exactly three guides that all hold a `T_Guide_00` pane, and sets guide 1 to Unequip/Equip.
- The next non-mask open restores Sort.
- **Focus:** on the first name refresh of an open, the cursor moves to the held mask's tile (`[slide+0x4C]`, `MOVE_HIGHLIGHT 0x33C9800`, then the native refresh).

**Not verified in game.** Risks: the guide array offset, whether the layout binding re-sets 'Sort' later, the focus timing.

---

# Hyrule Masquerade, Lichii test 0.12 (2026-11-22)

**0.11 in game:** all masks show as tiles (the list rewrite works), and the swaps work (Truth, Skull, Spooky each pushed and equipped). But every name reads MsgNotFound and every icon is the same.

**My misreading, corrected:** `log_hex` prints hex; 'quest step (+1) 13' is 0x13 = 19, i.e. step 18 = **Complete**. All eight masks really are unlocked, so there never was an unlock bug in 0.10.

**Rodata base:** it is `0x3C47000` (registry), not 0x3BE7000. My earlier string-reference searches used the wrong base.

**Fixes in 0.12:**
- **Icons.** The tile setup `0x33CA110(x0, x1 = index object)` keeps the index in x20, then overwrites x20 with an item id before the icon call at `0x33CA28C`. So the index is noted in the array hook at return address `0x33CA170` (the same function's call at `0x33CA16C`), and used by the icon hook. The first 24 icon calls are logged.
- **Names.** The text setter treats its string as a message key. Masquerade now reproduces the refresh's two paths:
  - `id = 0x33A6860(pouch, &actor_name)`;
  - if `0x33A78C0(pouch, id)` is set or id = 0x1E: `0xA745F0(pouch, &out = [0x4C7DAD0], id, 0)`, then `0x2B5480` copies the label;
  - otherwise the actor name is the key;
  - then `TEXT_APPLY([screen+0x20], T_Text_00, ...)`.
- The 'Sort' guide is still open.

---

# Hyrule Masquerade, Lichii test 0.11 (2026-11-22): mask tiles + swap on pick

- The user has **no backup**; after 0.10 the save holds Truth and the shop lends nothing. Picking the Bunny tile should restore the slot.
- **The bulk add is removed.**
- **Tiles:** hook 12 at the builder's last step `0xA6E250` (`add x0, x19, x24`; lock held; stub in udf `0xC80C`).
  - When the list holds exactly the held mask: one tile per (held or unlocked) mask, in the shop's order.
  - Extra tiles are free-list nodes (`+0x4A8`) holding the held entry's record. `tile_mask[]` names them, and the log shows each decision with the quest step.
- **Icon:** by the caller's index object `x20` (as Sync).
- **Name:** hook 13 at `0x33C8F50` (name refresh; stub `0xD5AC`). The native refresh runs first, then `T_Text_00` in `[screen+0x20]` gets the English title.
- **Close:** the tile at `[[screen+0x68]+0x4C]`. A non-held mask is pushed (swap) and then equipped.
- Tests: emulator (fake builder: count 4, nodes, records, free list, table) and input, all pass.
- **Not verified in game.** Risks: the game realizing copied records (Sync does the same, so likely OK), the cursor index object, the label layout.

---

# 2026-11-22: user decision - SWAP ON PICK

The selector shows every unlocked mask; picking one swaps it into the single mask slot (PushToPouch) and equips it. The borrowed mask comes back by picking it again.

**The 0.10 unlock bug:** the table in the shipped module (`[1,3,7,11,15,15,15,15]`) and the compiled comparison (`step+1 > threshold`) are both correct, so the quest read inside the add loop must have returned a later step than the 12 logged right after. It is unexplained: the next build logs the step and the decision per mask, and never adds in bulk.

**Plan (Armory Sync's proven blank-tile technique, `hhs_sync.c`):**
1. Hook the builder's unlock call (`0xA6E254 -> 0x3C42470`, an import stub; Sync patches the call site, so Masquerade hooks the stub entry filtered by return address `0xA6E258`). Under the lock, take free-list nodes (`+0x4A8`) and copy `entries[0]`'s record, one per unlocked mask not held, within the capacity (`+0x49C`). Keep Masquerade's own slot-to-mask order table.
2. Icon hook: the picture by slot index from that table, not by the record's name.
3. Name label: `TEXT_APPLY([screen+0x20], T_Text_00, ...)` on cursor moves, as Sync's `label_blank`.
4. Close: the selection is `[slide+0x4C]`, then the mask from the table. If it is not the held mask: PushToPouch (swap), then equip by name with the event.
5. Log the quest step and the decision per mask.

**Open:** the user's save after 0.10 (Truth held; the shop lends nothing). Restore the backup, or use the Bunny tile once the tiles work.

---

# 2026-11-22: 0.10 RESULT - do not use 0.10

- The pushes ran and each reported owned, but afterwards the list held only Truth (the last pushed); Bunny was gone.
- **The game's pouch holds ONE mask: PushToPouch replaces the held mask.** 'All masks in the inventory' is not possible through the pouch.
- Bug: Goron, Zora, Gerudo and Truth were pushed at quest step 12, although their unlock step is 15. Cause unknown; the next build must log the step and the decision per mask inside `sync_unlocked`.
- The user was told not to save, to restore the backup if they did, and to go back to 0.9.

**Design consequence:**
- List the unlocked masks as **virtual entries** in the selector, the way Armory Sync inserts its Unequip blanks under the builder lock (`0xA6E254`, free-list nodes and copied display records).
- On choosing one, push that mask (replacing the held one) and equip it.
- Quest implication for the user to decide: the held mask is then whatever was chosen last, so shop and NPC checks that need a specific borrowed mask in the pouch see only that one.

---

# Hyrule Masquerade, Lichii test 0.10 (2026-11-22)

**0.9 in game (log):**
- The quest read works (step 12 of 18, `Step05`).
- Mask On/Off works on the game state (took off / put on, verified by re-reading visibility); the user still needs to confirm it on screen.
- The list stayed Bunny only: the builder walks only masks already in the pouch, so non-owned masks never reach the filter.
- The guide's `TEXT_APPLY(outer, T_Guide_00)` returns 0: the text pane sits inside the part, not in the outer layout.

**Reference research (Mask Menu Unlock 1.0.2; SHA-256 matches Codex's `388fb3b9...`; read only, nothing copied):**
- AINB node `SeqOneShotPushToPouch`; completion bool expression `0x3FF081D5` read with `0x92720`.
- The native routine is `0x110D570`. The game's own call (`0x110D4B4`, in `0x110D370`) passes:
  - pouch `[[0x4C7E0D0]]`; name `{char*, cap}`;
  - w2 = `0x13FDD0(&u32, 0x58ED10(&name) + 0x70)` (the actor's own pouch value); w3 = count;
  - w4 = 8, w5..w7 = 0, and a stack byte 0.

**0.10:** the UI thread, while D-pad Up is held (phase PENDING, gate open), pushes each unlocked, non-owned mask once per press, the same way, and logs whether it is then owned. The ready-line hex offset is now computed from the prefix (0.10 is one character longer).

**Label:** still open. The part's own layout is needed; I will not guess object offsets that could crash the game.

---

# Hyrule Masquerade, Lichii test 0.9 (2026-11-22)

**0.7/0.8 in game:** only Bunny Hood; Y changed nothing; the label still said Sort.
- 0.7 read the manager with one dereference (needs `[[0x4C7E180]]`).
- 0.8 had the wrong key: I mis-converted 3925934864, which is `0xEA010310`, not `0xEA02E810`. GetEnum returned false.

**0.9:**
- Quest key fixed.
- **Mask On/Off is direct:** Y sets `toggle_req`. The selector's close runs `mask_toggle(pouch)`, reading the current mask with `READ_EQUIPPED 0xA7A860(gd, &ptr, pouch+0x3BC0, 0x300D8E63)` and `MASK_VISIBLE 0x2D04A0(pouch, 9)`.
  - When shown, it calls `CLEAR 0x33A6A40(pouch, &name, 0)` and remembers the mask.
  - Otherwise it equips that mask, or the remembered one, by name with the event.
  - The D-pad Up replay is gone.
- **Guide label:** hook 11 at `0x208350` (pacibsp; stub in udf padding `0xA9EC`), filtered to return address `0x33F9594` in mask mode.
  - It runs the native setup first, then takes outer = `[x19+0x28]`, logs `FIND_PANE(outer, Pa_Guide_00)`, and sets the text with `TEXT_INIT`/`TEXT_SET`, then `TEXT_APPLY(outer, T_Guide_00, desc, 1, 0)`.
  - **Unverified:** which of the three guides' `T_Guide_00` this reaches; that the outer layout accepts the text call; that the game does not reset the text.
- Tests: input (Y requests a toggle, never replays Up) and module (guide site native both ways) all pass.

---

# Hyrule Masquerade, Lichii test 0.7 (2026-11-22)

**0.6 in game: the selector OPENS** (user confirmed), with Bunny Hood. Y (bit `0x10`) closed it and replayed Up; whether the mask toggled is still unconfirmed. A press of A in the selector does nothing (yet).

**User requests (2026-11-22):**
1. All unlocked masks usable and placed into the inventory. This changes the brief's 'no grants'; it is the user's decision.
2. The guide's 'Sort' label should read 'Unequip' or 'Equip'.

**0.7 = request 1:**
- The shop quest is GameData enum hash `0xEA010310` (19 steps, NotReady .. Complete). Values are Murmur3 name hashes, verified against the default (NotReady = 1471695344).
- It is read with GetEnum `0x7E73D0(mgr [[0x4C7E180]], &u32, key)`. `0x3E0980` is SetEnum (never called).
- Unlock steps (my reading of the quest order, to confirm): Keaton 1, Skull 3, Spooky 7, Bunny 11, Goron/Zora/Gerudo/Truth 15.
- The filter lists owned or unlocked masks. Equipping a non-owned unlocked mask uses EQUIP_NAME, as Sync v1.0's unowned equip did, and the log says whether the game then counts it owned.
- Risk: extra masks in the save may confuse the shop quest. The user was asked to back up the save.

**Request 2 (next):**
- The menu layout is `ShortCut_01` (Layout2 format), with guide parts `Pa_Guide_00/01/02`. Each is a controller-key part with text pane `T_Guide_00` (icon `T_Icon_00`). Sync hides `Pa_Guide_00` as the Sort guide.
- Text API (from Sync): `0xA66F70` init descriptor, `0xA6A950` set from SafeString, `0xA67D30(layout, pane, desc, 1, 0)`.
- The outer layout is `[x19+0x28]` at the call `0x33F9590 -> 0x208350`.
- Still to establish: how to reach the part's own layout.

---

# Hyrule Masquerade, Lichii test 0.6 (2026-11-22)

**0.5 in game:** the sort override ran, and the list held Bunny Hood, but the screen still did not open.

**Cause:** the Quick Select open check at `0x32FEFA0` calls the builder at `0x32FF000`, then opens only when `[[0x4C7E0D0]]+0x498` (the list count) is above 1 (`cmp w8,#1; b.le` closed). The user's save owns one mask. Armory Sync always adds two Unequip blanks, so it never hits this.

**Fix in 0.6:** a tenth hook at `0x32FF014` (`ldr w8,[x8,#0x498]`). In mask mode, a count of 1 is read as 2, and execution resumes at the `cmp`.
- Its stub sits in udf padding at `0x934C..0x935C` (after a `b`, before the `pacibsp` at `0x9360`); the build verifies this.
- x16 and x17 are unused in that function.
- Tests: counts 0, 1 and 3, without the module, with the module outside mask mode, and in mask mode.

Risk to watch: the native screen may behave oddly with a single entry; the Unequip tile (planned) would give 2 anyway.

**Not yet verified in game.**

---

# Hyrule Masquerade, Lichii test 0.5 (2026-11-22)

**0.2-0.4 in game:** holding Up injected R, and the list builder ran in mask mode and listed Bunny Hood, but the Quick Select screen never opened.

Diagnostic 0.4 settled the button question:
- ctl#0 (of four controller objects) carries everything: A 0x1, X 0x8, **Y 0x10**, L 0x2000, R 0x4000, Up 0x10000.
- The player's own R shows the builder (`0xA6E154`) followed by the screen code (`0x33C8C94`, `0x33C9EBC`, `0x33C8F8C`, `0x33CA170`, icon). With the injected R, only the builder runs.

**Cause found (static):** at `0xA6E174` the builder calls `0x20FD90`, which reads a bool setting (hash `0xC6DAEA0E`, the Quick Select custom sort). When it is true, the builder takes the custom-order path at `0xA6E27C`, which orders by the item sort table; that table has no masks. Armory Sync forces 0 there in Armory mode (`hhs_sync_sort_read`).

**Fix in 0.5:** a ninth hook at `0x20FD90` (`cbz w2, 0x20FDFC`), filtered to return address `0xA6E178` in mask mode, returns 0.
- Its stub sits in five `udf` padding words at `0x36A20C..0x36A220`. The build checks that they are still padding and that no live installed IPS touches them.
- `build_lichii.py` now also scans every live installed `.ips` (read only).
- Tests: both native paths of the sort site (without and with the module), and the mask-mode return of 0.
- Diagnostics from 0.3/0.4 are kept for this test.

**Not yet verified in game.**

---

# Hyrule Masquerade, Lichii test 0.2 (2026-11-22)

**0.1 result in game:** it booted after the ModuleObject fix, but holding Up only toggled the mask: the gate never opened.
Cause: Edge-to-Edge Ultrawide HUD v0.4 rewrites the UI-update call at `0x340A4B4` into its own bridge, which calls `0x338B4C0` from its module, so the return-address filter `0x340A4B8` never matched. `0x340A4B4` is the function's only caller, so 0.2 drops the filter.
Armory Sync also rewrites every other filtered call site, but its stubs fall through with `b` and its module chains with tail jumps, so return addresses are kept (re-checked).

**User design change (2026-11-22):** D-pad Up no longer toggles the mask in gameplay; a tap does nothing. Inside the selector, **Y** (Square / Xbox X; bit 4, from the sead::Controller layout that matches A0 B1 L13 R14 Up16 RS24-27) is **Mask On/Off**: R is released (nothing is equipped), then after 20 frames one D-pad Up tap is replayed and the game toggles natively. Y stays hidden until released.
Releasing without moving a stick equips nothing (`equip_ok`); B cancel equips nothing.

**Other 0.2 changes:**
- The dispatcher saves q0-q31 (the input hook is mid-function, with vector registers live).
- Input is pinned to the controller whose Up press is being handled.
- Diagnostic: new presses inside the selector are logged as bits, to confirm Y is bit 4.
- `docs/INTERFACE_CONTRACT.md` still describes the tap as native; update it once 0.2 is confirmed.

Tests: `test_input.c` (tap, hold, aim, cancel, Y toggle timing, Y hiding, gate, player's own R and Y) pass; `test_module.py` passes, including ModuleObject untouched and q0-q31 preserved.
Package: `out/Hyrule Masquerade TEST 0.2 (Lichii).zip`, same folder name as 0.1. **Not yet verified in game.**

---

# Hyrule Masquerade, Lichii test 0.1

## 2026-11-22: first boot CRASHED; fixed in the rebuilt 0.1

- **Cause:** the module's C `.bss` started at data+0x200. The Horizon loader (rtld) keeps its own `ModuleObject` there (MOD0 module_object_offset): next and prev links at +0, +8, `dt_init` at +0x40.
- `hm_init` wrote main's base into `hm_main`, which sat on ModuleObject.next. rtld then followed it and called `[main+0x40]`, an address made of instruction bytes, so the boot crashed.
- `log_lines` sat on ModuleObject.prev, which looked like a full log counter, so no `[masquerade]` line was printed.
- **Fix:** the linker reserves data+0x200..0x400 (`__module_object`), and the module's variables now start at data+0x400. `build_lichii.py` refuses any variable in that range, and `test_module.py` fills the area with a marker and checks it is untouched after init and after every hook. That test fails on the crashing build and passes on the fix.
- Codex's probe had to be disabled: both use subsdk2, and the probe's copy won on the first launch.

## 2026-11-22 (second session): BUILT and offline-tested; waiting for the user's Lichii test

- `out/Hyrule Masquerade TEST 0.1 (Lichii).zip`: `0400486024DEC000/Hyrule Masquerade TEST/exefs/{subsdk2, E0F3CC...ips}` and `README.txt`.
- `build_lichii.py` checks:
  - the 8 original instructions match the game's code;
  - the 160-byte stub block and the hook sites are free against the suite registry, the Lichii built-ins (all recorded builds) and every installed mod;
  - there are no absolute relocations, and `.data` is empty.
- `test_input.c`: 19/19 (tap replay, hold to R, B cancel, closed gate, the player's own R untouched).
- `test_module.py` (Unicorn, the ZIP's own bytes), all pass:
  - init finds main, verifies the hook words, publishes the slot and logs the ready line;
  - with slot 0, sites behave natively;
  - input with the gate closed passes Up; with the gate open, an Up press is held back;
  - the UI and container sites continue natively with all registers and the SP preserved.
- **Not verified:** anything in the real game (the gate, the native Quick Select opening from the injected R, the mask list, icons, the equip).

Install: the user saves and closes Lichii, removes Codex's input probe (same subsdk2 and input point), then adds the folder.
Log lines start with `[masquerade]`. Read `eden_log.txt` only with the user's permission.

---

# Hyrule Masquerade, Lichii test 0.1: status at the stopping point (2026-11-22)

Nothing is built or installed yet. Lichii, the user's mods and Codex's workspace were not changed. The user's Lichii
still has Codex's read-only input probe v0.1 (subsdk2) installed.

## Written (not yet compiled)

- `hm_input.c`: the D-pad Up state machine.
  - A tap is held back, then replayed for 2 frames.
  - A hold of 200 ms or more, with the gate open, makes the game see R; Up is hidden. Release drops R.
  - B is passed through, and R is kept until Up is released.
  - With the gate closed, the press passes through untouched.
  - Pure integer code, to be built with `-mgeneral-regs-only`.
- `hm_module.c`: the C handlers behind one dispatcher (`hm_handle(r, stub, &target)`; `HM_CONTINUE`/`RETURN`/`TAIL`).
  - The UI gate is the suite's `hhs_hud_visible` logic.
  - Mask mode is decided at list build (container).
  - The filter lists the owned masks (game's owned-count).
  - Array, entry and open-screen capture.
  - Assign: blocks the open-time item, and on close equips the hovered mask (`[screen+0x2B0]`) with the game's equip
    and notification.
  - Icons: `-1` texture, then a request by actor name plus `_Sh`, and the equipment frame style (Sync's values); stock
    style is restored otherwise.

## Facts established (see ../docs/LICHII_FINDINGS.md)

**Buttons:** B bit 1, L 13, R 14, D-pad Up 16 (user's Lichii trace).

**Masks:** `EquipmentArray/12` = `Armor_Child_Mask_*` (Keaton, Skull, Spooky, Bunny, Goron, Zora, Gerudo, Truth), the
array Armory Sync lists.

**Hook sites.** The input site is a mid-function store; all others are function entries that Armory Sync does not patch.
All are free in every installed mod (checked against Codex's research/conflict-map.json).

| Hook | Site | Instruction | Caller return address(es) |
|---|---|---|---|
| input | `0x36A358` | `str w8,[x19,#0x114]` (resume `0x36A35C`) | — |
| ui | `0x338B4C0` | `ldrb w8,[x0,#0x46d]` | `0x340A4B8` |
| container | `0xA6F730` | `ldrb w8,[x0,#0x1c0]` | `0xA6E154`; mask mode tail-jumps to `0xA6F790` |
| entry | `0xA6EF20` | `pacibsp` | `0xA6E1BC` |
| array | `0xA6F690` | `cbnz w1,0xA6F6A0` | `0x33C8C94` open, `0x33C8F8C`, `0x33C9EBC`, `0x33CA170` |
| filter | `0x596AF0` | `pacibsp` | `0xA6E1E8` |
| assign | `0x1211C00` | `pacibsp` | `0x33C8ED8` open, `0x33C9AB8` close |
| icon | `0xA75EF0` | `pacibsp` | `0x33CA290`; not filtered in mask mode, because Sync sub-calls it |

The array stub's replay is out of `cbnz` range from the padding, so it becomes `cbz w1,1f; b 0xA6F6A0; 1: b 0xA6F694`
(20 bytes).

`x16`/`x17` are unused around the input site, and flags are dead there.

**Placement:**
- Stubs and common code at `[0x3C46F60, 0x3C47000)`: the 160 free bytes (common 28 B, 7 × 16 B, array 20 B = exactly
  160).
- Slot pointer in main BSS at `0x4E9B120`.
- Module slot `subsdk2`: it replaces Codex's probe. Both hook input, so the probe must be removed before installing.
- Avoid: `0x340A4B0` (Wallet Color Sync), and the Lichii built-ins `0x3C46200-0x3C46394` and `0x3C46800-0x3C46A68`.

## Next steps (in order)

1. **`glue.s`:**
   - Header: `ret`, `.word 0x1000` (MOD0), `.space 24`.
   - `initialize` at text+0x20 calls the C `hm_init`:
     - find main the suite's way: `svc #6` QueryMemory walking down, RX mapping ≥ the main text span, `[start+4]` = main's
       MOD0 offset;
     - check every hook word is `b stub_k`;
     - publish `hm_dispatch` into slot `0x4E9B120`;
     - log "ready".
   - `hm_dispatch`, entered with `x17` = stub address:
     - save x0–x30 and q0–q7;
     - call `hm_handle(sp, x17, &target)`;
     - restore (C may change r[]);
     - action RETURN: `ret`; otherwise `br target`.
   - Define `hm_main` and `hm_stub_offsets[8]` (order: input, ui, container, entry, array, filter, assign, icon).
2. **`build_lichii.py`:**
   - clang `--target=aarch64-none-elf -ffreestanding -fno-pic -O2` (`hm_input.c` with `-mgeneral-regs-only`), then
     ld.lld with a script: text at 0, `.rodata` at the page after text + 0x100, `.bss` at data page + 0x200. Require
     an empty `.data`.
   - The NSO: `hhs.core.nso_module(text, "HyruleMasquerade", rodata_tail, data_address, bss_size, text_pages)` from
     the suite.
   - The IPS: common code `adrp/add/ldar x16 slot; cbz x16,1f; br x16; 1: add x17,x17,#8; br x17`; each stub
     `adr x17,.; b common; <replay>; b site+4`; hook words `b stub`, assembled with keystone at their absolute
     addresses.
   - Verify:
     - each original word matches `.hud-analysis/text.bin`;
     - stubs and sites are free against the suite registry, the Lichii built-ins and every installed mod's IPS records;
     - the stub area is within main's executable padding.
   - Package `Hyrule Masquerade TEST 0.1 (Lichii).zip`: `0400486024DEC000/Hyrule Masquerade TEST/exefs/{subsdk2, E0F3CCFAF50065AE4EA01EB5AEB13B1A45DA3348.ips}` and `README.txt`.
3. **Tests:**
   - the host-compiled `hm_input_step` scenarios: tap, hold, cancel, gate-closed press, quick re-press;
   - Unicorn: init against a fake main, the dispatcher's register preservation, and each handler's continue / return /
     tail.
4. **User test.** Ask the user to save and close Lichii, remove Codex's input probe and install the test ZIP. Expected:
   - a D-pad Up hold opens the Quick Select listing owned masks;
   - release equips;
   - a tap keeps the normal action;
   - B cancels;
   - R and L (Armory Sync) are unchanged.
   Then read `eden_log.txt` `[masquerade]` lines, with the user's permission.

Left for after 0.1: the Unequip tile, the 3×3 layout and navigation (Sync's grid hooks are the model), "nothing aimed
means nothing" on close, and the recomp HSML edition (the same handlers over the runtime's hooks).
