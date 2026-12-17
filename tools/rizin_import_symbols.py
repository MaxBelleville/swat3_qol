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
For rename batches against a copy of the previous named project, the delta
fast path applies only the batch's symbols (one rizin load instead of ~36):
  python3 tools/rizin_import_symbols.py --apply-delta <project.rzdb> <swat.exe> <names.json>
  (drives the bundled rizin.exe in chunks; each chunk ends with `Ps` to save
  the project - Rizin 0.8 does not auto-save on quit, and `-i` scripts run
  before a `-p` project loads, hence the -c chunking)
or inside Cutter: run the same commands from its console, then save.
"""
import json, pathlib, re, shutil, subprocess, sys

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


def _run_chunks(project, exe, rizin, lines):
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


def apply(project, exe, rizin):
    vals, comments, syms = load_symbols()
    lines = build_lines(vals, comments, syms)
    return _run_chunks(project, exe, rizin, lines)


def apply_delta(project, exe, rizin, names_path):
    """Apply only the symbols listed in a batch names JSON.

    Valid when `project` is a copy of the previous named project (which
    already has every other symbol applied): one rizin load+save instead
    of ~36. Each entry is checked against the header before applying."""
    vals, comments, syms = load_symbols()
    data = json.loads(pathlib.Path(names_path).read_text(encoding="utf-8-sig"))
    lines = ["e scr.color=false"]
    for f in data["functions"]:
        name, addr = f["name"], int(f["addr"], 16)
        if syms.get(name) != addr:
            raise SystemExit(
                f"delta: {name} = {f['addr']} does not match header "
                f"(header: 0x{syms.get(name, 0):x}) - regenerate the header first"
            )
        lines.append(f"s 0x{addr:x}; afr {name}")
        c = re.sub(r"[;`$~#?!*\"'<>{}|&@()\[\]]", " ",
                   f.get("comment") or comments.get(name, ""))[:80].strip()
        if c:
            lines.append(f"CC {c} @ 0x{addr:x}")
        size = 4 if name.startswith("SWAT_G_") else 1
        lines.append(f"f+ {name} {size} @ 0x{addr:x}")
    print(f"delta: {len(data['functions'])} symbols, {len(lines)} lines")
    return _run_chunks(project, exe, rizin, lines)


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


def _find_rizin():
    rizin = r"C:\Users\maxbe\Tools\Cutter-2.4.1\rizin.exe"
    if not pathlib.Path(rizin).exists():
        rizin = shutil.which("rizin") or "rizin"
    return rizin


def main():
    if "--apply-delta" in sys.argv:
        i = sys.argv.index("--apply-delta")
        project, exe, names_path = sys.argv[i + 1], sys.argv[i + 2], sys.argv[i + 3]
        sys.exit(apply_delta(project, exe, _find_rizin(), names_path))
    if "--apply" in sys.argv:
        i = sys.argv.index("--apply")
        project, exe = sys.argv[i + 1], sys.argv[i + 2]
        sys.exit(apply(project, exe, _find_rizin()))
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
