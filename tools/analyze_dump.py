#!/usr/bin/env python3
"""Static minidump analyzer for SWAT crash dumps.

Parses a Windows minidump (MDMP), prints the exception record and registers,
and produces a symbolized backtrace: EBP-chain walk first, stack-scan
fallback. Addresses resolve against the shared symbol registry in
shared/symbols/ (nearest symbol <= address, offset shown).

Usage:
  python3 tools/analyze_dump.py <dump.dmp> [--find <hex> ...]
"""
import argparse
import pathlib
import struct
import sys

import swat_syms

ROOT = pathlib.Path(__file__).resolve().parent.parent

STREAM_THREAD_LIST = 3
STREAM_MODULE_LIST = 4
STREAM_MEMORY_LIST = 5
STREAM_EXCEPTION = 6
STREAM_MEMORY64_LIST = 9


class Mem:
    def __init__(self):
        self.ranges = []   # (start, bytes)

    def read(self, va, n):
        for start, data in self.ranges:
            if start <= va and va + n <= start + len(data):
                return data[va - start: va - start + n]
        return None

    def u32(self, va):
        b = self.read(va, 4)
        return struct.unpack("<I", b)[0] if b else None


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("dump")
    ap.add_argument("--find", action="append", default=[],
                    help="hex value to locate in memory; prints a 12-word window around each hit")
    args = ap.parse_args(argv[1:])

    data = pathlib.Path(args.dump).read_bytes()
    sig, ver, nstreams, dir_rva = struct.unpack_from("<4sIII", data, 0)
    if sig != b"MDMP":
        sys.exit("not a minidump: %r" % sig)
    streams = {}
    for i in range(nstreams):
        stype, size, rva = struct.unpack_from("<III", data, dir_rva + i * 12)
        streams.setdefault(stype, (size, rva))

    mem = Mem()
    modules = []
    if STREAM_MODULE_LIST in streams:
        size, rva = streams[STREAM_MODULE_LIST]
        nmod = struct.unpack_from("<I", data, rva)[0]
        for i in range(nmod):
            off = rva + 4 + i * 108
            base, isize = struct.unpack_from("<QI", data, off)
            name_rva = struct.unpack_from("<I", data, off + 20)[0]
            nlen = struct.unpack_from("<I", data, name_rva)[0]
            name = data[name_rva + 4: name_rva + 4 + nlen].decode("utf-16-le", "replace")
            modules.append((base, isize, name))
    if STREAM_MEMORY_LIST in streams:
        size, rva = streams[STREAM_MEMORY_LIST]
        n = struct.unpack_from("<I", data, rva)[0]
        for i in range(n):
            start, msize, mrva = struct.unpack_from("<QII", data, rva + 4 + i * 16)
            mem.ranges.append((start, data[mrva: mrva + msize]))
    if STREAM_MEMORY64_LIST in streams:
        size, rva = streams[STREAM_MEMORY64_LIST]
        n, base_rva = struct.unpack_from("<QQ", data, rva)
        cur = base_rva
        for i in range(n):
            start, dsize = struct.unpack_from("<QQ", data, rva + 16 + i * 16)
            mem.ranges.append((start, data[cur: cur + dsize]))
            cur += dsize

    exc_addr = code = tid = None
    ctx = None
    if STREAM_EXCEPTION in streams:
        size, rva = streams[STREAM_EXCEPTION]
        tid = struct.unpack_from("<I", data, rva)[0]
        code = struct.unpack_from("<I", data, rva + 8)[0]
        exc_addr = struct.unpack_from("<Q", data, rva + 24)[0]
        csize, crva = struct.unpack_from("<II", data, rva + 160)
        ctx = data[crva: crva + csize]

    sym = swat_syms.address_table()
    print("dump:      %s" % args.dump)
    if code is not None:
        print("exception: 0x%08X at 0x%08X  (tid %s)" % (code, exc_addr, tid))
        print("crash at:  %s" % swat_syms.resolve(sym, exc_addr))
    else:
        print("exception: none (engine fatal dump)")
    print("modules:")
    for base, isize, name in modules:
        if name.lower().endswith(("swat.exe", "ddraw.dll", "swatlastresortasi.asi")) or base == 0x400000:
            print("  0x%08X-0x%08X %s" % (base, base + isize, name))

    contexts = []   # (label, context bytes)
    if ctx:
        contexts.append(("exception thread %s" % tid, ctx))
    elif STREAM_THREAD_LIST in streams:
        size, rva = streams[STREAM_THREAD_LIST]
        nth = struct.unpack_from("<I", data, rva)[0]
        for i in range(min(nth, 8)):
            off = rva + 4 + i * 48
            th_tid = struct.unpack_from("<I", data, off)[0]
            csize, crva = struct.unpack_from("<II", data, off + 40)
            contexts.append(("thread %d" % th_tid, data[crva: crva + csize]))

    for label, ctx in contexts:
        def r(o):
            return struct.unpack_from("<I", ctx, o)[0]
        regs = {"edi": 0x9C, "esi": 0xA0, "ebx": 0xA4, "edx": 0xA8, "ecx": 0xAC,
                "eax": 0xB0, "ebp": 0xB4, "eip": 0xB8, "eflags": 0xC0, "esp": 0xC4}
        v = {k: r(o) for k, o in regs.items()}
        print("\n%s:" % label)
        print("registers: " + " ".join("%s=%08X" % (k, v[k]) for k in
              ("eip", "esp", "ebp", "eax", "ebx", "ecx", "edx", "esi", "edi", "eflags")))
        code = [(b, b + s) for b, s, _ in modules]
        def in_module(x):
            return any(lo <= x < hi for lo, hi in code)
        raw = mem.read(v["eip"] - 16, 48)
        if raw:
            print("bytes at eip-16:")
            for row in range(0, 48, 16):
                print("  %08X  %s" % (v["eip"] - 16 + row,
                      " ".join("%02X" % b for b in raw[row:row + 16])))
        print("backtrace (ebp chain, validated):")
        print("  #00 %08X  %s" % (v["eip"], swat_syms.resolve(sym, v["eip"])))
        ebp, prev, frames = v["ebp"], 0, 0
        for i in range(1, 32):
            if not ebp or ebp <= prev or not mem.read(ebp, 8):
                break
            nxt, ret = struct.unpack("<II", mem.read(ebp, 8))
            if not ret or not in_module(ret):
                break
            print("  #%02d %08X  %s" % (i, ret, swat_syms.resolve(sym, ret)))
            frames += 1
            prev, ebp = ebp, nxt
        print("stack scan (in-module words):")
        sp = v["esp"]
        for i in range(96):
            w = mem.u32(sp + i * 4)
            if w is None:
                break
            if in_module(w):
                print("  +%03X %08X  %s" % (i * 4, w, swat_syms.resolve(sym, w)))

    for fv in args.find:
        needle = int(fv, 16)
        print("\nsearch 0x%08X:" % needle)
        for start, blob in mem.ranges:
            for pos in range(0, len(blob) - 4, 4):
                if struct.unpack_from("<I", blob, pos)[0] != needle:
                    continue
                va = start + pos
                print("  hit at %08X:" % va)
                for j in range(-8, 5):
                    off = pos + j * 4
                    if off < 0 or off + 4 > len(blob):
                        continue
                    w = struct.unpack_from("<I", blob, off)[0]
                    note = swat_syms.resolve(sym, w) if any(lo <= w < hi for lo, hi in
                                                  [(b, b + s) for b, s, _ in modules]) else ""
                    print("    %+4d %08X  %08X  %s" % (j, start + off, w, note))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
