# Source status — which source builds which published file

Verified on 2026-11-25 by building this repository's sanitized tree in an isolated temporary copy: Lichii builds with the
owner's own decoded `text.bin`/`PaNumDisplay_00.buil` and Python 3.13 + keystone/unicorn; HSML builds with llvm-mingw
(clang 23.1.5, the version Longshot 3.0.0's launcher installs). Published files = the GameBanana downloads listed in `RELEASES.md`.

| Published file | Source | Build | Result |
|---|---|---|---|
| Lichii `hyrule_masquerade_v10_lichii_.zip` | `lichii/` (`hm_module.c`, `hm_input.c`, `hm_init.c`, `glue.s`) + `lichii/hhs-buildlib` | `python lichii/build_lichii.py --release` (HHS_LLVM_MINGW, HHS_ANALYSIS; HHS_LICHII_LOAD pointed at an empty folder for a clean check) | whole ZIP **byte-identical** |
| HSML `hyrule_masquerade_v10_hsml_.zip` | `hsml/hm_hsml.c` + `lichii/hm_input.c`, `hsml-runtime/` (newer runtime revision with `hos_mem_region`/`hos_main_build_id`) | `hsml-runtime/runtime/build.ps1 -Config mods.json -Only masquerade` | DLL **byte-identical** |

Byte-identical results depend on the same toolchain versions; other compilers will build working but different binaries.
No gameplay test was run as part of this check.
