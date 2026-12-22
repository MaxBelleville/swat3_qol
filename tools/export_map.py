#!/usr/bin/env python3
"""Export the SWAT symbol registry to debugger-friendly symbol files.

Reads shared/swat_symbols.h (aliases and +offset expressions resolved with
the same logic as rizin_import_symbols.py) and writes:

  tools/swat.map         Microsoft MAP (canonical MSVC layout: segment:offset
                         from the PE section table, plus the absolute Rva+Base
                         column) - imported by Ghidra (Microsoft MAP loader),
                         x64dbg and other tools that read MAP symbols.
  tools/swat_symbols.txt "<8-hex-address> <name>" one per line, sorted - for
                         any tool with a custom symbol import or for grep.
  tools/swat.windbg      WinDbg command script defining one alias per symbol
                         (`as <name> <address>`); dbgeng has no MAP support,
                         so run it with `$<swat.windbg` once per session.

Usage:
  python3 tools/export_map.py [--exe swat.exe] [--out tools/swat.map]
                              [--no-windbg]
"""
import argparse
import pathlib
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

from swat_syms import load_symbols  # noqa: E402  (same resolution rules)


def pe_sections(path):
    """Return (image_base, [(index, name, va, size), ...]) from a PE file."""
    data = pathlib.Path(path).read_bytes()
    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, e_lfanew + 6)[0]
    opt_size = struct.unpack_from("<H", data, e_lfanew + 20)[0]
    opt = e_lfanew + 24
    base = struct.unpack_from("<I", data, opt + 0x1C)[0]
    secs = []
    off = opt + opt_size
    for i in range(nsec):
        name = data[off:off + 8].rstrip(b"\0").decode("latin1")
        vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", data, off + 8)
        chars = struct.unpack_from("<I", data, off + 36)[0]
        secs.append((i + 1, name, va, max(vsize, rawsize), chars))
        off += 40
    return base, secs


def locate(va, secs, base):
    for idx, name, sva, size, chars in secs:
        if base + sva <= va < base + sva + size:
            return idx, va - (base + sva), name
    return 0, va, "?"


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=str(ROOT / "swat.exe"))
    ap.add_argument("--out", default=str(ROOT / "tools" / "swat.map"))
    ap.add_argument("--no-windbg", action="store_true")
    args = ap.parse_args(argv[1:])

    vals, comments, resolved = load_symbols()
    base, secs = pe_sections(args.exe)
    entries = sorted(((va, n) for n, va in resolved.items()), key=lambda e: (e[0], e[1]))

    out = pathlib.Path(args.out)
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(" PROGRAM database\n")
        f.write("Preferred load address is %08X\n\n" % base)
        f.write(" Start         Length     Name                   Class\n")
        for idx, name, sva, size, chars in secs:
            cls = "CODE" if chars & 0x20000000 else "DATA"
            f.write(" %04x:%08x %08xH %-22s %s\n" % (idx, 0, size, name, cls))
        f.write("\n")
        f.write("  Address         Publics by Value              Rva+Base     Lib:Object\n")
        for va, name in entries:
            idx, off, _ = locate(va, secs, base)
            f.write(" %04x:%08x       %-30s %08x     f   swat.exe\n" % (idx, off, name, va))
    print("wrote", out, len(entries), "symbols")

    txt = out.with_name("swat_symbols.txt")
    with open(txt, "w", encoding="utf-8", newline="\n") as f:
        for va, name in entries:
            f.write("%08X %s\n" % (va, name))
    print("wrote", txt)

    if not args.no_windbg:
        wb = out.with_name("swat.windbg")
        with open(wb, "w", encoding="utf-8", newline="\n") as f:
            f.write("$$ SWAT symbol aliases for WinDbg - run once per session: $<swat.windbg\n")
            for va, name in entries:
                f.write("as %s %08x\n" % (name, va))
        print("wrote", wb)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
