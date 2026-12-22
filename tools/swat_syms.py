#!/usr/bin/env python3
"""Single loader for the SWAT address registry (shared/symbols/*.h).

Every tool that needs the registry goes through this module, so the file
layout lives in exactly one place. The umbrella shared/swat_symbols.h is
read first and its family includes followed in order.
"""
import bisect
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
UMBRELLA = ROOT / "shared" / "swat_symbols.h"

_DEF = re.compile(r"^static const uintptr_t (\w+) = ([^;]+);(?:\s*//\s?(.*))?$")
_INCLUDE = re.compile(r'^#include\s+"([^"]+)"', re.M)


def registry_files(umbrella=UMBRELLA):
    """The umbrella plus every local header it includes, in include order."""
    umbrella = pathlib.Path(umbrella)
    files = [umbrella]
    text = umbrella.read_text(encoding="utf-8")
    for m in _INCLUDE.finditer(text):
        p = umbrella.parent / m.group(1)
        if p.exists():
            files.append(p)
    return files


def iter_defs(files=None):
    """Yield (name, expr, comment, path, line) for every registry definition."""
    for path in files or registry_files():
        for i, ln in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            m = _DEF.match(ln)
            if m:
                yield m.group(1), m.group(2).strip(), (m.group(3) or "").strip(), path, i


def load_symbols(files=None):
    """Return (vals, comments, resolved) for the whole registry.

    vals maps name -> expression text, comments name -> trailing comment and
    resolved name -> absolute address. Aborts on duplicate names.
    """
    vals, comments = {}, {}
    for name, expr, comment, path, line in iter_defs(files):
        if name in vals:
            raise SystemExit(
                f"duplicate symbol {name} ({vals[name]} vs {expr}) at {path}:{line} - "
                "rename one")
        vals[name] = expr
        comments[name] = comment

    def resolve(name, seen=()):
        if name in seen:
            raise ValueError(f"symbol cycle: {name}")
        expr = vals[name]
        m = re.fullmatch(r"(0x[0-9a-fA-F]+)", expr)
        if m:
            return int(expr, 16)
        m = re.fullmatch(r"(\w+)(?:\s*\+\s*(0x[0-9a-fA-F]+|\d+))?", expr)
        if m and m.group(1) in vals:
            base = resolve(m.group(1), seen + (name,))
            return base + (int(m.group(2), 0) if m.group(2) else 0)
        raise ValueError(f"cannot resolve {name} = {expr!r}")

    return vals, comments, {n: resolve(n) for n in vals}


def address_table(resolved=None):
    """Sorted (addresses, names) pair for resolve()."""
    if resolved is None:
        resolved = load_symbols()[2]
    pairs = sorted(resolved.items(), key=lambda kv: (kv[1], kv[0]))
    return [p[1] for p in pairs], [p[0] for p in pairs]


def resolve(table, va):
    """Nearest symbol at or below va, formatted NAME+0xOFFSET."""
    addrs, names = table
    i = bisect.bisect_right(addrs, va) - 1
    if i < 0:
        return "0x%08X" % va
    return "%s+0x%X" % (names[i], va - addrs[i])
