# Hooks — Hyrule Masquerade

Where the mod attaches to the game. Addresses are offsets into the game's `main` executable
(title 0400486024DEC000, update v131072, Build ID E0F3CCFAF50065AE4EA01EB5AEB13B1A45DA3348).
On the PC recompilations a main offset `X` is the guest function `f_<0x80020000 + X>` (e.g. 0x340A498 → `f_8342A498`).

## Lichii edition — IPS records of the published packages

Every record the published IPS writes. Hook sites get a branch into a bridge in main's code cave; the bridge jumps
through a pointer slot that the mod's `subsdk` module fills at start-up (so the patch is inert without the module).

### `hyrule_masquerade_v10_lichii_.zip`

| Main offset | Bytes | Registry note |
|---|---|---|
| 0x944C | 16 |  |
| 0xAAEC | 16 |  |
| 0xC90C | 16 |  |
| 0xD6AC | 16 |  |
| 0x182CC | 16 |  |
| 0x1DBAC | 16 |  |
| 0x208450 | 4 |  |
| 0x20FE90 | 4 |  |
| 0x36A30C | 20 |  |
| 0x36A458 | 4 |  |
| 0x596BF0 | 4 |  |
| 0xA67E30 | 4 |  |
| 0xA6E350 | 4 |  |
| 0xA6F020 | 4 |  |
| 0xA6F790 | 4 |  |
| 0xA6F830 | 4 |  |
| 0xA75FF0 | 4 |  |
| 0x1211D00 | 4 |  |
| 0x32FF114 | 4 |  |
| 0x338B5C0 | 4 |  |
| 0x33C9050 | 4 |  |
| 0x3774450 | 4 |  |
| 0x3C47060 | 160 |  |

## HSML edition — hook sites (compiled into the DLL)

Kinds: `call` = the call instruction at `at` (to `target`) is redirected to the host function;
`entry` = a hook on a function's first instruction; `guard`/`callee` see the site file's `about`.

### `masquerade-sites.json` — Hyrule Masquerade

> Hyrule Masquerade v1.0, HSML edition: the hooks of the released Lichii v1.0 (lichii/hm_module.c) as HSML sites. Call sites keep the game's return address in x30; each `at` checked as `bl target` in main (build E0F3CCFA).

| id | kind | at | target | host function |
|---|---|---|---|---|
| input | call | 0x36A1D4 | 0x36A220 | `hm_input_update` |
| ui | call | 0x340A4B4 | 0x338B4C0 | `hm_ui` |
| container | call | 0xA6E150 | 0xA6F730 | `hm_container` |
| sort_read | call | 0xA6E174 | 0x20FD90 | `hm_sort` |
| entry | call | 0xA6E1B8 | 0xA6EF20 | `hm_entry` |
| filter | call | 0xA6E1E4 | 0x596AF0 | `hm_filter` |
| tiles | call | 0xA6E254 | 0x3C42470 | `hm_tiles` |
| build | call | 0x32FF000 | 0xA6E0D0 | `hm_build` |
| open_check | entry |  |  | `hm_open_check` |
| array1 | call | 0x33C8C90 | 0xA6F690 | `hm_array` |
| array2 | call | 0x33C8F88 | 0xA6F690 | `hm_array` |
| array3 | call | 0x33C9EB8 | 0xA6F690 | `hm_array` |
| array4 | call | 0x33CA16C | 0xA6F690 | `hm_array` |
| open_assign | call | 0x33C8ED4 | 0x1211C00 | `hm_assign` |
| close_assign | call | 0x33C9AB4 | 0x1211C00 | `hm_assign` |
| slot_icon | call | 0x33CA28C | 0xA75EF0 | `hm_icon` |
| name | entry |  |  | `hm_name` |
| select_none | call | 0x33C8D18 | 0x3774350 | `hm_select` |
| select_miss | call | 0x33C8EB8 | 0x3774350 | `hm_select` |
| select_found | call | 0x33C8F08 | 0x3774350 | `hm_select` |

### `variants/quick-toggle/sites.json` — Quick Toggle + Amiibo only (7 more sites; Standard's table is unchanged)

The prompt's open hook, and four sites for the tile looks. The tile setup call, the cursor update and the close's two calls are on the screen the R drawer and Hyrule Armory Sync's L drawer share: outside the mask drawer they only run the game's own function and check for a colour of ours left on a tile (put the game's own State colours back).

Two sites for the HUD quick slot's bounce after a drawer change: the HUD guide's update (0x2D4970, x0 = the guide part; every frame, it returns after one comparison unless a bounce is due) and its call of the D-pad item's SetUsing at 0x2D4D94 (only when the item's look changes). At a drawer change the call runs without its animation, and 150 ms later the entry hook calls SetUsing with the animation on the guide part the game passes that frame (its up item `[G+0x68]`, using flag `[G+0x120]`).

| id | kind | at / function | target | host function |
|---|---|---|---|---|
| shortcut_open | entry | 0x33F9500 | | `hm_shortcut_open` |
| tile_equip | call | 0x33CA504 | 0x33BCE60 | `hm_tile_equip` |
| grid_update | entry (replaced; the stock update runs first) | 0x33C9270 | | `hm_grid_update` |
| close_state | call | 0x33C9B9C | 0x33BCE60 | `hm_close_state` |
| close_assign | call | 0x33C9BA4 | 0x33BCF90 | `hm_close_assign` |
| head_update | entry | 0x2D4970 | | `hm_head_update` |
| head_using | call | 0x2D4D94 | 0x33BACF0 | `hm_head_using` |
