#!/usr/bin/env python3
"""Summarize an ASITrace-HHMMSS.log: per target, hit count, distinct
return addresses (symbolized), and a sample of the first hit's registers/args.

Usage:
  python3 tools/trace_report.py <trace.log>
"""
import argparse
import pathlib
import sys

import swat_syms

ROOT = pathlib.Path(__file__).resolve().parent.parent


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    args = ap.parse_args(argv[1:])
    sym = swat_syms.address_table()

    targets = {}
    order = []
    for line in pathlib.Path(args.log).read_text(encoding="utf-8", errors="replace").splitlines():
        if not line.startswith("T "):
            continue
        f = line.split()
        g = dict(zip(f[0::2], f[1::2])) if len(f) % 2 == 0 else {}
        t = int(g.get("T", "0"), 16)
        r = int(g.get("R", "0"), 16)
        ent = targets.get(t)
        if ent is None:
            ent = targets[t] = {"hits": 0, "ret": {}, "first": line}
            order.append(t)
        ent["hits"] += 1
        ent["ret"][r] = ent["ret"].get(r, 0) + 1

    total = sum(e["hits"] for e in targets.values())
    print("%d hits across %d targets" % (total, len(targets)))
    for t in order:
        e = targets[t]
        print("\nTARGET %08X  %s   (%d hits)" % (t, swat_syms.resolve(sym, t), e["hits"]))
        for r, n in sorted(e["ret"].items(), key=lambda kv: -kv[1]):
            print("   from %08X  %-55s x%d" % (r, swat_syms.resolve(sym, r), n))
        ff = e["first"].split()
        fg = dict(zip(ff[0::2], ff[1::2]))
        chain = [fg[k] for k in ("C1", "C2", "C3") if fg.get(k)]
        if chain:
            print("   chain: " + " <- ".join("%s %s" % (x, swat_syms.resolve(sym, int(x, 16))) for x in chain))
        print("   first: %s" % e["first"])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
