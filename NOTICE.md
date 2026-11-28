# NOTICE — Hyrule Masquerade

Copyright (c) 2026 PixelSage. This repository contains files under different licenses. **Mandatory terms are the licenses below;
the credit request in CONTRIBUTING.md is a friendly request, not a license condition.**

## License map
| Files | License |
|---|---|
| Everything not listed below (Lichii edition, mod gameplay code, build tools, runtime adapter, docs) | MIT — `LICENSE` |
| `hsml-runtime/src/core/longshot/host/hhs_core.c` | **GPL-3.0-or-later** — `LICENSE-GPL-3.0.txt`. Contains `gamedata_entry()`, adapted from Longshot's `host/oot_state_tap.c` (Longshot, GPL-3.0-or-later, https://git.magicbean.dev/MagicBeanDev/Longshot) |
| `hsml-runtime/runtime/include/hos.h` | **GPL-3.0-or-later** — re-declares the host API of Longshot/Hookshot (`host/hos.h`, GPL-3.0-or-later) and the guest-context layout of a64-kit `rt/a64.h` (GPL-2.0-or-later) for binary compatibility |
| `hsml-runtime/src/core/hhs-core-longshot-aa95d35.patch` | **GPL-3.0-or-later** — historical diff containing Longshot source context; not covered by MIT |
| `hsml-runtime/runtime/third_party/hsml/` | MIT — HSML API header, Copyright (c) 2026 ClaudioSchmidt (Clausioporosis); see `LICENSE` beside it |
| `hsml-runtime/runtime/third_party/zstd/` | BSD-3-Clause (or GPL-2.0) — Copyright (c) Meta Platforms, Inc. and affiliates; see `LICENSE` beside it |

## Built binaries
- **Lichii edition** (`exefs/*.ips`, `exefs/subsdkN`, RomFS): built only from MIT files → MIT.
- **HSML edition DLLs** compile in `hhs_core.c` and `hos.h` → the DLLs are distributed under **GPL-3.0-or-later**; this repository is
  their complete corresponding source (it rebuilds the published DLLs byte-for-byte; see `docs/SOURCE_STATUS.md`).
- MIT-licensed files may be reused on their own under MIT, including in non-GPL projects, as long as they are not combined with the
  GPL files above.

## Historical notices kept as records (they do not change the licenses above)
- `vendor/codex-2026-11-22/NOTICES.txt` — the development-snapshot notice (written before a license was chosen). `vendor/` is
  PixelSage work and is covered by this repository's MIT license; the ripDZL acknowledgment in it stays (study only, nothing copied).
- `lichii/build_lichii.py` embeds the README text of the published v1.0 package (with its CC BY-NC-ND 4.0 line) so that `--release`
  reproduces the published ZIP byte-for-byte. The repository license governs the source.
- `packages/published/`, `packages/*.json`, `STATUS.md` — published package metadata, templates and the development log as records.

## Game data
No game files are included. Builds read the user's own dump. Do not redistribute decoded game data.

## Trademarks
The Legend of Zelda and Ocarina of Time are trademarks of Nintendo. This is an unofficial fan project, not affiliated with or endorsed by Nintendo.
