#!/usr/bin/env python3
"""Emit notes + registry blocks for a sweep batch from a names JSON.

Usage:
  python3 tools/batch_emit.py names.json            # print both blocks
  python3 tools/batch_emit.py names.json --write    # edit notes + symbols in place
  options: --batch N --title "short title" --family ai

--family picks the registry family file under shared/symbols/ that new
symbols are inserted into (default: misc). Rename mode searches all of them.

names.json:
{
  "batch": 94,
  "title": "audio tail + dsound kit",
  "functions": [
    {"addr": "0x4f77d0", "name": "SWAT_FN_FN_4F77D0", "comment": "fn (1681, 5 params, tentative)"},
    ...
  ],
  "notes": "optional extra markdown bullets appended after the heading"
}

Without --batch/--title the values from the JSON are used.
"""

import json
import pathlib
import re
import sys

import swat_syms

ROOT = pathlib.Path(__file__).resolve().parent.parent
NOTES = ROOT / "notes" / "re" / "catalog" / "swat-exe-functions.md"
SYMBOLS_DIR = ROOT / "shared" / "symbols"
NOTES_ANCHOR = "## Patterns worth remembering"
DECL = re.compile(r"^static const uintptr_t (\w+) = ")


def load(path):
    data = json.loads(pathlib.Path(path).read_text())
    listed = {int(f["addr"], 16) for f in data["functions"]}
    plan = data.get("plan")
    auto = data.get("auto")
    planned = []
    if plan and auto:
        planned = json.loads(pathlib.Path(plan).read_text(encoding="utf-8-sig"))["rea"]
    elif auto and data.get("auto_file"):
        src = json.loads(pathlib.Path(data["auto_file"]).read_text(encoding="utf-8-sig"))
        planned = src[data.get("auto_key", "range1")]
    elif auto and data.get("auto_list"):
        planned = data["auto_list"]
    if auto:
        for a in planned:
            if int(a, 16) not in listed:
                data["functions"].append(
                    {"addr": a, "name": auto + a[2:].upper(), "comment": ""}
                )
    skip = {int(a, 16) for a in data.get("skip", [])}
    if skip:
        data["functions"] = [f for f in data["functions"] if int(f["addr"], 16) not in skip]
    fns = []
    for f in data["functions"]:
        fns.append((int(f["addr"], 16), f["addr"].lower(), f["name"], f.get("comment", "")))
    fns.sort()
    return data, fns


def notes_block(data, fns):
    batch = data.get("batch", "?")
    title = data.get("title", "")
    lines = ["## Batch %s — %s" % (batch, title), ""]
    for _, addr, name, comment in fns:
        lines.append("- `%s` %s%s" % (addr, name, (" — " + comment) if comment else ""))
    extra = data.get("notes", "").strip()
    if extra:
        lines.append("")
        lines.append(extra)
    lines.append("")
    return "\n".join(lines)


def symbols_block(fns):
    width = max((len(n) for _, _, n, _ in fns), default=0)
    lines = []
    for _, addr, name, comment in fns:
        decl = "static const uintptr_t %s = %s;" % (name, addr)
        lines.append("%-*s // %s" % (len(decl) + 1, decl, comment))
    return "\n".join(lines)


def write_in(block, path, anchor):
    text = path.read_text(encoding="utf-8")
    if anchor not in text:
        raise SystemExit("anchor not found in %s" % path)
    path.write_text(text.replace(anchor, block + "\n" + anchor, 1),
                    encoding="utf-8", newline="\n")


def insert_symbols(fns, family):
    """Insert the batch's declarations into shared/symbols/<family>.h by address."""
    path = SYMBOLS_DIR / (family if family.endswith(".h") else family + ".h")
    if not path.exists():
        raise SystemExit("unknown family %r: %s does not exist" % (family, path))
    resolved = swat_syms.load_symbols()[2]
    lines = path.read_text(encoding="utf-8").splitlines()
    decl_idx = [i for i, ln in enumerate(lines) if DECL.match(ln)]
    prefix = lines[:decl_idx[0]]
    suffix = lines[decl_idx[-1] + 1:]
    decls = [(resolved[DECL.match(lines[i]).group(1)], lines[i]) for i in decl_idx]
    for addr, addr_s, name, comment in sorted(fns):
        decl = "static const uintptr_t %s = %s;" % (name, addr_s)
        if comment:
            decl += "  // " + comment
        a = addr
        pos = len(decls)
        for j, (exist, _) in enumerate(decls):
            if exist > a:
                pos = j
                break
        decls.insert(pos, (a, decl))
    out = prefix + [ln for _, ln in decls] + suffix
    path.write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")


def rename_symbols(fns):
    """Rename the declaration at each address in whichever family file holds it."""
    texts = {p: p.read_text(encoding="utf-8") for p in swat_syms.registry_files()}
    for _, addr, name, _comment in fns:
        pat = re.compile(r"(static const uintptr_t )(\w+)( = %s;)" % re.escape(addr))
        hits = 0
        for p, text in texts.items():
            lines = text.split("\n")
            for i, ln in enumerate(lines):
                if pat.search(ln):
                    lines[i] = pat.sub(lambda m: m.group(1) + name + m.group(3), ln, count=1)
                    hits += 1
            texts[p] = "\n".join(lines)
        if hits != 1:
            raise SystemExit("rename: expected exactly 1 line for %s, found %d" % (addr, hits))
    for p, text in texts.items():
        p.write_text(text, encoding="utf-8", newline="\n")


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    data, fns = load(argv[1])
    if "--batch" in argv:
        data["batch"] = argv[argv.index("--batch") + 1]
    if "--title" in argv:
        data["title"] = argv[argv.index("--title") + 1]
    family = argv[argv.index("--family") + 1] if "--family" in argv else "misc"
    nb = notes_block(data, fns)
    if data.get("rename"):
        sb = "(rename mode: %d entries replaced in place)" % len(fns)
    else:
        sb = symbols_block(fns)
    if "--write" in argv:
        write_in(nb, NOTES, NOTES_ANCHOR)
        if data.get("rename"):
            rename_symbols(fns)
            print("wrote notes section (%d fns) and renamed %d entries" % (len(fns), len(fns)))
            return 0
        insert_symbols(fns, family)
        print("wrote notes section (%d fns) and registry entries in %s" % (len(fns), family))
    else:
        print("===== NOTES =====")
        print(nb)
        print("===== SYMBOLS =====")
        print(sb)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
