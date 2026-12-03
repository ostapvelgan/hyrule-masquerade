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

## HSML edition (Linux)
Requirements: PowerShell 7 (the build script is `pwsh`, not Windows PowerShell), gcc with libc headers, Python 3.10+ (`python3`),
binutils (`objdump`), and the ICU library PowerShell needs (`libicu`). Debian/Ubuntu (Ubuntu 22.04 shown): `sudo apt install gcc libc6-dev python3 binutils libicu70 curl`
(the ICU package name carries the release number, e.g. `libicu74` on Ubuntu 24.04); Fedora: `sudo dnf install gcc glibc-devel python3 binutils libicu curl`.
Installing PowerShell 7 itself needs no root (only the `apt`/`dnf` packages above do): this fetches Microsoft's prebuilt 7.7.0 tarball into your home folder and checks its SHA-256
(the same file and checksum CI uses; distro packages of PowerShell 7 work too, see Microsoft's install guide for `powershell`).
```
curl -fsSL -o /tmp/pwsh.tar.gz https://github.com/PowerShell/PowerShell/releases/download/v7.7.0/powershell-7.7.0-linux-x64.tar.gz
echo "c89d9c682d2c403dfe726f3df948e359675235a5bd6fab535776de69729ca0cb  /tmp/pwsh.tar.gz" | sha256sum -c -
mkdir -p ~/pwsh && tar -xzf /tmp/pwsh.tar.gz -C ~/pwsh && chmod +x ~/pwsh/pwsh
~/pwsh/pwsh -NoProfile -File hsml-runtime/runtime/build.ps1 -Config mods.json -OutRoot build -Release
```
Run the last line from the repository root. The `.so` lands in `build/out/masquerade/standard/HyruleMasquerade.so`. Without `-Target` the
script builds for the host, so on Linux it builds the `.so` with gcc (the Windows-only development probe is skipped).
`-Release` makes a `.so` that needs a glibc newer than 2.35 fail the build (without it, a warning), so the file loads on
current distributions. Build on Ubuntu 22.04 or another system with glibc 2.35 or older if you want a binary you can share.
`~/pwsh/pwsh -NoProfile -File hsml-runtime/runtime/tests/run_load_test.ps1` then loads the `.so` against a stand-in host and checks its hooks.

The runtime shares a small block of memory between the suite's mods through `/dev/shm/HyruleHUDSuite-runtime-<pid>`. At start
it removes such segments only when their process no longer exists, checked with `kill(pid, 0)`. A game run inside a container
that shares `/dev/shm` with the host, under a different pid namespace, could therefore see a live segment as stale. That setup
isn't expected.

To build the Windows DLL from Linux, add `-Target windows` and point `-LlvmMingw` (or `HHS_LLVM_MINGW`) at a Linux llvm-mingw
(the ucrt x86_64 build for your host, from https://github.com/mstorsjo/llvm-mingw/releases; it contains
`bin/x86_64-w64-mingw32-clang`):
```
~/pwsh/pwsh -NoProfile -File hsml-runtime/runtime/build.ps1 -Config mods.json -OutRoot build -Target windows -LlvmMingw <llvm-mingw folder>
```
`hsml-runtime/runtime/tools/make-package.ps1 -Template masquerade -Config mods.json -OutRoot build` then packs every binary present
(DLL, `.so`, or both) into the package ZIP in `dist/`. CI (`.github/workflows/build.yml`) does all of this on every push and publishes
the ZIPs on a tag.

## Reproducing the published files
Set `HHS_LICHII_LOAD` to an empty folder for a build that does not depend on what is installed in your own Lichii.
See `docs/SOURCE_STATUS.md`.
