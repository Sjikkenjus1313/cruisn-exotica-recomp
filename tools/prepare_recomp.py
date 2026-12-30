#!/usr/bin/env python3
"""Package Cruis'n Exotica (USA) into big-endian MIPS ELF32, discover all
functions accurately (JALs + callbacks + prologues + branch-closure merge),
generate recomp.toml, and invoke N64Recomp.
"""
from pathlib import Path
import re
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
ROM_PATH = ROOT / "Cruis'n Exotica (USA).z64"
BUILD_DIR = ROOT / "build"
RECOMP_DIR = BUILD_DIR / "recomp"
N64RECOMP_BIN = Path("/home/geoff/N64CUSA_native/build/N64Recomp")

# (sec_name, rom_start, size, vram, is_exec)
SEGS = [
    (".seg_main",         0x001000, 0x04B220, 0x80000400, True),
    (".seg_main_data",    0x04C220, 0x0102D0, 0x8004B620, False),
    (".seg_overlay",      0x05C4F0, 0x0181B0, 0x8032C000, True),
    (".seg_overlay_data", 0x0746A0, 0x001040, 0x803441B0, False),
]

# Core libultra OS / Hardware / PI / VI / SI / SP / DP / AI / Cache / Timer / Thread / Controller / EEPROM / PFS
STUB_ADDRS = {
    # Boot / OS Init
    0x80045918,  # osInitialize
    0x80045BF0,  # __osInitialize_autodetect

    # Threads / Timer / Interrupts / Virtual-Physical
    0x80043380,  # osCreateThread
    0x80043450,  # osGetThreadPri
    0x80043470,  # osSetThreadPri
    0x80043540,  # osStartThread
    0x800436A0,  # osYieldThread
    0x800436F0,  # osGetTime
    0x80043780,  # osSetTimer
    0x80043AC0,  # osStopTimer
    0x80043BD0,  # osVirtualToPhysical
    0x8003B3F0,  # osSetIntMask
    0x80046570,  # __osDisableInt
    0x800465E0,  # __osRestoreInt
    0x800479B0,  # osGetCount

    # Message Queues / Events
    0x80042000,  # osCreateMesgQueue
    0x80042170,  # osRecvMesg
    0x800422A0,  # osSendMesg
    0x800423D0,  # osSetEventMesg

    # PI / ROM DMA
    0x8003B490,  # osCreatePiManager
    0x8003B810,  # osEPiStartDma
    0x8003B8B0,  # osCartRomInit
    0x8003BEE0,  # osPiStartDma

    # AI (Audio Interface)
    0x8003BF90,  # osAiGetLength
    0x8003BFA0,  # osAiGetStatus
    0x8003BFB0,  # osAiSetFrequency
    0x8003C0D0,  # osAiSetNextBuffer
    0x80046A60,  # __osAiDeviceBusy

    # Cache
    0x8003FB90,  # osInvalDCache
    0x8003FC40,  # osWritebackDCacheAll
    0x80046A80,  # osInvalICache
    0x80046B00,  # osWritebackDCache

    # VI (Video Interface)
    0x80043C90,  # osViGetCurrentFramebuffer
    0x80043CD0,  # osViGetNextFramebuffer
    0x80043D10,  # osCreateViManager
    0x80044050,  # osViSetEvent
    0x800440B0,  # osViSetMode
    0x80044100,  # osViSetSpecialFeatures
    0x80044270,  # osViSetYScale
    0x800442C0,  # osViSwapBuffer
    0x80044620,  # osViBlack
    0x80044680,  # osViSetXScale / special

    # SP / DP
    0x80042480,  # osDpSetNextBuffer
    0x80042520,  # osSpTaskLoad
    0x8004272C,  # osSpTaskStartGo
    0x80042760,  # osSpTaskYield
    0x80042780,  # osSpTaskYielded
    0x80045840,  # osSpTaskStartGo / SetPc

    # SI / Controller / EEPROM / Controller Pak / Rumble
    0x8003AC40,  # osEepromRead
    0x8003AE60,  # osEepromWrite
    0x8003B210,  # osEepromProbe
    0x8003B290,  # osEepromLongWrite
    0x8003B380,  # osEepromLongRead
    0x8003FC70,  # osContStartReadData
    0x8003FCF8,  # osContGetReadData
    0x8003FE50,  # osContInit
    0x8003FFEC,  # osContGetQuery
    0x800400A0,  # __osContPackRequest
    0x800431E0,  # __osSiRawStartDma
    0x800432E4,  # __osSiGetAccess
    0x80043350,  # __osSiRelAccess
    0x80044FE0,  # __osMotorAccess
    0x80045124,  # osMotorInit
    0x800453E0,  # __osContRamRead
    0x800455D0,  # __osContRamWrite
    0x80048040,  # osPfsIsPlug
    0x80048320,  # __osMotorAccess2

    # Low-level COP0 / MMIO / Exception / TLB helpers inside libultra
    0x8004618C,
    0x8004627C,
    0x800463E4,
    0x80047980,
    0x800479A0,
    0x800479C0,
    0x800479D0,
    0x800479E0,
    0x800479F0,
    0x80047A00,
    0x80047A10,
    0x80047A30,
    0x80047A40,
    0x80047A50,
    0x80047A80,
    0x80047B10,
    0x80047B60,
    0x80047D80,
    0x80047DE0,
    0x80047E30,
    0x80049DB0,
    0x8004B610,  # trailing 16B stub right before rspboot
}


def align4(n: int) -> int:
    return (n + 3) & ~3


def build_mips_elf(rom_bytes: bytes) -> bytes:
    SHT_NULL, SHT_PROGBITS, SHT_SYMTAB, SHT_STRTAB = 0, 1, 2, 3
    SHF_ALLOC, SHF_EXECINSTR = 0x2, 0x4
    STB_GLOBAL, STT_FUNC = 1, 2

    shstr_parts = [b"\x00"]
    shstr_off = {}
    def add_shstr(name: str) -> int:
        if name not in shstr_off:
            shstr_off[name] = sum(len(x) for x in shstr_parts)
            shstr_parts.append(name.encode("ascii") + b"\x00")
        return shstr_off[name]

    str_parts = [b"\x00"]
    str_off = {}
    def add_str(name: str) -> int:
        if name not in str_off:
            str_off[name] = sum(len(x) for x in str_parts)
            str_parts.append(name.encode("ascii") + b"\x00")
        return str_off[name]

    for sec_name, _, _, _, is_exec in SEGS:
        add_shstr(sec_name)
        if is_exec:
            add_str(sec_name[1:] + "_start")
    for meta in (".symtab", ".strtab", ".shstrtab"):
        add_shstr(meta)

    strtab_bytes = b"".join(str_parts)
    shstrtab_bytes = b"".join(shstr_parts)

    sym_entries = [struct.pack(">IIIBBH", 0, 0, 0, 0, 0, 0)]
    for idx, (sec_name, _, size, vram, is_exec) in enumerate(SEGS, start=1):
        if is_exec:
            sym_name = sec_name[1:] + "_start"
            st_info = (STB_GLOBAL << 4) | STT_FUNC
            sym_entries.append(struct.pack(">IIIBBH", str_off[sym_name], vram, size, st_info, 0, idx))
    symtab_bytes = b"".join(sym_entries)

    ehdr_size = 52
    phoff = ehdr_size
    phentsize = 32
    phnum = len(SEGS)
    cursor = ehdr_size + phnum * phentsize
    body = bytearray()

    sec_offsets = {}
    for sec_name, rom_off, size, _, _ in SEGS:
        pad = align4(cursor) - cursor
        body.extend(b"\x00" * pad)
        cursor += pad
        sec_offsets[sec_name] = cursor
        chunk = rom_bytes[rom_off:rom_off + size]
        assert len(chunk) == size
        body.extend(chunk)
        cursor += size

    pad = align4(cursor) - cursor
    body.extend(b"\x00" * pad)
    cursor += pad
    symtab_off = cursor
    body.extend(symtab_bytes)
    cursor += len(symtab_bytes)

    strtab_off = cursor
    body.extend(strtab_bytes)
    cursor += len(strtab_bytes)

    shstrtab_off = cursor
    body.extend(shstrtab_bytes)
    cursor += len(shstrtab_bytes)

    pad = align4(cursor) - cursor
    body.extend(b"\x00" * pad)
    cursor += pad
    shoff = cursor

    shdrs = [struct.pack(">10I", 0, SHT_NULL, 0, 0, 0, 0, 0, 0, 0, 0)]
    for sec_name, _, size, vram, is_exec in SEGS:
        flags = SHF_ALLOC | (SHF_EXECINSTR if is_exec else 0)
        shdrs.append(struct.pack(">10I", shstr_off[sec_name], SHT_PROGBITS, flags, vram, sec_offsets[sec_name], size, 0, 0, 4, 0))

    str_shidx = len(SEGS) + 2
    shstr_shidx = len(SEGS) + 3
    shdrs.append(struct.pack(">10I", shstr_off[".symtab"], SHT_SYMTAB, 0, 0, symtab_off, len(symtab_bytes), str_shidx, 1, 4, 16))
    shdrs.append(struct.pack(">10I", shstr_off[".strtab"], SHT_STRTAB, 0, 0, strtab_off, len(strtab_bytes), 0, 0, 1, 0))
    shdrs.append(struct.pack(">10I", shstr_off[".shstrtab"], SHT_STRTAB, 0, 0, shstrtab_off, len(shstrtab_bytes), 0, 0, 1, 0))

    phdrs = []
    for sec_name, _, size, vram, is_exec in SEGS:
        pflags = 5 if is_exec else 4
        phdrs.append(struct.pack(">8I", 1, sec_offsets[sec_name], vram, vram, size, size, pflags, 4))

    e_ident = b"\x7fELF\x01\x02\x01" + b"\x00" * 9
    ehdr = e_ident + struct.pack(
        ">HHIIIIIHHHHHH",
        2, 8, 1, 0x80000400, phoff, shoff, 0x20001001,
        52, phentsize, phnum, 40, len(shdrs), shstr_shidx
    )
    return ehdr + b"".join(phdrs) + bytes(body) + b"".join(shdrs)


def discover_segment_functions(rom_bytes: bytes, sec_name: str, rom_start: int, size: int, vram_base: int, all_jals: set[int], all_code_refs: set[int]):
    n = size // 4
    words = struct.unpack(f">{n}I", rom_bytes[rom_start:rom_start + size])
    vram_end = vram_base + size

    starts = {vram_base}
    if sec_name == ".seg_main":
        starts.add(0x80000460)  # first real function right after 0x80000400 boot stub!
        starts.add(0x80015AE0)  # main
        starts.add(0x80015B50)  # idle/init thread
    for a in all_jals:
        if vram_base <= a < vram_end:
            starts.add(a)
    for a in STUB_ADDRS:
        if vram_base <= a < vram_end:
            starts.add(a)

    after_jr_starts = set()
    for i in range(n - 2):
        if words[i] == 0x03E00008:
            j = i + 2
            while j < n and words[j] == 0:
                j += 1
            if j < n:
                after_jr_starts.add(vram_base + j * 4)

    prologue_starts = set()
    for i in range(n):
        w = words[i]
        if (w & 0xFFFF8000) == 0x27BD8000:
            if i == 0 or words[i - 1] == 0 or (i >= 2 and words[i - 2] == 0x03E00008):
                prologue_starts.add(vram_base + i * 4)

    starts |= after_jr_starts
    starts |= prologue_starts

    for a in all_code_refs:
        if vram_base <= a < vram_end and (a & 3) == 0:
            i = (a - vram_base) // 4
            if i == 0 or words[i - 1] == 0 or (i >= 2 and words[i - 2] == 0x03E00008):
                starts.add(a)

    def branch_target(idx: int, w: int):
        op = w >> 26
        if op in (4, 5, 6, 7, 20, 21, 22, 23):
            imm = w & 0xFFFF
            if imm >= 0x8000: imm -= 0x10000
            return vram_base + (idx + 1 + imm) * 4
        if op == 1:
            rt = (w >> 16) & 31
            if rt in (0, 1, 2, 3):
                imm = w & 0xFFFF
                if imm >= 0x8000: imm -= 0x10000
                return vram_base + (idx + 1 + imm) * 4
        if op == 0x11 and ((w >> 21) & 31) == 8:
            imm = w & 0xFFFF
            if imm >= 0x8000: imm -= 0x10000
            return vram_base + (idx + 1 + imm) * 4
        return None

    hard_starts = (
        {vram_base}
        | (all_jals & set(range(vram_base, vram_end, 4)))
        | (STUB_ADDRS & set(range(vram_base, vram_end, 4)))
        | prologue_starts
    )

    changed = True
    while changed:
        changed = False
        sorted_starts = sorted(starts)
        to_remove = set()
        for fi, fstart in enumerate(sorted_starts):
            fend = sorted_starts[fi + 1] if fi + 1 < len(sorted_starts) else vram_end
            i0 = (fstart - vram_base) // 4
            i1 = (fend - vram_base) // 4
            for i in range(i0, i1):
                tgt = branch_target(i, words[i])
                if tgt is not None and vram_base <= tgt < vram_end:
                    lo, hi = (fstart, tgt) if tgt >= fstart else (tgt, fstart)
                    for s in sorted_starts:
                        if lo < s <= hi and s not in hard_starts:
                            to_remove.add(s)
                            changed = True
        if to_remove:
            starts -= to_remove

    # Switch jump tables in own rodata/data vs cross-segment callback tables
    jtbl_targets = []
    cross_seg_callbacks = set()
    for dsec, drom, dsz, dvram, is_exec in SEGS:
        if is_exec:
            continue
        dn = dsz // 4
        dwords = struct.unpack(f">{dn}I", rom_bytes[drom:drom + dsz])
        is_same_seg_data = (
            (sec_name == ".seg_overlay" and dsec == ".seg_overlay_data") or
            (sec_name == ".seg_main" and dsec == ".seg_main_data")
        )
        if not is_same_seg_data:
            for dw in dwords:
                if vram_base <= dw < vram_end and (dw & 3) == 0:
                    i = (dw - vram_base) // 4
                    if i == 0 or words[i - 1] == 0 or (i >= 2 and words[i - 2] == 0x03E00008):
                        cross_seg_callbacks.add(dw)
            continue
        run = []
        for dw in dwords:
            if vram_base <= dw < vram_end and (dw & 3) == 0:
                run.append(dw)
            else:
                if len(run) >= 3:
                    jtbl_targets.append(run)
                run = []
        if len(run) >= 3:
            jtbl_targets.append(run)

    starts |= cross_seg_callbacks
    hard_starts |= cross_seg_callbacks

    for run in jtbl_targets:
        lo, hi = min(run), max(run)
        if any(x in hard_starts for x in run):
            continue
        if hi - lo < 0x3000:
            for s in list(starts):
                if lo <= s <= hi and s not in hard_starts:
                    starts.discard(s)

    def is_ctrl_terminator(w: int) -> bool:
        op = w >> 26
        if op == 2:
            return True
        if op == 0 and (w & 0x3F) in (8, 13):
            return True
        if op in (4, 20):
            rs = (w >> 21) & 31
            rt = (w >> 16) & 31
            if rs == rt:
                return True
        return False

    jal_or_stub = (
        {vram_base}
        | (all_jals & set(range(vram_base, vram_end, 4)))
        | (STUB_ADDRS & set(range(vram_base, vram_end, 4)))
    )
    merged = True
    while merged:
        merged = False
        sorted_starts = sorted(starts)
        to_remove = set()
        for fi, fstart in enumerate(sorted_starts):
            if fi + 1 >= len(sorted_starts):
                continue
            fend = sorted_starts[fi + 1]
            if fstart in STUB_ADDRS or fend in jal_or_stub:
                continue
            i0 = (fstart - vram_base) // 4
            i1 = (fend - vram_base) // 4
            last = i1 - 1
            while last > i0 and words[last] == 0:
                last -= 1
            tail_start = max(i0, last - 2)
            if not any(is_ctrl_terminator(words[k]) for k in range(tail_start, last + 1)):
                to_remove.add(fend)
                merged = True
        if to_remove:
            starts -= to_remove

    sorted_starts = sorted(starts)
    funcs = []
    for fi, fstart in enumerate(sorted_starts):
        fend = sorted_starts[fi + 1] if fi + 1 < len(sorted_starts) else vram_end
        funcs.append((sec_name, fstart, fend - fstart))
    return funcs


def main():
    rom_bytes = ROM_PATH.read_bytes()
    assert len(rom_bytes) == 16777216, f"Expected 16 MiB ROM, got {len(rom_bytes)}"

    RECOMP_DIR.mkdir(parents=True, exist_ok=True)
    fn_dir = RECOMP_DIR / "recomp_out" / "functions"
    fn_dir.mkdir(parents=True, exist_ok=True)

    elf_bytes = build_mips_elf(rom_bytes)
    elf_path = RECOMP_DIR / "cruisn_exotica.elf"
    elf_path.write_bytes(elf_bytes)
    print(f"Wrote {elf_path} ({len(elf_bytes)} bytes)")

    all_jals = set()
    all_code_refs = set()
    exec_ranges = [(vram, vram + sz) for _, _, sz, vram, ex in SEGS if ex]
    def in_exec(a: int) -> bool:
        return any(lo <= a < hi for lo, hi in exec_ranges)

    for sec_name, rom_start, size, vram_base, is_exec in SEGS:
        if not is_exec:
            continue
        n = size // 4
        words = struct.unpack(f">{n}I", rom_bytes[rom_start:rom_start + size])
        lui_val = {}
        for i, w in enumerate(words):
            op = w >> 26
            if op == 3:
                tgt = ((w & 0x03FFFFFF) << 2) | 0x80000000
                if in_exec(tgt):
                    all_jals.add(tgt)
            elif op == 0x0F:
                rt = (w >> 16) & 31
                lui_val[rt] = (w & 0xFFFF) << 16
            elif op == 0x09:
                rs = (w >> 21) & 31
                rt = (w >> 16) & 31
                if rs in lui_val:
                    imm = w & 0xFFFF
                    if imm >= 0x8000: imm -= 0x10000
                    addr = (lui_val[rs] + imm) & 0xFFFFFFFF
                    if in_exec(addr):
                        all_code_refs.add(addr)
                if rt != rs:
                    lui_val.pop(rt, None)
            elif op == 0x0D:
                rs = (w >> 21) & 31
                rt = (w >> 16) & 31
                if rs in lui_val:
                    addr = (lui_val[rs] | (w & 0xFFFF)) & 0xFFFFFFFF
                    if in_exec(addr):
                        all_code_refs.add(addr)
                if rt != rs:
                    lui_val.pop(rt, None)

    for sec_name, rom_start, size, vram_base, is_exec in SEGS:
        if is_exec:
            continue
        n = size // 4
        words = struct.unpack(f">{n}I", rom_bytes[rom_start:rom_start + size])
        for w in words:
            if in_exec(w) and (w & 3) == 0:
                all_code_refs.add(w)

    print(f"Found {len(all_jals)} JAL targets and {len(all_code_refs)} code pointer refs")

    all_funcs = []
    for sec_name, rom_start, size, vram_base, is_exec in SEGS:
        if not is_exec:
            continue
        funcs = discover_segment_functions(rom_bytes, sec_name, rom_start, size, vram_base, all_jals, all_code_refs)
        print(f"  {sec_name}: {len(funcs)} functions")
        all_funcs.extend(funcs)

    auto_stubs = set()
    seg_by_name = {s[0]: s for s in SEGS}
    for sec_name, vram, sz in all_funcs:
        _, srom, _, svram, _ = seg_by_name[sec_name]
        off = srom + (vram - svram)
        ws = struct.unpack(f">{sz//4}I", rom_bytes[off:off + sz])
        for w in ws:
            op = w >> 26
            if op == 0x10 or op == 0x2F:
                auto_stubs.add(vram)
                break

    stub_names = ["seg_main_start", "seg_overlay_start"]
    func_addr_set = {v for _, v, _ in all_funcs}
    combined_stubs = (STUB_ADDRS | auto_stubs) & func_addr_set
    for a in sorted(combined_stubs):
        stub_names.append(f"func_{a:08X}")
    print(f"Auto-stubbed {len(auto_stubs - STUB_ADDRS)} extra COP0/CACHE functions: {[hex(a) for a in sorted(auto_stubs - STUB_ADDRS)]}")

    lines = [
        '[input]',
        'elf_path = "cruisn_exotica.elf"',
        'rom_file_path = "cruisn_exotica.elf"',
        'output_func_path = "recomp_out/functions"',
        'use_absolute_symbols = true',
        '',
        '[patches]',
        'stubs = [',
    ]
    for s in stub_names:
        lines.append(f'    "{s}",')
    lines.append(']')
    lines.append('')

    for sec_name, vram, sz in all_funcs:
        lines.append('[[input.manual_funcs]]')
        lines.append(f'name = "func_{vram:08X}"')
        lines.append(f'section = "{sec_name}"')
        lines.append(f'vram = {vram}')
        lines.append(f'size = {sz}')
        lines.append('')

    toml_path = RECOMP_DIR / "recomp.toml"
    toml_path.write_text("\n".join(lines))
    print(f"Wrote {toml_path} ({len(all_funcs)} manual_funcs, {len(stub_names)} stubs)")

    print(f"Running {N64RECOMP_BIN}...")
    res = subprocess.run([str(N64RECOMP_BIN), "recomp.toml"], cwd=RECOMP_DIR, capture_output=True, text=True, timeout=180)
    print(f"N64Recomp exited with code {res.returncode}")
    if res.stdout:
        print("--- STDOUT (first 80 lines) ---")
        print("\n".join(res.stdout.splitlines()[:80]))
    if res.stderr:
        print("--- STDERR (first 80 lines) ---")
        print("\n".join(res.stderr.splitlines()[:80]))
    (RECOMP_DIR / "n64recomp.log").write_text(res.stdout + "\n=== STDERR ===\n" + res.stderr)
    if res.returncode != 0:
        return res.returncode

    jr_re = re.compile(r"^(\s*)gpr (jr_addend_[0-9A-Fa-f]+) = (.*)$")
    zero_assign_re = re.compile(r"^(\s*)0 = (.+);$")
    ddiv_re = re.compile(r"DDIV\((.+), &lo, &hi\);")
    fn_hdr_re = re.compile(r"^RECOMP_FUNC void (\w+)\(uint8_t\* rdram, recomp_context\* ctx\) \{$")
    stub_name_set = set(stub_names)
    hoisted_total = 0
    stripped_stubs = 0
    for cpath in sorted(fn_dir.glob("funcs_*.c")):
        lines_in = cpath.read_text().splitlines()
        out_lines = []
        i = 0
        while i < len(lines_in):
            mh = fn_hdr_re.match(lines_in[i])
            if mh:
                fname = mh.group(1)
                j = i + 1
                while j < len(lines_in) and lines_in[j] not in ("}", ";}"):
                    j += 1
                if fname in stub_name_set:
                    stripped_stubs += 1
                    i = j + 1
                    continue
                body = lines_in[i + 1:j]
                decls = []
                new_body = []
                for ln in body:
                    m = jr_re.match(ln)
                    if m:
                        indent, varname, rhs = m.groups()
                        if varname not in decls:
                            decls.append(varname)
                        new_body.append(f"{indent}{varname} = {rhs}")
                        hoisted_total += 1
                    else:
                        mz = zero_assign_re.match(ln)
                        if mz:
                            ln = f"{mz.group(1)}(void)({mz.group(2)});"
                        elif "DDIV(" in ln:
                            ln = ddiv_re.sub(r"DDIV(\1, (int64_t*)&lo, (int64_t*)&hi);", ln)
                        new_body.append(ln)
                out_lines.append(lines_in[i])
                for d in decls:
                    out_lines.append(f"    gpr {d} = 0;")
                out_lines.extend(new_body)
                if j < len(lines_in):
                    out_lines.append(lines_in[j])
                i = j + 1
            else:
                out_lines.append(lines_in[i])
                i += 1
        cpath.write_text("\n".join(out_lines) + "\n")
    print(f"Post-processed funcs_*.c: hoisted {hoisted_total} jr_addend decls, stripped {stripped_stubs} stub bodies for HLE")

    lookup_lines = [
        '#include "recomp.h"',
        '#include "funcs.h"',
        '#include <cstdio>',
        '#include <cstdint>',
        '#include <unordered_map>',
        '',
        'static void ce_missing_func(uint8_t* rdram, recomp_context* ctx) {',
        '    (void)rdram; (void)ctx;',
        '}',
        '',
        'static const std::unordered_map<uint32_t, recomp_func_t*>& get_func_map() {',
        '    static const std::unordered_map<uint32_t, recomp_func_t*> m = {',
    ]
    for _, vram, _ in sorted(all_funcs, key=lambda x: x[1]):
        lookup_lines.append(f'        {{ 0x{vram:08X}u, &func_{vram:08X} }},')
    lookup_lines.extend([
        '    };',
        '    return m;',
        '}',
        '',
        'extern "C" recomp_func_t* lookup_recomp_func(uint32_t vram) {',
        '    const auto& m = get_func_map();',
        '    auto it = m.find(vram);',
        '    if (it != m.end()) return it->second;',
        '    static int s_miss_logs = 0;',
        '    if (s_miss_logs < 64) {',
        '        std::fprintf(stderr, "[LOOKUP_FUNC] Unmapped indirect target 0x%08X\\n", vram);',
        '        std::fflush(stderr);',
        '        ++s_miss_logs;',
        '    }',
        '    return &ce_missing_func;',
        '}',
        '',
        'extern "C" void switch_error(const char* func, uint32_t vram, uint32_t jtbl) {',
        '    std::fprintf(stderr, "[SWITCH_ERROR] %s at 0x%08X (jtbl 0x%08X)\\n", func, vram, jtbl);',
        '    std::fflush(stderr);',
        '}',
        '',
        'extern "C" void do_break(uint32_t code) {',
        '    std::fprintf(stderr, "[MIPS_BREAK] code=%u\\n", code);',
        '    std::fflush(stderr);',
        '}',
        '',
        'extern "C" void recomp_syscall_handler(uint8_t* rdram, recomp_context* ctx, int32_t instruction_vram) {',
        '    (void)rdram; (void)ctx;',
        '    std::fprintf(stderr, "[SYSCALL] at 0x%08X\\n", (uint32_t)instruction_vram);',
        '    std::fflush(stderr);',
        '}',
        '',
    ])
    (fn_dir / "lookup.cpp").write_text("\n".join(lookup_lines))
    print(f"Wrote {fn_dir / 'lookup.cpp'} ({len(all_funcs)} entries)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
