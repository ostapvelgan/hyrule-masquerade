# Installing Hyrule Masquerade (no installer needed)

Download from GameBanana (see `RELEASES.md`). Install **one** variant per mod.

## Variants
Standard: hold D-pad Up for the mask drawer, Y = Mask On/Off (the HUD mask icon stays). A pick works like a swap at the Happy Mask Shop (you hold the picked mask, the others go back to the shop's shelves), and the drawer offers what the shop itself offers at that point of its quest. Quick Toggle + Amiibo (since 1.2, its own ZIP): tap D-pad Up = the game's on/off for the quick slot's item (a mask or the Lens);
hold 200 ms = the drawer, with the Lens of Truth as its last tile (when you own it); release on a different mask to wear it, or on the Lens to arm it without spending magic; B cancels; Y = the game's Sort; the HUD mask icon is never cleared. In the drawer, A marks the tile under the cursor with Equip or Unequip (A again flips it) and the release of D-pad Up carries it out; the prompt reads "Select / Equip" or "Select / Unequip" with the right stick and A. A plain release on the current item changes nothing. Install one of the two.
Quick Toggle + Amiibo picks work like a shop swap and follow the shop's quest schedule; it supports the amiibo masks (each is listed once you have scanned
your own amiibo in the game and picked the mask up; a pick swaps it in for the amiibo mask held before, which stays in the drawer) and is compatible with the Majora's Mask mod.

**Amiibo masks need your own amiibo.** Quick Toggle + Amiibo gives you no amiibo mask: each appears only after you scan your own amiibo (a figure, or your own amiibo file) with the game's amiibo item and pick up the mask the game drops. Until then the drawer shows only the shop masks, as expected.

To get one: (1) System tab > Options > Game tab > amiibo: enable it (it reads "amiibo enabled"); (2) on Triforce, put your own amiibo file in the game folder's `amiibo` folder, then System tab > Options > System tab (Triforce's own) > NFC tag: pick your figure file and press Scan (it reads "waiting"); (3) select the amiibo item (the amiibo logo) with R, then use it with ZR on clear, open ground; (4) pick up the mask the game drops.

## Lichii
1. Close the game. 2. In Lichii right-click *The Legend of Zelda: Ocarina of Time* → **Properties → Add-Ons → Import Mod from ZIP**.
3. Choose the downloaded ZIP (it contains `0400486024DEC000/<mod folder>/exefs/...`). 4. Make sure it is ticked; untick older
versions and mods that use the same `subsdk` slot. 5. Start the game.
Uses `subsdk2`: disable other `subsdk2` mods, including Masquerade test/probe builds.
**Uninstall:** Properties → Add-Ons → untick or remove the add-on.

## Longshot (HSML)
1. Close Longshot. 2. Install the official HSML loader once — https://gamebanana.com/mods/741559 — by extracting it into the
folder that holds `bin\` and `longshot.exe`. 3. Extract this mod's ZIP and copy its `Hyrule Masquerade` folder into `<Longshot>\mods\`
(→ `mods\Hyrule Masquerade\hsml\*.dll`). 4. Start the game; `hsml.log` lists the mod as loaded.

**Uninstall:** delete `mods\Hyrule Masquerade\` (or rename it to start with `_`). Do **not** remove HSML to uninstall one mod.

## Linux (Triforce, HSML)
1. Close the game. 2. Install HSML's native Linux loader (HSML 2.1 or newer) once, following its own Linux steps (https://github.com/ClaudioSchmidt/hsml):
extract its Linux zip into the port's folder, the one holding `bin/`. 3. Extract this mod's ZIP and copy its `Hyrule Masquerade` folder into the game's
`mods/` folder (→ `mods/Hyrule Masquerade/hsml/HyruleMasquerade.so`). The same ZIP also holds the Windows DLL; the loader picks the `.so`.
4. Start the game the way HSML's Linux steps say: `sh hsml/hsml-start.sh` (HSML is injected by `LD_PRELOAD` through that script;
the game does not load it by itself). `hsml.log` in the game folder lists the mod as loaded.
Until it's fixed in HSML (a fix is pending there), the suite's HUD stacking does not work between a `.so` mod and a suite mod still loaded as a DLL:
install the suite's mods as `.so` builds together where they exist.

**Uninstall:** delete `mods/Hyrule Masquerade/` (or rename it to start with `_`). Do **not** remove HSML to uninstall one mod.
