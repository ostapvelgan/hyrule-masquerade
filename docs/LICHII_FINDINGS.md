# Hyrule Masquerade: Lichii findings (Claude)

## 2026-11-22: input bits (user's Lichii session)

Codex's read-only input probe v0.1 was already installed and booted normally. The user ran the sequence: hold L, hold R,
tap D-pad Up, hold D-pad Up, press B. The log was read once with the user's permission:
`%APPDATA%\lichii\log\eden_log.txt`, lines `[hm-input]`, captured at main+0x36A320 (`raw` = the word at `[x19+0x104]`).

| Button | raw | bit |
|---|---|---|
| A | 0x00000001 | 0 |
| B | 0x00000002 | 1 |
| L | 0x00002000 | 13 |
| R | 0x00004000 | 14 |
| D-pad Up | 0x00010000 | 16 |
| right stick up / down / left / right (earlier trace) | 0x01000000 / 0x02000000 / 0x04000000 / 0x08000000 | 24..27 |

Timing in this session:
- L held 575.63–576.88 s;
- R held 579.28–580.42 s;
- Up tap 581.88–582.00 s (120 ms);
- Up hold 583.42–584.67 s;
- B at 586.73 s.

Taps of A appear at 557–560 s.

The layout matches Hyrule Armory Sync's hold mask (`[[[main+0x4C7EF30]] + 0xB0/0xD0/0xD8] + 0x114`, L bit 13, R bit 14).
So "R held" for the native Quick Select is bit 14 in the same word Sync reads, and Sync's Armory mode needs L, not R.

## Design consequences (Lichii)

- **Masks are in the equipment array.** `EquipmentArray/12` holds `Armor_Child_Mask_Truth`, `Goron`, `Zora`, `Gerudo`,
  `Bunny`, `Spooky`, `Skull` and `Keaton` (Codex, research/base-mask-records.json). Array 1 is the same array Armory
  Sync lists for swords and shields.
- **Opening:** L and R both open the native Quick Select (sequence node `SeqOneShotSortShortCut`; Sync notes). While D-pad
  Up is held past 200 ms, Masquerade sets bit 14 (R) and clears bit 16 (Up) where the raw word is read (main+0x36A320,
  Codex's v0.1 site, known to boot with the user's mods). A shorter press replays the Up tap.
- **List:** at the list build, Masquerade mode (set by its own input state, not by L) lists the owned, age-usable masks
  plus Unequip from array 1. Hooks go on the side of each call Sync does not patch: function entries where Sync patches
  call sites, and the other way round. Each mod passes through when its mode is off.
- **Commit:** on close, the aimed mask is equipped through the game's equip-by-name (`0xA7ACD0`), or cleared (`0x33A6A40`).
- **Avoid:**
  - the UI-update site `0x340A4B0` (Wallet Color Sync's bridge);
  - the reference mod's caves and those of other installed mods (the reference mod's black screen);
  - module slots subsdk3, 4, 5, 6, 7 and 9 (in use). Codex's probe uses subsdk2.
