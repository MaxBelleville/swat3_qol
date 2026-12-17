#!/usr/bin/env python3
"""Emit notes + registry blocks for a sweep batch from a names JSON.

Usage:
  python3 tools/batch_emit.py names.json            # print both blocks
  python3 tools/batch_emit.py names.json --write    # edit notes + symbols in place
  options: --batch N --title "short title"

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
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
NOTES = ROOT / "notes" / "swat-exe-functions.md"
SYMBOLS = ROOT / "shared" / "swat_symbols.h"
NOTES_ANCHOR = "## Patterns worth remembering"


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


def write_in(block, path, anchor, after_anchor):
    text = path.read_text(encoding="utf-8")
    if after_anchor:
        idx = text.rfind(anchor)
        if idx < 0:
            raise SystemExit("anchor not found in %s" % path)
        end = text.find("\n", idx)
        new = text[: end + 1] + block + "\n" + text[end + 1:]
    else:
        if anchor not in text:
            raise SystemExit("anchor not found in %s" % path)
        new = text.replace(anchor, block + "\n" + anchor, 1)
    path.write_text(new, encoding="utf-8", newline="\n")


def rename_in(text, fns):
    import re as _re

    lines = text.split("\n")
    for _, addr, name, _comment in fns:
        pat = _re.compile(
            r"(static const uintptr_t )(\w+)( = %s;)" % _re.escape(addr)
        )
        hits = [i for i, ln in enumerate(lines) if pat.search(ln)]
        if len(hits) != 1:
            raise SystemExit(
                "rename: expected exactly 1 line for %s, found %d" % (addr, len(hits))
            )
        i = hits[0]
        lines[i] = pat.sub(lambda m: m.group(1) + name + m.group(3), lines[i], count=1)
    return "\n".join(lines)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    data, fns = load(argv[1])
    if "--batch" in argv:
        data["batch"] = argv[argv.index("--batch") + 1]
    if "--title" in argv:
        data["title"] = argv[argv.index("--title") + 1]
    nb = notes_block(data, fns)
    if data.get("rename"):
        sb = "(rename mode: %d entries replaced in place)" % len(fns)
    else:
        sb = symbols_block(fns)
    if "--write" in argv:
        write_in(nb, NOTES, NOTES_ANCHOR, False)
        if data.get("rename"):
            text = SYMBOLS.read_text(encoding="utf-8")
            SYMBOLS.write_text(rename_in(text, fns), encoding="utf-8", newline="\n")
            print("wrote notes section (%d fns) and renamed %d entries" % (len(fns), len(fns)))
            return 0
        last = None
        for line in SYMBOLS.read_text(encoding="utf-8").splitlines():
            if line.startswith("static const uintptr_t"):
                last = line
        if last is None:
            raise SystemExit("no registry anchor in %s" % SYMBOLS)
        write_in(sb, SYMBOLS, last, True)
        print("wrote notes section (%d fns) and registry block" % len(fns))
    else:
        print("===== NOTES =====")
        print(nb)
        print("===== SYMBOLS =====")
        print(sb)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
