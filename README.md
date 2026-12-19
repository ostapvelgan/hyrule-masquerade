# Hyrule Masquerade

## Community development

**Open Source — Community Ports Welcome — Reduced Active Maintenance**

These are the existing PixelSage releases, preserved for the community; this publication is not a new gameplay update.
The currently published Lichii and Longshot packages are our final actively maintained release line for now.
Community forks, modifications, improvements and recompilation ports are welcome under each file's applicable source license.
Keep copyright, license and third-party notices intact. Credit and links to PixelSage are appreciated, not extra license conditions.
Unofficial ports are maintained independently by their authors. PixelSage does not commit to future recompilation or HSML
compatibility, regular pull-request review, or ongoing support for upstream updates.

> **Released.** Downloads: https://gamebanana.com/mods/744088 · Source · License: MIT + GPL-3.0-or-later parts (see `NOTICE.md`).

A mask quick select: hold D-pad Up and the game's own Quick Select opens as a drawer with the eight masks the Happy Mask Shop has unlocked (Keaton, Skull, Spooky, Bunny Hood, Goron, Zora, Gerudo, Mask of Truth). Aim, release to wear; B cancels; Y = Mask On/Off, and the HUD mask icon stays. Closing the drawer plays the game's double pop only when the worn mask or its on/off state changed, otherwise the game's plain close sound. A pick works like a swap at the Happy Mask Shop: you hold the picked mask and the others go back to the shop's shelves. The drawer offers what the shop itself offers at that point of its quest.

### Quick Toggle + Amiibo variant (since 1.2)
A one-button alternative to Standard; install one or the other, not both.

> **Amiibo masks need your own amiibo.** This variant gives you no amiibo mask. An amiibo mask appears in the drawer only after you scan your own amiibo (a figure, or your own amiibo file) with the game's amiibo item and pick up the mask the game drops. Until then the drawer shows only the shop masks: that is expected, not a bug. How: see *Getting an amiibo mask in the game* below.

- Tap D-pad Up (under 200 ms): the game's own on/off for the item in the quick slot, a mask or the Lens of Truth. The item stays recorded, so its HUD icon stays.
- Hold D-pad Up (200 ms): the quick select opens as a drawer of masks, with the Lens of Truth as the last tile when you own it (child or adult, also with an empty magic meter). It opens on the quick slot's current item. Aim and release to wear a different mask; B cancels.
- A marks the tile under the cursor with Equip or Unequip; the drawer stays open and the game never sees the A. Press A again to flip the choice; A on another tile moves the mark there. Only the release of D-pad Up carries the choice out, and only while the cursor is on the marked tile: a release on any other tile is a plain release, and the mark is dropped. B cancels everything.
  - Mask, Equip: you wear it. Mask, Unequip: it is armed but hidden (the quick slot holds it, it is not on your face, so a tap puts it on). A worn mask that you Unequip comes off and stays armed.
  - Lens, Equip: it is armed and switched on with the game's own toggle, so the game's rules apply (it drains magic; with none, or where the Lens is refused, it stays armed and off). Lens, Unequip: it is armed and off, and switched off if it was on.
  - The first A gives Unequip on the worn mask, on any other mask, and on the Lens while it is on; it gives Equip on the armed, hidden mask and on the Lens while it is off or not the current item.
- A plain release (no A pressed) on the current item changes nothing: the worn mask, the armed hidden mask, the Lens while on, or the armed Lens while off. On another mask it wears it; on the Lens it arms it, off, and spends no magic.
- The prompt: the "Select" prompt shows the right stick and A, and reads "Select / Equip" or "Select / Unequip": what A does next on the tile under the cursor. On the Lens of Truth, "Equip" is followed by "Consumes magic." in the green the game uses for magic costs in its own descriptions. The words are English in every language; "Select" is the game's own text.
- The tile looks follow what the release will leave: blue = worn, or on; light brown = armed but hidden, or off; every other tile normal. They change at each A. Each A plays the tile's Assign animation and the Equipment screen's own sound for the choice: its mask Equip / Unequip sounds for masks (amiibo masks included), its Lens sounds for the Lens. The top-left quick slot is drawn by the game as before (dark when armed, blue when on), and after a release that changes it, it bounces as it does for a tap.
- Sounds at the release: a release that changes something plays the Equipment screen's sound for what it did, in place of the drawer's close sound (a plain release on the Lens arms it off: the Lens Unequip sound). A release that carries out the choice you marked with A plays only the plain close, since the A already sounded; a release that changes nothing plays the plain close.
- A pick works like a swap at the Happy Mask Shop and follows the shop's quest schedule. Amiibo masks you have scanned and picked up (see the note above) come after the shop masks, and the Lens of Truth comes last. One head item is held at a time: the Lens and a mask replace each other, as in the Equipment screen. One amiibo mask is in the inventory at a time: picking one swaps it in for the one held before, which stays in the drawer. A plain release on the Lens takes no mask out of the inventory. Compatible with the Majora's Mask mod, whose mask appears once picked up.
- Y in the drawer is the game's own Sort; in By Recently Selected, an item you equipped or unequipped counts as a pick like any other.

#### Getting an amiibo mask in the game
1. Turn amiibo on: System tab > Options > Game tab > amiibo, and enable it. It then reads "amiibo enabled".
2. On Triforce: put your own amiibo file in the game folder's `amiibo` folder. Then go to System tab > Options > System tab (Triforce's own) > NFC tag, pick your figure file and press Scan. It then reads "waiting".
3. Select the amiibo item (the amiibo logo) with R, then use it with ZR on clear, open ground.
4. Pick up the mask the game drops. From then on it is in the drawer.

## Platforms
| Platform | Implementation | Release status |
|---|---|---|
| Lichii (Switch 2 emulator, build 177) | AArch64 `subsdk` module + IPS32 patch (`lichii/`) | existing release; reduced maintenance |
| Longshot (PC recompilation) via the HSML loader | Windows DLL loaded by HSML (`hsml/`) | existing release; reduced maintenance |
| Hookshot | same HSML DLL (played during development) | no |
| Triforce (Linux) via HSML's native Linux loader | native `.so` loaded by HSML (`hsml/`, built by CI; see `BUILDING.md`) | version 1.3, not yet published (Standard and Quick Toggle + Amiibo) |
| ReLink, other ports | community ports welcome — see `docs/PORTING.md` | no |

## Repository layout
```
lichii/            Lichii edition: hm_module.c (selector), hm_input.c (input, shared with HSML), hm_init.c, glue.s, build_lichii.py, tests
  hhs-buildlib/    copy of the Hyrule HUD Suite Lichii build library (hhs/, registry/) used by build_lichii.py
hsml/              HSML edition: hm_hsml.c, masquerade-sites.json
hsml-runtime/      copy of the shared HSML adapter (runtime/, src/core) used to build hsml/
vendor/codex-2026-11-22/   selector / equipment / input service snapshot (PixelSage work, Codex-assisted)
src/               read-only HSML probe used during development
gen/, packages/, mods.json   generated site tables, package templates, build config
docs/              ARCHITECTURE, HOOKS, PORTING, SOURCE_STATUS, INTERFACE_CONTRACT, findings
```

## License
**MIT** for the Lichii edition, `hsml/`, `vendor/`, tools and docs; **GPL-3.0-or-later** for `hsml-runtime/src/core/longshot/host/hhs_core.c` and `hsml-runtime/runtime/include/hos.h` — so the **HSML DLL is GPL-3.0-or-later**. Third-party folders keep their licenses. Details: `NOTICE.md`.
Credit: please mention "Based on … by PixelSage" and link the GameBanana page and this repository (a request, not a license condition — see `CONTRIBUTING.md`).

## Building at a glance
| Need | Version used for the published files | Notes |
|---|---|---|
| Python | 3.13 (3.10+ works) | `pip install keystone-engine==0.9.2 unicorn zstandard Pillow` (`lichii/requirements.txt`) |
| llvm-mingw (clang + LLD) | 23.1.5 (the one Longshot 3.0.0's launcher installs) | other versions build working but not byte-identical binaries |
| Windows PowerShell or PowerShell 7 | 5.1 / 7 (7 required on Linux) | HSML build scripts |
| HSML | 1.3.0 / 2.0.0 (Windows); 2.1+ (Linux) | only to *run* the HSML edition (https://gamebanana.com/mods/741559) |

**Game-derived inputs you must provide yourself (never included, never commit them):** from your own legally obtained dump of
*The Legend of Zelda: Ocarina of Time* (Switch 2, title 0400486024DEC000, update v131072, main Build ID E0F3CCFAF50065AE4EA01EB5AEB13B1A45DA3348):
- `text.bin` — the decompressed `.text` segment of `main` (Lichii build)
- (HSML build: no game input)
Put them in one folder and point `HHS_ANALYSIS` at it. The builders verify the `.text` fingerprint and every hooked instruction and refuse anything else.

```powershell
$env:HHS_ANALYSIS   = "<folder with your game-derived inputs>"
$env:HHS_LLVM_MINGW = "<llvm-mingw root>"          # optional if Longshot's launcher installed one
python tools/check_env.py                          # checks everything below
$env:HHS_LICHII_LOAD = "<an empty folder>"   # skip the check against mods installed in your own Lichii
python lichii\build_lichii.py --release          # writes lichii\release\Hyrule Masquerade v1.0 (Lichii).zip
powershell -ExecutionPolicy Bypass -File hsml-runtime\runtime\build.ps1 -Config mods.json -Only masquerade -OutRoot build
```
Expected results and which published file each build reproduces byte-for-byte: `docs/SOURCE_STATUS.md`. Full details: `BUILDING.md`.

## Documentation
- `docs/ARCHITECTURE.md` — how the mod works on each platform, shared vs independent components
- `docs/HOOKS.md` — every game address the mod touches
- `docs/PORTING.md` — adapting it to another recompilation
- `docs/SOURCE_STATUS.md` — which source builds which published file, and what has been verified
- `BUILDING.md`, `INSTALL.md`, `RELEASES.md`, `KNOWN_ISSUES.md`, `CREDITS.md`, `CONTRIBUTING.md`

No game files, decoded executables, other authors' mods or saves are included. Every build reads your own game dump.
