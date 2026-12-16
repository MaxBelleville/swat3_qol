#!/usr/bin/env python3
"""Verify every byte-checked patch site against game executable(s), and
audit the sources for unregistered addresses / undefined SWAT_* symbols.

Usage:
  python3 tools/verify_hooks.py --exe <swat.exe> [--exe <variant.exe> ...]
  python3 tools/verify_hooks.py --exe-dir <folder>   (checks every swat*.exe there)

Exit code is nonzero on any mismatch. Manifest regenerates via
tools/gen_patch_manifest.py (bytes come from the reference original exe;
checked bytes are identical on the Last Resort variants by construction -
the variants differ only in immediates we patch, never in checked
instruction bytes).
"""
import argparse, json, pathlib, re, struct, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HEADER = ROOT / "shared" / "swat_symbols.h"
MANIFEST = ROOT / "tools" / "patch_manifest.json"
SRC_DIRS = [ROOT / "asi" / "src", ROOT / "renderer" / "src"]

# Hex literals that are not exe addresses (colours, counts, asm-string immediates).
LITERAL_ALLOWLIST = {0x5ac8eb, 0x767069, 0x603326, 0x603320}
LITERAL_ALLOWLIST_FILES = {("cells.cpp", 0x400000)}

def va_to_off(b, va):
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    nsec = struct.unpack_from("<H", b, pe + 6)[0]
    opt = struct.unpack_from("<H", b, pe + 20)[0]
    base = struct.unpack_from("<I", b, pe + 24 + 28)[0]
    for i in range(nsec):
        o = pe + 24 + opt + i * 40
        vs, va0, rs, rp = struct.unpack_from("<IIII", b, o + 8)
        if va0 <= va - base < va0 + rs:
            return rp + (va - base - va0)
    return None

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--exe", action="append", default=[], help="game exe to verify (repeatable)")
    ap.add_argument("--exe-dir", help="folder holding swat*.exe variants to verify")
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args()

    exes = [pathlib.Path(p) for p in args.exe]
    if args.exe_dir:
        exes += [p for p in sorted(pathlib.Path(args.exe_dir).glob("swat*.exe"))
                 if "launcher" not in p.name.lower()]
    if not exes:
        print("verify_hooks: no --exe given, nothing to verify", file=sys.stderr)
        return 2

    manifest = json.loads(MANIFEST.read_text())
    failures = 0
    for exe in exes:
        data = exe.read_bytes()
        bad = 0
        for s in manifest["sites"]:
            addr = int(s["address"], 16)
            off = va_to_off(data, addr)
            got = data[off:off + s["length"]].hex() if off is not None else None
            if got != s["expect"]:
                bad += 1
                print(f"MISMATCH {exe.name}: {s['name']} @{s['address']} expect {s['expect']} got {got}")
        if not args.quiet:
            print(f"{exe.name}: {len(manifest['sites']) - bad}/{len(manifest['sites'])} sites ok")
        failures += bad

    # Symbol audit: every SWAT_* name used in sources must be defined.
    header_text = HEADER.read_text()
    defined = set(re.findall(r"static const uintptr_t (\w+)", header_text))
    # Literal values that are registered symbols (comments / asm strings may use them)
    _vals = {}
    for m in re.finditer(r"static const uintptr_t (\w+) = ([^;]+);", header_text):
        _vals[m.group(1)] = m.group(2).strip()
    def _resolve(nm, seen=()):
        if nm in seen: return None
        expr = _vals.get(nm)
        if expr is None: return None
        m = re.fullmatch(r"(0x[0-9a-fA-F]+)", expr)
        if m: return int(expr, 16)
        m = re.fullmatch(r"(\w+)(?:\s*\+\s*(0x[0-9a-fA-F]+|\d+))?", expr)
        if m:
            b = _resolve(m.group(1), seen + (nm,))
            return b + (int(m.group(2), 0) if m.group(2) else 0) if b is not None else None
        return None
    defined_values = {v for v in (_resolve(n) for n in defined) if v is not None}
    used = set()
    literal_hits = []
    tok = re.compile(r"(?<![0-9a-fA-Fx])0x[0-9a-fA-F]{6,8}(?![0-9a-fA-F])")
    for d in SRC_DIRS:
        for p in sorted(d.rglob("*")):
            if p.suffix.lower() not in (".cpp", ".h") or p.name in ("swat_symbols.h", "symbols.h", "smaa_luts.h", "shader_blob.h", "shader_src.h", "stubs.h", "handcuff_icon.h"):
                continue
            for i, ln in enumerate(p.read_text(errors="replace").splitlines(), 1):
                used |= set(re.findall(r"\bSWAT_[A-Z0-9_]+", ln))
                if '$0x' in ln:
                    continue   # GAS asm strings: macros cannot expand there
                for m in tok.finditer(ln):
                    v = int(m.group(), 16)
                    if 0x400000 <= v < 0x800000 and v not in LITERAL_ALLOWLIST \
                            and v not in defined_values \
                            and (p.name, v) not in LITERAL_ALLOWLIST_FILES:
                        literal_hits.append(f"{p.relative_to(ROOT)}:{i}: {m.group()}  {ln.strip()[:90]}")
    undef = sorted(used - defined)
    for u in undef:
        print(f"UNDEFINED SYMBOL: {u}")
        failures += 1
    for h in literal_hits:
        print(f"UNREGISTERED ADDRESS LITERAL: {h}")
        failures += 1
    if not args.quiet:
        print(f"symbol audit: {len(used)} SWAT_* names used, {len(defined)} defined, {len(literal_hits)} stray literals")
    if failures:
        print(f"verify_hooks: {failures} FAILURE(S)")
        return 1
    print("verify_hooks: OK")
    return 0

if __name__ == "__main__":
    sys.exit(main())
