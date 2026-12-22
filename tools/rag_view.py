"""Render harness frame dumps to a PNG strip (side view), viewable like strip.py but without matplotlib.
Usage: python tools\rag_view.py <dir-with-sN.bin> [scenario ...]
"""
import re, struct, sys, pathlib
from PIL import Image, ImageDraw

ROOT = pathlib.Path(r"C:\Users\maxbe\Documents\swat3_qol")
harness = (ROOT / "ragdoll" / "tests" / "harness.cpp").read_text(encoding="utf-8", errors="replace")
parents = [int(m.group(2)) for m in re.finditer(r'\{"([^"]+)",\s*(-?\d+),', harness)]
print("bones:", len(parents), "parents sample:", parents[:6])

d = pathlib.Path(sys.argv[1])
scen = [int(s) for s in sys.argv[2:]] or [0, 1, 3]
names = {0: "dies", 1: "shot in the chest", 3: "near a box"}

CW, CH = 160, 160          # cell size
COLS = 12
rows = []
for s in scen:
    f = d / f"s{s}.bin"
    if not f.exists():
        f = d / f"s{s}_new.bin"
    raw = f.read_bytes()
    nframes = len(raw) // (37 * 12)
    frames = list(range(16, min(nframes, 16 + COLS * 10), 10))   # every 10th frame
    rows.append((f"{names.get(s, s)} ({f.name})", raw, frames))

img = Image.new("RGB", (COLS * CW, len(rows) * (CH + 14)), (24, 24, 28))
dr = ImageDraw.Draw(img)
for r, (label, raw, frames) in enumerate(rows):
    y0 = r * (CH + 14)
    dr.text((6, y0 + 2), label, fill=(230, 230, 230))
    for c, fi in enumerate(frames):
        pt = struct.unpack_from("<111f", raw, fi * 37 * 12)
        x0 = c * CW
        # side view: z horizontal, y vertical (as strip.py); fit to the cell
        zs = [pt[i * 3 + 2] for i in range(37)]
        ys = [pt[i * 3 + 1] for i in range(37)]
        cx = (min(zs) + max(zs)) / 2
        cy = (min(ys) + max(ys)) / 2
        sc = min((CW - 16) / max(20.0, max(zs) - min(zs)), (CH - 16) / max(20.0, max(ys) - min(ys)))
        def P(i):
            return (x0 + CW / 2 + (pt[i * 3 + 2] - cx) * sc, y0 + 14 + CH / 2 - (pt[i * 3 + 1] - cy) * sc)
        for i in range(1, 37):
            p = parents[i] if i < len(parents) else -1
            if p < 0:
                continue
            dr.line([P(i), P(p)], fill=(200, 210, 220), width=2)
        for i in range(37):
            x, y = P(i)
            dr.ellipse([x - 1.5, y - 1.5, x + 1.5, y + 1.5], fill=(255, 210, 90))
        dr.text((x0 + 3, y0 + CH + 1), f"{(fi - 16) / 60:.1f}s", fill=(150, 150, 150))
out = d / "rag_view.png"
img.save(out)
print("wrote", out)
