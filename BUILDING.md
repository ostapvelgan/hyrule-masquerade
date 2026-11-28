# Building Hyrule Masquerade
Run `python tools/check_env.py` first. No game data is included; builds read your own dump.

## Configuration
| Variable | Used by | Meaning |
|---|---|---|
| `HHS_ANALYSIS` | Lichii build/tests | Folder with your decoded `text.bin` (main .text) and `PaNumDisplay_00.buil`. Default: `../.hud-analysis` next to the builder |
| `HHS_PYDEPS` | Lichii build/tests | Optional extra Python path holding `keystone`, `unicorn`. Default: `$HHS_ANALYSIS/deps`; or just `pip install -r lichii/requirements.txt` |
| `HHS_LLVM_MINGW` | HSML build | llvm-mingw root (contains `bin\x86_64-w64-mingw32-clang.exe`). Default: newest under `%LOCALAPPDATA%\LongshotLauncher\toolchains` |
| `HHS_PYTHON` | HSML build | Python for the site generator. Default: `py -3` |
| `HHS_PORT_EXES`, `HHS_MANAGER_APP` | `verify_port_symbols.ps1` only | Port exes to check, and the archived Manager PE reader it needs |
| `HHS_SUITE_ROOT` | Masquerade Lichii build | A Hyrule HUD Suite Lichii build library (`hhs/` + `registry/`). Default: `lichii/hhs-buildlib` in this repo |
| `HHS_LICHII_LOAD` | Masquerade Lichii build | Your Lichii load folder, read-only conflict check. Default: `%APPDATA%\lichii\load\0400486024DEC000` |
| `HHS_CONFLICT_MAP` | Masquerade Lichii build | Optional JSON inventory of other installed mods' IPS records |

## Lichii edition
Python 3.10+, `pip install -r lichii/requirements.txt`, llvm-mingw (clang + ld.lld for AArch64 ELF), `HHS_ANALYSIS/text.bin`.
```
set HHS_LLVM_MINGW=<llvm-mingw root>
set HHS_ANALYSIS=<folder with text.bin>
python lichii/build_lichii.py --release     # writes lichii/release/Hyrule Masquerade v1.0 (Lichii).zip
python lichii/test_module.py "lichii/release/Hyrule Masquerade v1.0 (Lichii).zip"
```
The builder refuses to write anything if a hook's original instruction differs, a stub would overlap the suite's registry,
Lichii's built-ins or a mod in your Lichii load folder, or the module has absolute relocations.

## HSML edition (Windows)
```
powershell -ExecutionPolicy Bypass -File hsml-runtime\runtime\build.ps1 -Config mods.json -OutRoot build -Only masquerade
```
(`mods.json` `cfg:` paths are relative to it; `src:` resolves to `hsml-runtime/src`.)

## Reproducing the published files
Set `HHS_LICHII_LOAD` to an empty folder for a build that does not depend on what is installed in your own Lichii.
See `docs/SOURCE_STATUS.md`.
