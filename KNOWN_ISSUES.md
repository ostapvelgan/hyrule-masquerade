# Known issues — Hyrule Masquerade
- **Sort button:** the button guide next to Y in the mask drawer still reads "Sort"; it is Mask On/Off (an Equip/Unequip label is planned).
- Quick Toggle + Amiibo: the very first time the drawer opens after loading, a tile can show its normal colour for one frame before the right one (blue or light brown).
- Quick Toggle + Amiibo: the tile colours are written by the mod, because the drawer tile has no blue state of its own; it uses the game's own colour values (the HUD cross item's blue, the tile's own light brown and normal), and writes nothing if a tile does not read back as one of those.
- Quick Toggle + Amiibo: the prompt's words "Select / Equip", "Select / Unequip" and "Consumes magic." are English in every language.
- Picking a borrowed mask changes the saved mask slot, exactly like swapping at the shop.
- HSML: opening, the eight tiles, focus, swap and equip were played on Longshot 3.1.1; B cancel, Y Mask On/Off and Armory Sync's L drawer not yet confirmed there.
- HSML detour order: on hooks shared with Armory Sync, Masquerade's detours run first (folder order) and call the original first.

## Lichii edition
Version 1.3's fix for Standard is in the HSML edition; these two issues are still in the Lichii edition (not changed by it).
- Y in the mask drawer clears the equipped mask, so the HUD mask icon is lost. Quick Toggle + Amiibo avoids it.
- Picking masks from the drawer piles them up in the inventory, which empties the Happy Mask Shop's shelves. Quick Toggle + Amiibo avoids it.
