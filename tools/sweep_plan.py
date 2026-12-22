#!/usr/bin/env python3
"""Fast-pass planner for the address-order swat.exe sweep.

Usage:
  python3 tools/sweep_plan.py plan   <project.rzdb> <swat.exe> <start> <end>
  python3 tools/sweep_plan.py record <project.rzdb> <swat.exe> <start> <end>
  python3 tools/sweep_plan.py record-names <project.rzdb> <swat.exe> <names.json>
    (fast path for rename batches: hash only the listed addresses)

`plan` lists the functions in [start,end) via rizin `aflj`, pulls each
unnamed function's bytes (`pxj`), then:
  - classifies trivial stubs (thunks, pure getters/setters, ret-only,
    ret-constants, xor-eax-ret) from the byte patterns,
  - hashes every function and marks byte-identical repeats of functions
    already in tools/known_hashes.json as `dup` (no REA needed),
  - leaves everything else in the `rea` list for Ghidra decompilation.

`record` stores the hash of every already-named SWAT_FN_* function in the
range into tools/known_hashes.json, so later ranges can reuse them.
Run it on the freshly applied project after each batch.

Exit code 0 on success. The plan is printed as JSON to stdout.
"""

import hashlib
import json
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HASHDB = ROOT / "tools" / "known_hashes.json"


def find_rizin():
    rizin = r"C:\Users\maxbe\Tools\Cutter-2.4.1\rizin.exe"
    if not pathlib.Path(rizin).exists():
        rizin = shutil.which("rizin") or "rizin"
    return rizin


def _run_rz(rizin, project, exe, cmds):
    r = subprocess.run(
        [rizin, "-p", project, "-qc", cmds, "--", exe],
        capture_output=True,
        text=True,
    )
    return r.stdout


def _json_arrays(text):
    """Split concatenated JSON arrays from command output."""
    arrays = []
    i = 0
    while i < len(text):
        if text[i] == "[":
            depth = 0
            start = i
            while i < len(text):
                if text[i] == "[":
                    depth += 1
                elif text[i] == "]":
                    depth -= 1
                    if depth == 0:
                        arrays.append(text[start:i + 1])
                        i += 1
                        break
                i += 1
        else:
            i += 1
    return arrays


def _load_functions(rizin, project, exe, start, end):
    raw = _run_rz(rizin, project, exe, "aflj; q")
    arrays = _json_arrays(raw)
    if not arrays:
        return []
    fns = json.loads(arrays[0])
    rows = [f for f in fns if start <= f["offset"] < end]
    rows.sort(key=lambda f: f["offset"])
    return rows


def _load_bytes(rizin, project, exe, rows, chunk=200):
    out = {}
    for i in range(0, len(rows), chunk):
        part = rows[i:i + chunk]
        cmds = "; ".join("pxj %d @ %d" % (f["size"], f["offset"]) for f in part) + "; q"
        raw = _run_rz(rizin, project, exe, cmds)
        arrays = _json_arrays(raw)
        for f, arr in zip(part, arrays):
            out[f["offset"]] = bytes(json.loads(arr))
    return out


def _classify(addr, data, size):
    n = len(data)
    if n >= 5 and data[0] == 0xE9 and size == 5:
        tgt = addr + 5 + int.from_bytes(data[1:5], "little", signed=True)
        return ("thunk", hex(tgt))
    if n >= 2 and data[0] == 0xEB and size == 2:
        tgt = addr + 2 + int.from_bytes(data[1:2], "little", signed=True)
        return ("thunk", hex(tgt))
    if 1 <= n <= 3 and data[0] in (0xC3, 0xC2):
        return ("nullsub", "")
    if n >= 3 and data[:2] in (b"\x33\xc0", b"\x31\xc0") and data[2] == 0xC3:
        return ("ret0", "")
    if n >= 3 and data[0] == 0x8B and data[1] == 0x01 and data[2] == 0xC3:
        return ("getter", "0x0")
    if n >= 4 and data[0] == 0x8B and data[1] == 0x41 and data[3] == 0xC3:
        return ("getter", "0x%x" % data[2])
    if n >= 5 and data[:4] == b"\x8b\x44\x24\x04" and data[4] == 0xC3:
        return ("getter", "arg0")
    if n >= 3 and data[0] == 0x89 and data[1] == 0x01 and data[2] == 0xC3:
        return ("setter", "0x0")
    if n >= 4 and data[0] == 0x89 and data[1] == 0x41 and data[3] == 0xC3:
        return ("setter", "0x%x" % data[2])
    if n >= 8 and data[0] == 0xC7 and data[1] == 0x41 and data[7] == 0xC3:
        return ("setter", "0x%x" % data[2])
    if n >= 6 and data[0] == 0xB8 and data[5] == 0xC3:
        return ("retconst", hex(int.from_bytes(data[1:5], "little")))
    return ("rea", "")


def _ours(name):
    # Legacy SWAT_FN_* names, plus bare descriptive uppercase names
    # (new naming policy: no SWAT_FN_ prefix on new function names).
    if name.startswith("SWAT_FN_"):
        return True
    return bool(re.fullmatch(r"[A-Z][A-Z0-9_]*", name))


def _hash_db():
    if HASHDB.exists():
        return json.loads(HASHDB.read_text())
    return {}


def plan(project, exe, start, end):
    rizin = find_rizin()
    rows = _load_functions(rizin, project, exe, start, end)
    named = [f for f in rows if _ours(f["name"])]
    library = [f for f in rows if f["name"].startswith(("flirt.", "sym.imp.", "imp."))]
    unnamed = [f for f in rows if f not in named and f not in library]
    data = _load_bytes(rizin, project, exe, unnamed) if unnamed else {}
    db = _hash_db()
    result = {
        "range": [hex(start), hex(end)],
        "total": len(rows),
        "named": len(named),
        "library": [hex(f["offset"]) for f in library],
        "trivial": [],
        "dup": [],
        "rea": [],
    }
    for f in unnamed:
        addr = f["offset"]
        buf = data.get(addr, b"")
        digest = hashlib.md5(buf).hexdigest()
        kind, info = _classify(addr, buf, f["size"])
        if kind != "rea":
            result["trivial"].append({"addr": hex(addr), "kind": kind, "info": info})
        elif digest in db:
            result["dup"].append({"addr": hex(addr), "of": db[digest]["addr"], "name": db[digest]["name"]})
        else:
            result["rea"].append(hex(addr))
    print(json.dumps(result, indent=1))
    return 0


def record(project, exe, start, end):
    rizin = find_rizin()
    rows = _load_functions(rizin, project, exe, start, end)
    named = [f for f in rows if _ours(f["name"])]
    data = _load_bytes(rizin, project, exe, named) if named else {}
    db = _hash_db()
    added = 0
    for f in named:
        buf = data.get(f["offset"], b"")
        if not buf:
            continue
        digest = hashlib.md5(buf).hexdigest()
        if digest not in db:
            added += 1
        db[digest] = {"addr": hex(f["offset"]), "name": f["name"]}
    HASHDB.write_text(json.dumps(db, indent=0, sort_keys=True))
    print("recorded %d functions (%d new hashes, %d total)" % (len(named), added, len(db)))
    return 0


def record_names(project, exe, names_path):
    """Targeted record: re-hash only the addresses in a batch names JSON.

    For rename batches the full-range record re-loads the rizin project
    once per 200 functions just to re-hash unchanged bytes; this does one
    aflj load plus one pxj chunk for the listed addresses only."""
    rizin = find_rizin()
    wanted = {
        int(f["addr"], 16)
        for f in json.loads(pathlib.Path(names_path).read_text(encoding="utf-8-sig"))["functions"]
    }
    rows = _load_functions(rizin, project, exe, 0, 0x80000000)
    rows = [f for f in rows if f["offset"] in wanted and _ours(f["name"])]
    data = _load_bytes(rizin, project, exe, rows) if rows else {}
    db = _hash_db()
    added = 0
    for f in rows:
        buf = data.get(f["offset"], b"")
        if not buf:
            continue
        digest = hashlib.md5(buf).hexdigest()
        if digest not in db:
            added += 1
        db[digest] = {"addr": hex(f["offset"]), "name": f["name"]}
    HASHDB.write_text(json.dumps(db, indent=0, sort_keys=True))
    missing = sorted(wanted - {f["offset"] for f in rows})
    print("record-names %d functions (%d new hashes, %d total)" % (len(rows), added, len(db)))
    if missing:
        print("not in project functions (skipped, as full record would): "
              + ", ".join(hex(a) for a in missing))
    return 0


def main(argv):
    if len(argv) >= 2 and argv[1] == "record-names":
        if len(argv) != 5:
            print(__doc__)
            return 2
        return record_names(argv[2], argv[3], argv[4])
    if len(argv) != 6 or argv[1] not in ("plan", "record"):
        print(__doc__)
        return 2
    mode, project, exe, start, end = argv[1:6]
    start, end = int(start, 16), int(end, 16)
    if mode == "plan":
        return plan(project, exe, start, end)
    return record(project, exe, start, end)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
