#!/usr/bin/env python3
"""Generate a Rizin/Cutter command script applying every symbol from
shared/swat_symbols.h as a name in a Rizin project (e.g. swat.exe.rzdb).

SWAT_FN_* symbols rename the analyzed function at their address
(`s <addr>; afr <name>`); every symbol also gets a flag (`f+ <name> ...`),
which covers globals, patch sites, vtables and strings, and gives aliases
(a second SWAT_FN_* name for the same address) a home.

Usage:
  python3 tools/rizin_import_symbols.py            # writes tools/rizin_import_symbols.rz
  python3 tools/rizin_import_symbols.py --stdout   # print instead of writing

Apply it headlessly against a project (copy it first if Cutter has it open):
  python3 tools/rizin_import_symbols.py --apply <project.rzdb> <swat.exe>
  (drives the bundled rizin.exe in chunks; each chunk ends with `Ps` to save
  the project - Rizin 0.8 does not auto-save on quit, and `-i` scripts run
  before a `-p` project loads, hence the -c chunking)
or inside Cutter: run the same commands from its console, then save.
"""
import pathlib, re, shutil, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HEADER = ROOT / "shared" / "swat_symbols.h"
OUT = ROOT / "tools" / "rizin_import_symbols.rz"


def load_symbols():
    text = HEADER.read_text()
    vals, comments = {}, {}
    for line in text.splitlines():
        m = re.search(r"static const uintptr_t (\w+) = ([^;]+);(.*)", line)
        if m:
            if m.group(1) in vals:
                raise SystemExit(
                    f"duplicate symbol in swat_symbols.h: {m.group(1)} "
                    f"({vals[m.group(1)]} vs {m.group(2).strip()}) - "
                    "rename one before generating the import script"
                )
            vals[m.group(1)] = m.group(2).strip()
            comments[m.group(1)] = m.group(3).strip().lstrip("/").strip()

    def resolve(name, seen=()):
        if name in seen:
            raise ValueError(f"symbol cycle: {name}")
        expr = vals[name]
        m = re.fullmatch(r"(0x[0-9a-fA-F]+)", expr)
        if m:
            return int(expr, 16)
        m = re.fullmatch(r"(\w+)(?:\s*\+\s*(0x[0-9a-fA-F]+|\d+))?", expr)
        if m:
            base = resolve(m.group(1), seen + (name,))
            return base + (int(m.group(2), 0) if m.group(2) else 0)
        raise ValueError(f"cannot resolve {name} = {expr!r}")

    return vals, comments, {n: resolve(n) for n in vals}


def _run(rizin, project, exe, lines):
    cmds = "; ".join(lines) + "; Ps; q"
    r = subprocess.run([rizin, "-p", project, "-qc", cmds, "--", exe],
                       capture_output=True, text=True, timeout=600)
    return "ERROR" not in (r.stdout + r.stderr)


def apply(project, exe, rizin):
    vals, comments, syms = load_symbols()
    lines = build_lines(vals, comments, syms)
    # Chunk by joined length (Windows CreateProcess limit ~32k chars);
    # one load+`Ps` per chunk. Within a chunk, if the joined string fails
    # to parse, bisect by prefix to find and drop the offending line.
    chunks, cur, curlen = [], [], 0
    for ln in lines:
        if curlen + len(ln) + 2 > 20000 and cur:
            chunks.append(cur)
            cur, curlen = [], 0
        cur.append(ln)
        curlen += len(ln) + 2
    if cur:
        chunks.append(cur)
    applied = 0
    for chunk in chunks:
        while chunk and not _run(rizin, project, exe, chunk):
            lo, hi = 1, len(chunk)
            while lo < hi:
                mid = (lo + hi) // 2
                if _run(rizin, project, exe, chunk[:mid]):
                    lo = mid + 1
                else:
                    hi = mid
            bad = chunk[lo - 1]
            print(f"dropping unparseable line: {bad}")
            del chunk[lo - 1]
        applied += len(chunk)
        print(f"applied {applied}/{len(lines)}")
    print("done")
    r = subprocess.run([rizin, "-p", project, "-qc",
                        "afl~?SWAT; fl~?SWAT; afl~SWAT_FN_WORLD_TRACE; q", "--", exe],
                       capture_output=True, text=True, timeout=600)
    print("verify:\n" + r.stdout)
    return 0


def build_lines(vals, comments, syms):
    lines = ["e scr.color=false"]
    renamed_at = set()
    for name in vals:  # header order: primary alias first
        addr = syms[name]
        if name.startswith("SWAT_FN_") and addr not in renamed_at:
            lines.append(f"s 0x{addr:x}; afr {name}")
            renamed_at.add(addr)
            if comments.get(name):
                c = re.sub(r"[;`$~#?!*\"'<>{}|&@()\[\]]", " ", comments[name])[:80]
                lines.append(f"CC {c} @ 0x{addr:x}")
        size = 4 if name.startswith("SWAT_G_") else 1
        lines.append(f"f+ {name} {size} @ 0x{addr:x}")
    return lines


def main():
    if "--apply" in sys.argv:
        i = sys.argv.index("--apply")
        project, exe = sys.argv[i + 1], sys.argv[i + 2]
        rizin = r"C:\Users\maxbe\Tools\Cutter-2.4.1\rizin.exe"
        if not pathlib.Path(rizin).exists():
            rizin = shutil.which("rizin") or "rizin"
        sys.exit(apply(project, exe, rizin))
    vals, comments, syms = load_symbols()
    script = "\n".join(build_lines(vals, comments, syms)) + "\n"
    if "--stdout" in sys.argv:
        print(script, end="")
    else:
        OUT.write_text(script)
        fn = sum(1 for n in vals if n.startswith("SWAT_FN_"))
        print(f"wrote {OUT} ({len(vals)} symbols, {fn} SWAT_FN_*)")


if __name__ == "__main__":
    main()
