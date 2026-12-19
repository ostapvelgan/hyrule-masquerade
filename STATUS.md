
## 2026-12-04 - version 1.3 (not yet published)

- Standard's fix: Y keeps the mask recorded (HUD icon stays), picks swap like the Happy Mask Shop, the drawer follows the shop's quest schedule.
  Both variants (2026-12-19): D-pad Up is left to the game while another Quick Select drawer is open; Quick Toggle + Amiibo's opening
  cursor tile has its look from the first frame. Version 1.3 is set in `mods.json`, the generated site table, both package templates and the log lines.
  Documented in `README.md`, `INSTALL.md`, `RELEASES.md`, `KNOWN_ISSUES.md`. The 1.3 play test entry in `packages/masquerade.json` is still to be recorded.

## 2026-12-04 - version 1.2 (not yet published)

- Quick Toggle + Amiibo variant added (`packages/masquerade-quick-toggle.json`); CI packs a ZIP per variant. Version 1.2 is set in `mods.json`
  and the generated site table, so both variants' binaries report it. Documented in `README.md`, `INSTALL.md`, `RELEASES.md`, `KNOWN_ISSUES.md`.

## 2026-11-22 - HSML edition v1.0 (build 1)

- Source: `hsml/hm_hsml.c` (port of lichii/hm_module.c v1.0) + `lichii/hm_input.c` unchanged; sites `hsml/masquerade-sites.json`
  (20 sites, 14 hooks; every `at` checked as `bl target` in main); build entry `masquerade` in `mods.json`; package template
  `packages/masquerade.json` (CC BY-NC-ND, HSML attribution Clausioporosis (ClaudioSchmidt), ripDZL research note).
- Build: `native/runtime/build.ps1 -Config <ws>\mods.json -OutRoot <ws> -Only masquerade` -> out/masquerade/standard/
  HyruleMasquerade.dll (83,456 bytes, sha256 cd4a5244...). Package: `tools/make-package.ps1 -Template masquerade -Config
  <ws>\mods.json` -> dist/Hyrule Masquerade v1.0 (HSML).zip (37,661 bytes, sha256 ba3120c9...): DLL, hhs-package.json, NOTICES.txt only.
- Differences from Lichii, by design:
  - input: a call hook on the controller update (0x36A1D4 -> 0x36A220); after it, held [+0x114] goes through hm_input_step and
    pressed [+8] / released [+0xC] are recomputed, hidden bits cleared from repeat [+0x10]; skipped on the update's early exit
    ([ctl+0x139] bit 0).
  - container: the call goes on first (so Armory Sync, later in HSML's chain, resets its mode as its Lichii call-site patch did),
    then x0 = the equipment array's container.
  - open check: entry-replace on 0x32FEFA0; the list kind (w20) noted by a call hook on the build (0x32FF000 -> 0xA6E0D0); after
    the check, mask mode + kind <= 2 + count 1 -> 0x834960(obj+0x30, 1) again.
  - icon: slots drawn as mask frames are tracked and put back as stock slots before their next item-menu setup.
  - guide/text hooks omitted (Sort label: known issue, as in Lichii v1.0).
- Checked: verify_port_symbols (new -ModSrc option) on Longshot 3.0.0, 3.1.1, Hookshot 3.0.2: 14 hooks, 53 calls, 18 caller
  filters, all ok. Installed by the Manager backend into an isolated Longshot 3.1.1 test game with the six suite mods.
- Not yet: runtime load (hsml.log) and gameplay test.
- 2026-11-22 13:15 runtime + gameplay on isolated Longshot 3.1.1 (HSML 2.0.0, all six suite mods): loaded, 14 hooks (8 chained
  with Armory Sync); user: "It works!". Log: 7 opens, 8 tiles at quest step 15, focus on the worn mask each time, swaps into the
  mask slot (Goron, Gerudo, Skull, Truth) and equips. Sync saw every build as items. Not in the log: B cancel, Y Mask On/Off,
  L Armory drawer; Hookshot and Longshot 3.0.0 not played.

## 2026-11-22 - v1.0 (HSML) release candidate: `release/v1.0 (HSML)/` (not published)

- `Hyrule Masquerade v1.0 (HSML).zip` (37,845 bytes, sha256 959f44c4...): hhs-package.json, hsml/HyruleMasquerade.dll (unchanged,
  sha256 cd4a5244...), NOTICES.txt only. Rebuilt only to add the gameplay record to the manifest (packages/masquerade.json,
  runtime.variants[0].verified: Longshot v3.1.1 gameplay, 2026-11-22). The test game still has the ZIP from before this change
  (same DLL; manifest without the record).
- `README - Hyrule Masquerade v1.0 (HSML).txt`: controls, install (Manager 1.2.1 "Add mod ZIP", or by hand into mods\ with
  HSML 1.3.0+), Sort known issue, save note, CC BY-NC-ND 4.0, HSML credit, ripDZL research note. `SHA256SUMS.txt`: both
  files, checked.
- Tested: gameplay on Longshot 3.1.1 + HSML 2.0.0 with the six suite mods (open, 8 masks, focus, swap, equip); port check on
  Longshot 3.0.0, 3.1.1, Hookshot 3.0.2. Not yet: B cancel, Y Mask On/Off, Armory Sync's L drawer on HSML; gameplay on
  Hookshot 3.0.2 and Longshot 3.0.0.
- Not in the Manager's built-in packages: bundling it needs a Manager update (or the planned update catalog).
