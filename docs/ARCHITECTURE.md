# Architecture — Hyrule Masquerade
Design: "Armory Sync for masks". The masks live in the game's equipment array 12; holding D-pad Up makes the game believe R is
held, so the **native Quick Select** opens in mask mode. The mod filters the list to unlocked masks, supplies icons and names
through the game's own message keys, focuses the worn mask, and on release swaps the chosen mask into the pouch's single mask
slot (the game's PushToPouch routine) and equips it.

| Part | Lichii | HSML |
|---|---|---|
| Input (hold/press/release, Y toggle) | `lichii/hm_input.c` (shared C, unit-tested by `test_input.c`) | same file |
| Selector / list / icons / labels / equip | `lichii/hm_module.c` (subsdk2 module, C compiled freestanding) + `glue.s`, IPS stubs in main padding | `hsml/hm_hsml.c` (DLL), sites `hsml/masquerade-sites.json` |
| Build | `lichii/build_lichii.py` (clang → ELF → NSO, IPS, conflict checks) | `hsml-runtime/runtime/build.ps1 -Config mods.json` |

Lessons that matter to porters (from `STATUS.md`): never put variables at module data+0x200 (rtld's ModuleObject); return-address
filters break when another mod bridges a call with `blr`; HSML runs the last-installed detour first.
Shared component: `hsml-runtime/` and `lichii/hhs-buildlib/` are copies of the Hyrule HUD Suite shared code.
