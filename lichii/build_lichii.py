"""Build Hyrule Masquerade (Lichii) test 0.20: the subsdk2 module and the main IPS, verified, packaged.

    py -3 build_lichii.py            # build, verify, write out/ and the test ZIP

Uses the Hyrule HUD Suite's own build library (hhs.core: keystone assembly, IPS32, NSO) and its registry, the decoded main
text of the user's game (.hud-analysis/text.bin, never packaged), and Codex's inventory of every installed mod's IPS
records (Hyrule Masquerade/research/conflict-map.json, read only). Refuses to write anything if a check fails:
  - each hook site's original instruction matches the game's code;
  - the stubs fit main's executable padding and touch no byte used by the suite, Lichii's built-ins or an installed mod;
  - no hook site is patched by anything else;
  - the module has no absolute relocations (it is loaded at a random address with nothing to fix it up) and no .data.
"""
import json
import os
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
WS = HERE.parent
# [PixelSage staging] inputs are configurable; see BUILDING.md (originally machine-specific paths)
SUITE = Path(os.environ.get("HHS_SUITE_ROOT") or (HERE / "hhs-buildlib"))          # Hyrule HUD Suite build library: hhs/ + registry/
ANALYSIS = Path(os.environ.get("HHS_ANALYSIS") or (WS.parent / ".hud-analysis"))    # your decoded game inputs (text.bin)
INVENTORY = Path(os.environ["HHS_CONFLICT_MAP"]) if os.environ.get("HHS_CONFLICT_MAP") else None   # optional inventory of other installed mods
LLVM = Path(os.environ.get("HHS_LLVM_MINGW") or "llvm-mingw") / "bin"                 # llvm-mingw root (clang, ld.lld, llvm-objcopy, llvm-nm)
sys.path.insert(0, str(Path(os.environ.get("HHS_PYDEPS") or (ANALYSIS / "deps"))))
sys.path.insert(0, str(SUITE))
from hhs import core  # noqa: E402

RELEASE = "--release" in sys.argv   # the published package: v1.0 naming, release README, no test traces
OUT = HERE / ("release" if RELEASE else "out")
MOD_FOLDER = "Hyrule Masquerade" if RELEASE else "Hyrule Masquerade TEST"
VERSION = "v1.0" if RELEASE else "test 0.20"
ZIP_NAME = "Hyrule Masquerade v1.0 (Lichii).zip" if RELEASE else "Hyrule Masquerade TEST 0.20 (Lichii).zip"
RELEASE_README = 'HYRULE MASQUERADE V1.0 (LICHII)\n===============================\n\nA mask quick select for The Legend of Zelda: Ocarina of Time (Switch 2 remake),\nHyrule HUD Suite by PixelSage.\n\nHold D-pad Up: the game\'s own Quick Select opens as a mask drawer, with every\nmask the Happy Mask Shop has unlocked for you, each with its own icon and name.\nThe cursor starts on the mask Link is wearing.\n  - Move with the stick, release D-pad Up: that mask goes on. If it is not the\n    mask in your mask slot, it is swapped into the slot first (the game keeps\n    one mask in the slot at a time; pick the borrowed one again to get it back).\n  - Release without moving the stick: nothing changes.\n  - B: close without changing anything.\n  - Y (Square on PlayStation, X on Xbox with Lichii\'s default mapping):\n    Mask On/Off - the drawer closes and the current mask comes off or goes back on.\nIn gameplay, D-pad Up no longer takes the mask off by itself; use Y in the\ndrawer. In menus and events D-pad Up keeps its normal role. L (Hyrule Armory\nSync) and R (items) are unchanged.\n\nUnlocks follow your Happy Mask Shop progress: Keaton once the shop lends it,\nSkull after paying for Keaton, Spooky after Skull, Bunny Hood after Spooky,\nand the Goron, Zora, Gerudo masks and the Mask of Truth after the Bunny Hood.\n\nKNOWN ISSUE\n  The button guide next to Y in the mask drawer still reads "Sort". It is the\n  Mask On/Off button; an Equip / Unequip label is planned for a later version.\n\nNOTE\n  Picking a mask you are not holding changes your saved mask slot, exactly as\n  if you had swapped it at the shop. Keep a save backup if you want to keep\n  the quest\'s borrowed mask untouched.\n\nINSTALL\n  Game update v131072, title 0400486024DEC000.\n  Main Build ID E0F3CCFAF50065AE4EA01EB5AEB13B1A45DA3348. Lichii build 177.\n  Uses subsdk2: disable other mods that use subsdk2 (including any Hyrule\n  Masquerade test or probe build). Add the "Hyrule Masquerade" folder to the\n  game\'s mods, enable it, then restart Lichii. Remove the folder to uninstall.\n  Lichii\'s log (eden_log.txt) shows lines starting with [masquerade].\n\nHyrule Masquerade v1.0 - Hyrule HUD Suite by PixelSage. Copyright (c) 2026 PixelSage.\nLicensed under Creative Commons Attribution-NonCommercial-NoDerivatives 4.0\nInternational (CC BY-NC-ND 4.0): https://creativecommons.org/licenses/by-nc-nd/4.0/\nResearch reference: ripDZL\'s Mask Menu Unlock (OOT-Remake-Mods) was studied to\nlearn which of the game\'s own routines add a mask to the inventory. No code,\ndata, sequence file or artwork from it is included or reproduced.\n'
SUBSDK = "subsdk2"
STUB_BASE, STUB_END = 0x3C46F60, 0x3C47000
SLOT = 0x4E9B120
# order = hm_stub_offsets in the C code: input, ui, container, entry, array, filter, assign, icon (pacibsp as .word 0xd503237f: keystone has no mnemonic for it)
HOOKS = [
    ("input", 0x36A358, "str w8, [x19, #0x114]"),
    ("ui", 0x338B4C0, "ldrb w8, [x0, #0x46d]"),
    ("container", 0xA6F730, "ldrb w8, [x0, #0x1c0]"),
    ("entry", 0xA6EF20, ".word 0xd503237f"),
    ("array", 0xA6F690, "cbnz w1, 0xa6f6a0"),
    ("filter", 0x596AF0, ".word 0xd503237f"),
    ("assign", 0x1211C00, ".word 0xd503237f"),
    ("icon", 0xA75EF0, ".word 0xd503237f"),
    ("sort", 0x20FD90, "cbz w2, 0x20fdfc"),   # (the list builder's sort-setting read, call 0xA6E174: its stub is SORT_STUB)
    ("count", 0x32FF014, "ldr w8, [x8, #0x498]"),   # (the Quick Select open check reads the list count: its stub is COUNT_STUB)
    ("guide", 0x208350, ".word 0xd503237f"),   # (the sort panes' setup, called from 0x33F9590: its stub is GUIDE_STUB)
    ("tiles", 0xA6E250, "add x0, x19, x24"),   # (the list builder's last step, its lock held: the mask tiles are added here)
    ("name", 0x33C8F50, ".word 0xd503237f"),   # (the item-name refresh: each tile's own name)
    ("select", 0x3774350, ".word 0xd503237f"),   # (the slide's set-selection: the open's starting tile)
    ("text", 0xA67D30, ".word 0xd503237f"),   # (apply text to a pane by name: the Y guide's Equip / Unequip)
]
# Padding stubs: (start, end of the 16 bytes used); each sits in udf words after a `b`/`ret`, before a `pacibsp`.
PAD_STUBS = {"count": (0x934C, 0x935C), "guide": (0xA9EC, 0xA9FC), "tiles": (0xC80C, 0xC81C), "name": (0xD5AC, 0xD5BC), "select": (0x181CC, 0x181DC), "text": (0x1DAAC, 0x1DABC)}
# The count stub: 16 bytes of the five udf padding words at 0x934C (after a `b`, before the function at 0x9360).
COUNT_STUB, COUNT_STUB_END = 0x934C, 0x935C
# The sort stub does not fit the 160 bytes above: it lives in five udf padding words between two game functions
# (after 0x36A208 `b 0x36a1d8`, before the function at 0x36A220), never executed by the game.
SORT_STUB, SORT_STUB_END = 0x36A20C, 0x36A220
LIVE_MODS = Path(os.environ.get("HHS_LICHII_LOAD") or os.path.expandvars(r"%APPDATA%\lichii\load\0400486024DEC000"))
ALLOWED_RELOCS = {"R_AARCH64_ADR_PREL_PG_HI21", "R_AARCH64_ADD_ABS_LO12_NC", "R_AARCH64_LDST8_ABS_LO12_NC",
                  "R_AARCH64_LDST16_ABS_LO12_NC", "R_AARCH64_LDST32_ABS_LO12_NC", "R_AARCH64_LDST64_ABS_LO12_NC",
                  "R_AARCH64_LDST128_ABS_LO12_NC", "R_AARCH64_CALL26", "R_AARCH64_JUMP26", "R_AARCH64_CONDBR19",
                  "R_AARCH64_ADR_PREL_LO21", "R_AARCH64_TSTBR14", "R_AARCH64_LD_PREL_LO19", "R_AARCH64_PREL32"}


def fail(msg):
    raise SystemExit(f"BUILD REFUSED: {msg}")


def asm(src, at):
    return core.assemble(src, at)


def run(*args):
    r = subprocess.run([str(a) for a in args], capture_output=True, text=True)
    if r.returncode:
        fail(f"{Path(str(args[0])).name} failed:\n{r.stdout}{r.stderr}")
    return r.stdout


def occupied_ranges(registry):
    """[(start, end, who)] of every byte of main something else may own."""
    out = []
    for key, mod in registry["mods"].items():
        for b in mod.get("bridges", {}).values():
            out.append((core.h(b["start"]), core.h(b["end"]), f"suite {key} bridge"))
        for k in mod.get("hooks", []):
            out.append((core.h(k["address"]), core.h(k["address"]) + 4, f"suite {key} hook {k['id']}"))
    for r in registry.get("reserved", []):
        out.append((core.h(r["start"]), core.h(r["end"]), f"reserved: {r['for'][:40]}"))
    for build, v in registry["third_party"]["lichii_builtins"]["builds"].items():
        for kind in ("text", "padding"):
            for s, e, what in v.get(kind, []):
                out.append((core.h(s), core.h(e), f"Lichii {build} built-in {what}"))
    for ips in sorted(LIVE_MODS.glob("*/exefs/*.ips")) if LIVE_MODS.is_dir() else []:   # (read only: every installed patch, as it is now)
        if ips.parent.parent.name in ("Hyrule Masquerade", "Hyrule Masquerade TEST"):   # (this mod's own release / test folder)
            continue
        for off, data in core.parse_ips32(ips.read_bytes()):
            out.append((off, off + len(data), f"installed now: {ips.parent.parent.name}"))
    inv = json.loads(INVENTORY.read_text(encoding="utf-8")) if INVENTORY else {"exefs": {"mods": []}}
    for m in inv["exefs"]["mods"]:
        if m["name"].startswith("Mask Menu Unlock"):
            continue   # (the research reference; never installed together with Masquerade)
        for i in m.get("ips") or []:
            for rec in i.get("records", []):
                out.append((int(rec["start"], 16), int(rec["end_exclusive"], 16), f"installed: {m['name']}"))
    return out


def main():
    registry = core.load_registry()
    text = core.verify_text((ANALYSIS / "text.bin").read_bytes(), registry)
    game = registry["game"]
    pad_s, pad_e = core.h(game["executable_padding"]["start"]), core.h(game["executable_padding"]["end"])
    if not (pad_s <= STUB_BASE and STUB_END <= pad_e):
        fail("stubs outside main's executable padding")

    # 1. the original instructions are the game's
    for name, site, original in HOOKS:
        want = asm(original, site)
        if text[site:site + 4] != want:
            fail(f"{name}: main+{site:#x} is {text[site:site + 4].hex()}, expected {want.hex()} ({original})")

    # 2. stubs: the shared entry, then one per hook
    common = (f"adrp x16, {SLOT & ~0xFFF:#x}\nadd x16, x16, #{SLOT & 0xFFF:#x}\nldar x16, [x16]\n"
              "cbz x16, native\nbr x16\nnative:\nadd x17, x17, #8\nbr x17\n")
    blob = bytearray(asm(common, STUB_BASE))
    stubs, words = [], []
    sort_blob = b""
    pad_blobs = []
    if text[SORT_STUB:SORT_STUB_END] != bytes(SORT_STUB_END - SORT_STUB):
        fail(f"main+{SORT_STUB:#x}..{SORT_STUB_END:#x} is not the udf padding expected for the sort stub")
    for name, site, original in HOOKS:
        if name in PAD_STUBS:
            ps, pe = PAD_STUBS[name]
            if text[ps:pe + 4] != bytes(pe + 4 - ps) or text[pe + 4:pe + 8] != bytes.fromhex("7f2303d5"):
                fail(f"main+{ps:#x} is not the udf padding expected for the {name} stub")
            pb = asm(f"self:\nadr x17, self\nb {STUB_BASE:#x}\n{original}\nb {site + 4:#x}\n", ps)
            if len(pb) != pe - ps:
                fail(f"{name} stub is {len(pb)} bytes")
            pad_blobs.append((ps, bytes(pb)))
            stubs.append(ps)
            words.append(asm(f"b {ps:#x}", site))
            continue
        if name == "sort":   # (cbz is out of range from the padding: the same test, then long branches)
            sort_blob = asm(f"self:\nadr x17, self\nb {STUB_BASE:#x}\ncbz w2, sortnative\nb {site + 4:#x}\nsortnative:\nb {0x20FDFC:#x}\n", SORT_STUB)
            if len(sort_blob) != SORT_STUB_END - SORT_STUB:
                fail(f"sort stub is {len(sort_blob)} bytes")
            stubs.append(SORT_STUB)
            words.append(asm(f"b {SORT_STUB:#x}", site))
            continue
        at = STUB_BASE + len(blob)
        if name == "array":   # (cbnz is out of range from the padding: the same test, then long branches)
            replay = f"cbz w1, fallthrough\nb {0xA6F6A0:#x}\nfallthrough:\nb {site + 4:#x}\n"
        else:
            replay = f"{original}\nb {site + 4:#x}\n"
        code = asm(f"self:\nadr x17, self\nb {STUB_BASE:#x}\n" + replay, at)
        blob += code
        stubs.append(at)
        words.append(asm(f"b {at:#x}", site))
    if STUB_BASE + len(blob) > STUB_END:
        fail(f"stubs need {len(blob)} bytes; {STUB_END - STUB_BASE} are free")

    # 3. no byte of ours is anyone else's
    ours = [(STUB_BASE, STUB_BASE + len(blob), "stubs"), (SORT_STUB, SORT_STUB_END, "sort stub")] + [(a, e, f"{n} stub") for n, (a, e) in PAD_STUBS.items()] + [(s, s + 4, f"hook {n}") for n, s, _ in HOOKS]
    for s, e, what in ours:
        for os_, oe, who in occupied_ranges(registry):
            if s < oe and os_ < e:
                fail(f"{what} [{s:#x},{e:#x}) overlaps {who} [{os_:#x},{oe:#x})")

    # 4. the module (C + glue), no absolute relocations, no .data
    OUT.mkdir(exist_ok=True)
    (HERE / "gen_layout.h").write_text(
        "/* generated by build_lichii.py: do not edit */\n"
        f"#define HM_SLOT {SLOT:#x}ULL\n#define HM_MAIN_MOD0 {core.h(game['mod0_offset']):#x}u\n"
        f"#define HM_MAIN_TEXT_SPAN {core.h(game['segments']['rodata']['start']):#x}ULL\n"
        "#define HM_STUB_OFFSETS {" + ", ".join(f"{s:#x}" for s in stubs) + "}\n"
        "#define HM_HOOK_SITES {" + ", ".join(f"{s:#x}" for _, s, _ in HOOKS) + "}\n"
        "#define HM_HOOK_WORDS {" + ", ".join(f"{struct.unpack('<I', w)[0]:#x}u" for w in words) + "}\n", encoding="ascii")
    base = ["--target=aarch64-none-elf", "-ffreestanding", "-fno-builtin", "-fno-pic", "-fno-jump-tables",
            "-fno-stack-protector", "-fno-asynchronous-unwind-tables", "-fno-unwind-tables", "-mcmodel=small", "-O2",
            "-Wall", "-Werror=implicit-function-declaration", f"-DHM_DIAG={0 if RELEASE else 1}", f'-DHM_VERSION_STR="{VERSION}"']
    objs = []
    for src, extra in (("hm_input.c", ["-mgeneral-regs-only"]), ("hm_init.c", ["-mgeneral-regs-only"]), ("hm_module.c", []), ("glue.s", [])):
        o = OUT / (src + ".o")
        run(LLVM / "clang.exe", *base, *extra, "-c", HERE / src, "-o", o)
        objs.append(o)
    for o in objs:
        for line in run(LLVM / "llvm-readelf.exe", "-r", o).splitlines():
            parts = line.split()
            if len(parts) >= 3 and parts[2].startswith("R_AARCH64_") and parts[2] not in ALLOWED_RELOCS:
                fail(f"{o.name}: relocation {parts[2]} (absolute addresses do not survive loading)")
    ld = OUT / "module.ld"
    ld.write_text("ENTRY(hm_head)\nSECTIONS {\n  . = 0;\n  .text : { KEEP(*(.text.head)) *(.text .text.*) }\n"
                  "  . = ALIGN(0x1000);\n  __ro = .;\n  . = . + 0x100;\n  .rodata : { *(.rodata .rodata.*) }\n"
                  "  .data : { *(.data .data.*) }\n  . = ALIGN(0x1000);\n  __da = .;\n  . = . + 0x200;\n"
                  # (the loader's own ModuleObject - its module list links and init pointer - lives at the start of
                  # the module's BSS, data+0x200; keep 0x200 bytes of it for the loader and our variables after it)
                  "  __module_object = .;\n  . = . + 0x200;\n"
                  "  .bss : { *(.bss .bss.* COMMON) }\n  __end = .;\n"
                  "  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }\n}\n", encoding="ascii")
    elf = OUT / "module.elf"
    run(LLVM / "ld.lld.exe", "-T", ld, "-static", "-nostdlib", "--no-dynamic-linker", "-o", elf, *objs)
    syms = {}
    for line in run(LLVM / "llvm-nm.exe", elf).splitlines():
        p = line.split()
        if len(p) == 3:
            syms[p[2]] = int(p[0], 16)
    secs = {}
    for name in (".text", ".rodata", ".data", ".bss"):
        dump = OUT / f"sec{name}.bin"
        r = subprocess.run([str(LLVM / "llvm-objcopy.exe"), "--dump-section", f"{name}={dump}", str(elf), str(OUT / "tmp.elf")], capture_output=True, text=True)
        secs[name] = dump.read_bytes() if r.returncode == 0 and dump.exists() else b""
    if secs[".data"]:
        fail(f".data is {len(secs['.data'])} bytes: module globals must be zero-initialised (.bss)")
    ro, da, end = syms["__ro"], syms["__da"], syms["__end"]
    text_bytes = secs[".text"]
    if len(text_bytes) > ro or text_bytes[4:8] != struct.pack("<I", 0x1000):
        fail("module text layout")
    if syms.get("__module_object") != da + 0x200:
        fail("module object area misplaced")
    bss_vars = [a for n, a in syms.items() if not n.startswith("__") and da <= a < end]
    if any(a < da + 0x400 for a in bss_vars):
        fail("a module variable overlaps the loader's ModuleObject area (data+0x200..0x400)")
    bss_size = (end - (da + 0x200) + 0xFF) & ~0xFF or 0x100
    module = core.nso_module(text_bytes, "HyruleMasquerade", rodata_tail=secs[".rodata"], data_address=da,
                             bss_size=bss_size, text_pages=ro // 0x1000)
    if "hm_dispatch" not in syms or "hm_init" not in syms:
        fail("module symbols missing")

    # 5. IPS: hook words and the stub block, nothing else
    ips = core.ips32([(s, w) for (_, s, _), w in zip(HOOKS, words)] + [(STUB_BASE, bytes(blob)), (SORT_STUB, bytes(sort_blob))] + pad_blobs)
    readme = (
        "Hyrule Masquerade - TEST 0.20 (Lichii)\r\n=====================================\r\n\r\n"
        "A test build. In gameplay, D-pad Up no longer puts the mask on or takes it off by itself.\r\n"
        "Hold D-pad Up: the game's own Quick Select opens with the masks Link owns. Aim with the stick, release D-pad Up\r\n"
        "to put that mask on (releasing without aiming changes nothing). B: cancel. Y (Square on PlayStation, X on Xbox\r\n"
        "with Lichii's default mapping): Mask On/Off - the selector closes and the current mask goes on or comes off.\r\n"
        "L (Hyrule Armory Sync) and R are unchanged.\r\n\r\n"
        "Install: 'Hyrule Masquerade - Read-Only Input Probe' must stay disabled (same slot). Replace the earlier\r\n"
        "'Hyrule Masquerade TEST' folder with this one (The Legend of Zelda: Ocarina of Time, build E0F3CCFA).\r\n"
        "Not yet in this test: the 3x3 layout.\r\n"
        "The log (eden_log.txt) shows lines starting with [masquerade].\r\n")
    if RELEASE:
        readme = RELEASE_README.replace("\n", "\r\n")
    files = {f"exefs/{SUBSDK}": module, f"exefs/{game['build_id']}.ips": ips, "README.txt": readme.encode("ascii")}
    zpath = core.write_package(OUT / ZIP_NAME, registry, MOD_FOLDER, files)
    (OUT / "build-report.json").write_text(json.dumps({
        "zip": zpath.name, "zip_sha256": core.sha256(zpath.read_bytes()).hexdigest(),
        "module_bytes": len(module), "text_pages": ro // 0x1000, "rodata": len(secs[".rodata"]), "bss": bss_size,
        "stubs": {n: f"{a:#x}" for (n, _, _), a in zip(HOOKS, stubs)}, "stub_block": [f"{STUB_BASE:#x}", f"{STUB_BASE + len(blob):#x}"],
        "slot": f"{SLOT:#x}", "hook_words": {n: w.hex() for (n, _, _), w in zip(HOOKS, words)},
    }, indent=1), encoding="utf-8")
    print(f"{zpath.name}: module {len(module)} bytes ({ro // 0x1000} text page(s)), stubs {len(blob)}/{STUB_END - STUB_BASE} bytes, "
          f"{len(HOOKS)} hooks verified against the game and the installed mods")


if __name__ == "__main__":
    main()
