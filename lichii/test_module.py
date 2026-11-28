"""Unicorn test of the built Masquerade module and IPS (the exact bytes in the test ZIP).

Loads a fake main (zeros, main's MOD0 offset at +4, the IPS applied) and the module at unrelated addresses, emulates
svc QueryMemory / OutputDebugString, and checks:
  1. start: main found, hook words checked, the dispatcher published in the slot, the ready line logged;
  2. without the module (slot 0) a hooked site behaves exactly like the original instruction;
  3. through the module: the input site stores the held word (Up held back on a press), the UI site and the list-build
     container continue the native code with every register intact.
"""
import struct
import sys
from pathlib import Path
from zipfile import ZipFile

import os  # [PixelSage staging] configurable paths, see BUILDING.md
_HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(Path(os.environ.get("HHS_PYDEPS") or (Path(os.environ.get("HHS_ANALYSIS") or (_HERE.parent.parent / ".hud-analysis")) / "deps"))))
sys.path.insert(0, str(Path(os.environ.get("HHS_SUITE_ROOT") or (_HERE / "hhs-buildlib"))))
from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UC_HOOK_INTR, UC_HOOK_CODE, UcError  # noqa: E402
from unicorn.arm64_const import *  # noqa: E402,F401
from hhs import core  # noqa: E402

HERE = Path(__file__).resolve().parent
ZPATH = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE / "out" / "Hyrule Masquerade TEST 0.20 (Lichii).zip"
Z = ZipFile(ZPATH)
NSO = Z.read([n for n in Z.namelist() if n.endswith("subsdk2")][0])
IPS = core.parse_ips32(Z.read([n for n in Z.namelist() if n.endswith(".ips")][0]))
MAIN, MOD, STACK, SENT = 0x0800000000, 0x0912340000, 0x0A00000000, 0x0B00000000
MAIN_SIZE = 0x4EA0000
SLOT, MOD0 = 0x4E9B120, 0x3C4705C
SITES = {"input": 0x36A358, "ui": 0x338B4C0, "container": 0xA6F730}
RESUME = {"input": 0x36A35C, "ui": 0x338B4C4, "container": 0xA6F734}
BRK = struct.pack("<I", 0xD4200020)   # brk #1
fails = []
_text0 = NSO[struct.unpack_from("<I", NSO, 0x10)[0]:]
_mod0 = struct.unpack_from("<I", _text0, 4)[0]
_ro_off, _ro_addr = struct.unpack_from("<2I", NSO, 0x20)
MODULE_OBJECT = _mod0 + struct.unpack_from("<i", NSO, _ro_off + (_mod0 - _ro_addr) + 0x18)[0]
SENTINEL = bytes((0xA5 ^ i) & 0xFF for i in range(0x200))


def check(ok, what):
    print(("PASS: " if ok else "FAIL: ") + what)
    if not ok:
        fails.append(what)


def segments(nso):
    out = []
    for i in range(3):
        off, addr, size = struct.unpack_from("<3I", nso, 0x10 + i * 16)
        out.append((addr, nso[off:off + size]))
    bss = struct.unpack_from("<I", nso, 0x10 + 2 * 16 + 12)[0]
    return out, bss


def machine():
    uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
    uc.mem_map(MAIN, MAIN_SIZE)
    uc.mem_write(MAIN + 4, struct.pack("<I", MOD0))
    for off, data in IPS:
        uc.mem_write(MAIN + off, data)
    for k, a in RESUME.items():
        uc.mem_write(MAIN + a, BRK)
    segs, bss = segments(NSO)
    top = max(a + len(d) for a, d in segs) + bss
    uc.mem_map(MOD, (top + 0xFFFF) & ~0xFFFF)
    for a, d in segs:
        uc.mem_write(MOD + a, d)
    uc.mem_write(MOD + MODULE_OBJECT, SENTINEL)   # (the loader's ModuleObject: ours must never touch it)
    uc.mem_map(STACK, 0x100000)
    uc.mem_map(SENT, 0x1000)
    uc.mem_write(SENT, BRK)
    uc.reg_write(UC_ARM64_REG_CPACR_EL1, 0x300000)   # (FP/SIMD on)
    regions = [(MAIN, 0x3C47000, 5), (MAIN + 0x3C47000, MAIN_SIZE - 0x3C47000, 3),
               (MOD, (top + 0xFFFF) & ~0xFFFF, 5), (STACK, 0x100000, 3), (SENT, 0x1000, 5)]
    logs = []

    def intr(uc, intno, _):
        pc = uc.reg_read(UC_ARM64_REG_PC)
        imm = (struct.unpack("<I", uc.mem_read(pc - 4, 4))[0] >> 5) & 0xFFFF
        if imm == 6:   # QueryMemory(info, _, addr)
            info, addr = uc.reg_read(UC_ARM64_REG_X0), uc.reg_read(UC_ARM64_REG_X2)
            start, size, perm = 0, 0, 0
            for s, n, p in regions:
                if s <= addr < s + n:
                    start, size, perm = s, n, p
                    break
            else:   # a free gap: from the end of the region below to the next region
                below = max([s + n for s, n, _ in regions if s + n <= addr] or [0])
                above = min([s for s, _, _ in regions if s > addr] or [1 << 48])
                start, size = below, above - below
            uc.mem_write(info, struct.pack("<QQIIIIII", start, size, 0, 0, perm, 0, 0, 0))
            uc.reg_write(UC_ARM64_REG_X0, 0)
        elif imm == 0x27:
            logs.append(bytes(uc.mem_read(uc.reg_read(UC_ARM64_REG_X0), uc.reg_read(UC_ARM64_REG_X1))).decode("ascii", "replace"))
            uc.reg_write(UC_ARM64_REG_X0, 0)
    uc.hook_add(UC_HOOK_INTR, intr)
    return uc, logs


def run(uc, pc, stop_hint=""):
    try:
        uc.emu_start(pc, 0, count=2_000_000)
    except UcError as e:
        return f"{e} at {uc.reg_read(UC_ARM64_REG_PC):#x}"
    return ""


def call_init(uc):
    uc.reg_write(UC_ARM64_REG_SP, STACK + 0xF0000)
    uc.reg_write(UC_ARM64_REG_LR, SENT)
    return run(uc, MOD + 0x20)


def set_regs(uc, base):
    vals = {}
    for i in range(31):
        if i in (16, 17):
            continue
        v = base + i * 0x1111
        uc.reg_write(getattr(sys.modules["unicorn.arm64_const"], f"UC_ARM64_REG_X{i}"), v)
        vals[i] = v
    return vals


def regs(uc):
    return {i: uc.reg_read(getattr(sys.modules["unicorn.arm64_const"], f"UC_ARM64_REG_X{i}")) for i in range(31) if i not in (16, 17)}


# 1. start
uc, logs = machine()
err = call_init(uc)
slot = struct.unpack("<Q", uc.mem_read(MAIN + SLOT, 8))[0]
check(not err or "brk" in err.lower() or uc.reg_read(UC_ARM64_REG_PC) == SENT, f"start: hm_init returned ({err or 'ok'})")
check(MOD < slot < MOD + 0x10000, f"start: dispatcher published in the slot ({slot:#x})")
check(any(f"ready (main {MAIN:016x})" in l for l in logs), "start: ready line names main's base: " + (logs[-1] if logs else "-"))
check(bytes(uc.mem_read(MOD + MODULE_OBJECT, 0x200)) == SENTINEL, f"start: the loader's ModuleObject (module+{MODULE_OBJECT:#x}) is untouched")

# 2. no module: the slot is 0 -> the site behaves like the original instruction
uc2, _ = machine()
uc2.reg_write(UC_ARM64_REG_SP, STACK + 0xF0000)
x19 = STACK + 0x1000
uc2.reg_write(UC_ARM64_REG_X19, x19)
uc2.reg_write(UC_ARM64_REG_X8, 0x10000)
run(uc2, MAIN + SITES["input"])
stored = struct.unpack("<I", uc2.mem_read(x19 + 0x114, 4))[0]
check(uc2.reg_read(UC_ARM64_REG_PC) == MAIN + RESUME["input"] and stored == 0x10000, "no module: input site stores the held word unchanged and resumes")

# 3. through the module (after start). The gate is closed (no game here): an Up press must pass untouched first;
# then the test opens the gate in the module's own memory and expects Up held back on the press.
import subprocess
nm = subprocess.run([str(Path(os.environ.get("HHS_LLVM_MINGW") or "llvm-mingw") / "bin" / "llvm-nm.exe"),
                     str(ZPATH.parent / "module.elf")], capture_output=True, text=True).stdout
SYM = {p[2]: int(p[0], 16) for p in (l.split() for l in nm.splitlines()) if len(p) == 3}
for name in ("input", "input-release", "input-gate-open", "ui", "container"):
    if name == "input-gate-open":
        uc.mem_write(MOD + SYM["gate_open"], struct.pack("<I", 1))
    uc.reg_write(UC_ARM64_REG_SP, STACK + 0xF0000)
    before = set_regs(uc, 0x2000_0000)
    if name.startswith("input"):
        uc.reg_write(UC_ARM64_REG_X19, x19); before[19] = x19
        held = 0 if name == "input-release" else 0x10001   # Up + A pressed (release: nothing held)
        uc.reg_write(UC_ARM64_REG_X8, held); before[8] = held
    if name in ("container", "ui"):
        uc.reg_write(UC_ARM64_REG_X0, x19); before[0] = x19
    qregs = {i: (0x1111_0000_0000_0000_0000_0000_0000_0000 * (i % 7 + 1)) + i for i in range(32)}
    for i, v in qregs.items():
        uc.reg_write(getattr(sys.modules["unicorn.arm64_const"], f"UC_ARM64_REG_Q{i}"), v)
    sp0 = uc.reg_read(UC_ARM64_REG_SP)
    site = "input" if name.startswith("input") else name
    err = run(uc, MAIN + SITES[site])
    after = regs(uc)
    at = uc.reg_read(UC_ARM64_REG_PC)
    check(at == MAIN + RESUME[site], f"{name}: continued at the native resume point ({at:#x}; {err or 'ok'})")
    check(uc.reg_read(UC_ARM64_REG_SP) == sp0, f"{name}: stack pointer restored")
    if name.startswith("input"):
        stored = struct.unpack("<I", uc.mem_read(x19 + 0x114, 4))[0]
        if name == "input-release": check(stored == 0, f"input: release between presses (stored {stored:#x})")
        elif name == "input": check(stored == 0x10001, f"input, gate closed (no game): Up passes untouched (stored {stored:#x})")
        else: check(stored == 0x1, f"input, gate open: an Up press is held back, A kept (stored {stored:#x})")
        changed = [i for i in before if after[i] != before[i] and i != 8]
    elif name == "container":
        changed = [i for i in before if after[i] != before[i] and i != 8]   # (the replayed ldrb writes w8)
    else:
        changed = [i for i in before if after[i] != before[i] and i != 8]
    check(not changed, f"{name}: every other register preserved {changed or ''}")
    qchanged = [i for i, v in qregs.items() if uc.reg_read(getattr(sys.modules["unicorn.arm64_const"], f"UC_ARM64_REG_Q{i}")) != v]
    check(not qchanged, f"{name}: vector registers q0-q31 preserved {qchanged or ''}")

# 4. the sort-setting read (main+0x20FD90, stub in the udf padding at 0x36A20C): native both ways, without and with the module
for vm, label in ((uc2, "no module"), (uc, "module, not mask mode")):
    vm.mem_write(MAIN + 0x20FD94, BRK); vm.mem_write(MAIN + 0x20FDFC, BRK)
    for w2, want in ((0, 0x20FDFC), (1, 0x20FD94)):
        vm.reg_write(UC_ARM64_REG_SP, STACK + 0xF0000)
        vm.reg_write(UC_ARM64_REG_X2, w2)
        vm.reg_write(UC_ARM64_REG_X30, MAIN + 0xA6E178)
        err = run(vm, MAIN + 0x20FD90)
        at = vm.reg_read(UC_ARM64_REG_PC)
        check(at == MAIN + want, f"sort ({label}), w2={w2}: native path at {at:#x} (want main+{want:#x}; {err or 'ok'})")
uc.mem_write(MOD + SYM["mask_mode"], struct.pack("<I", 1)); uc.mem_write(MAIN + 0xA6E178, BRK)
uc.reg_write(UC_ARM64_REG_SP, STACK + 0xF0000); uc.reg_write(UC_ARM64_REG_X2, 1); uc.reg_write(UC_ARM64_REG_X0, 0x1234)
uc.reg_write(UC_ARM64_REG_X30, MAIN + 0xA6E178)
err = run(uc, MAIN + 0x20FD90)
check(uc.reg_read(UC_ARM64_REG_PC) == MAIN + 0xA6E178 and uc.reg_read(UC_ARM64_REG_X0) == 0,
      f"sort (mask mode, the builder's call): returns 0 to the builder (pc {uc.reg_read(UC_ARM64_REG_PC):#x}, x0 {uc.reg_read(UC_ARM64_REG_X0):#x})")
uc.mem_write(MOD + SYM["mask_mode"], struct.pack("<I", 0))
# 5. the Quick Select open check's count read (main+0x32FF014, stub in the udf padding at 0x934C)
builder = STACK + 0x8000
for vm, label, mm in ((uc2, "no module", 0), (uc, "module, not mask mode", 0), (uc, "module, mask mode", 1)):
    vm.mem_write(MAIN + 0x32FF018, BRK)
    if vm is uc: vm.mem_write(MOD + SYM["mask_mode"], struct.pack("<I", mm))
    for n in (0, 1, 3):
        vm.mem_write(builder + 0x498, struct.pack("<I", n))
        vm.reg_write(UC_ARM64_REG_SP, STACK + 0xF0000); vm.reg_write(UC_ARM64_REG_X8, builder)
        try:
            vm.emu_start(MAIN + 0x32FF014, MAIN + 0x32FF018, count=200_000); err = ''
        except UcError as e:
            err = str(e)
        w8 = vm.reg_read(UC_ARM64_REG_X8)
        want = 2 if (mm and n == 1) else n
        check(vm.reg_read(UC_ARM64_REG_PC) == MAIN + 0x32FF018 and w8 == want, f"count ({label}), list of {n}: the check sees {w8} (want {want}; {err or 'ok'})")
uc.mem_write(MOD + SYM["mask_mode"], struct.pack("<I", 0))
# 6. the sort panes' setup (main+0x208350, stub in the udf padding at 0xA9EC): native without the module and outside mask mode
for vm, label in ((uc2, "no module"), (uc, "module, not mask mode")):
    vm.reg_write(UC_ARM64_REG_SP, STACK + 0xF0000); vm.reg_write(UC_ARM64_REG_X30, MAIN + 0x33F9594)
    try:
        vm.emu_start(MAIN + 0x208350, MAIN + 0x208354, count=200_000); err = ''
    except UcError as e:
        err = str(e)
    check(vm.reg_read(UC_ARM64_REG_PC) == MAIN + 0x208354, f"guide ({label}): native path continues at main+0x208354 ({err or 'ok'})")
# 7. the mask tiles at the builder's last step (main+0xA6E250): one held Bunny Hood, quest step 12 -> Keaton, Skull, Spooky, Bunny
B, E, REAL, NODES, RECORD = STACK + 0x9000, STACK + 0xA000, STACK + 0xB000, STACK + 0xC000, 0x0000_0007_0000_0003
def q64(vm, a, v): vm.mem_write(a, struct.pack("<Q", v))
def r64(vm, a): return struct.unpack("<Q", vm.mem_read(a, 8))[0]
def r32(vm, a): return struct.unpack("<I", vm.mem_read(a, 4))[0]
uc.mem_write(B + 0x498, struct.pack("<II", 1, 8)); q64(uc, B + 0x4A0, E); q64(uc, B + 0x4A8, NODES)
q64(uc, E, REAL); q64(uc, REAL, RECORD)
for i in range(8): q64(uc, NODES + i * 0x10, NODES + (i + 1) * 0x10 if i < 7 else 0)
uc.mem_write(MOD + SYM["mask_mode"], struct.pack("<I", 1))
uc.mem_write(MOD + SYM["held_listed1"], struct.pack("<i", 4))      # Bunny Hood (index 3) + 1
uc.mem_write(MOD + SYM["quest_step1"], struct.pack("<i", 13))      # quest step 12 (Step05) + 1
uc.mem_write(MAIN + 0xA6E254, BRK)
uc.reg_write(UC_ARM64_REG_SP, STACK + 0xF0000); uc.reg_write(UC_ARM64_REG_X19, B); uc.reg_write(UC_ARM64_REG_X24, 0x20)
try:
    uc.emu_start(MAIN + 0xA6E250, MAIN + 0xA6E254, count=2_000_000); err = ''
except UcError as e:
    err = str(e)
check(uc.reg_read(UC_ARM64_REG_PC) == MAIN + 0xA6E254 and uc.reg_read(UC_ARM64_REG_X0) == B + 0x20,
      f"tiles: the builder's own step still runs and resumes at its unlock call ({err or 'ok'})")
cnt, ents = r32(uc, B + 0x498), [r64(uc, E + i * 8) for i in range(4)]
check(cnt == 4, f"tiles: four tiles at quest step 12 (count {cnt})")
check(ents[3] == REAL and ents[:3] == [NODES, NODES + 0x10, NODES + 0x20], f"tiles: Keaton, Skull, Spooky as free nodes, the real Bunny entry kept ({[hex(x) for x in ents]})")
check(all(r64(uc, n) == RECORD for n in ents[:3]) and r64(uc, REAL) == RECORD, "tiles: every added node holds the held mask's record")
check(r64(uc, B + 0x4A8) == NODES + 0x30, f"tiles: the free list starts after the three nodes taken ({r64(uc, B + 0x4A8):#x})")
tm = list(uc.mem_read(MOD + SYM["tile_mask"], 4))
check(tm == [0, 1, 2, 3] and r32(uc, MOD + SYM["tile_count"]) == 4, f"tiles: Masquerade's table names each tile ({tm})")
uc.mem_write(MOD + SYM["mask_mode"], struct.pack("<I", 0))
# 8. text apply (main+0xA67D30, stub in udf 0x1DAAC): every game text write passes through untouched outside mask mode
for vm, label in ((uc2, "no module"), (uc, "module, not mask mode")):
    vm.reg_write(UC_ARM64_REG_SP, STACK + 0xF0000)
    for reg, v in ((UC_ARM64_REG_X0, STACK + 0x100), (UC_ARM64_REG_X1, STACK + 0x200), (UC_ARM64_REG_X2, STACK + 0x300)):
        vm.reg_write(reg, v)
    try:
        vm.emu_start(MAIN + 0xA67D30, MAIN + 0xA67D34, count=200_000); err = ''
    except UcError as e:
        err = str(e)
    ok = (vm.reg_read(UC_ARM64_REG_PC) == MAIN + 0xA67D34 and vm.reg_read(UC_ARM64_REG_X0) == STACK + 0x100
          and vm.reg_read(UC_ARM64_REG_X1) == STACK + 0x200 and vm.reg_read(UC_ARM64_REG_X2) == STACK + 0x300)
    check(ok, f"text ({label}): continues natively with its arguments unchanged ({err or 'ok'})")
check(bytes(uc.mem_read(MOD + MODULE_OBJECT, 0x200)) == SENTINEL, "after every hook: the loader's ModuleObject is still untouched")
print(f"\n{len(fails)} failed" if fails else "\nall module checks passed")
sys.exit(1 if fails else 0)
