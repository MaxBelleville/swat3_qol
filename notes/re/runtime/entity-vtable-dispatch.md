# Entity vtable dispatch (started 2026-12-21)

Target swat.exe sha256 038bb1ee (REA/Ghidra 12.2). Goal: which methods run per
frame per entity type. Status: first static pass done; dispatch is runtime
computed, so the per-frame map needs a trace.

## Entity base

- Shared base init `FUN_004711E0` (id from an interned string, member from
  `DAT_006c3880`); every ctor starts with vptr `0x65D56C`, then installs its
  class vptr.
- `FUN_00471330` = GameEntity ctor: vptr `0x65F5F0`, `+8` word 0xFFFF,
  `+0xA` word 0xFFF, `+0xC` 0xFFF, AABB sentinels +/-1e8 at `+0x10..+0x3C`.
- `0x65F5F0` slot table (dwords; code up to ~0xE0, then float data):

```
0x0  476110  0x4  4713A0  0x8  4713E0  0xC  471420  0x10 471450  0x14 5CB1B0
0x18 409810  0x1C 585940  0x20 471550  0x24 4715E0  0x28 5A4770  0x2C 471670
0x30 5A4770  0x34 4714A0  0x38 5F0810  0x3C 4717D0  0x40 471810  0x44 471850
0x48 4716F0  0x4C 5A4770  0x50 409810  0x54 585940  0x58 471710  0x5C 471760
0x60 5A4770  0x64 471900  0x68 5A4770  0x6C 471910  0x70 476110  0x74 4717D0
0x78 471810  0x7C 471850  0x80 4716F0  0x84 5C9C10  0x88 409810  0x8C 585940
```

## Family ctors (Batch 51)

- `4716A0` -> vptr `0x65F628` (adds bytes `+0x10`/`+0x11`)
- `471780` -> vptr `0x65F660` (adds bytes `+0x10`/`+0x11`)
- `471930` -> vptr `0x65F698` (`+0x10`=0, `+0x14`=-1, `+0x18`=0, `+0x1C`=-1.0f,
  `+0x20`=now, `+0x24`=1, `+0x28`=0)
- `472A70` -> vptr `0x65E238` (`+0x10`=0, `+0x14`=0)
- `472BE0` -> `0x65F6D8`, `472CE0` -> `0x65F714`, `472EC0` -> `0x65F74C`
  (not read yet)

They are flat variants over `4711E0`, not a deep inheritance chain: best
vtable-vs-base alignments are shift -0x38 (48 shared slots) for `0x65F628`
(note `0x65F628 = 0x65F5F0 + 0x38`), but +3/+1/-14-with-13 for the others.
Each family vtable must be mapped on its own.

## Dispatch is runtime-computed

- The four entity-list iterators (`472830`/`472880`/`4728D0`/`472920`) have no
  direct call sites and no stored-pointer references in the binary.
- The light class methods (`0x6659FC`) likewise have zero direct callers.
- `57A2D0` (scene update) is only a mode reset plus an indirect call.

=> The per-frame per-type dispatch goes through computed pointers, so static
xrefs cannot name the methods that run. Next step: arm the vtable entries (and
the four iterators) in an ASI trace run; the entity lists and the wrapper
`+0x34` game object give the runtime object to log.
