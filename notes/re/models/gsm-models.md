# GSM/GSA model and animation loading

Sources: furrycat's format documentation (`swat3.furrycat.net/gsm/gsm.html`,
`gsa.html`) and the gsmhacking 3.1.51 C source (local copy), cross-checked
against REA/Ghidra decompilation of `swat_original.exe`
(sha256 `038bb1ee...b7737`) on 2026-12-24, plus a header parse of the
shipped sample `Tools\3DMaxPlugins\SWT_LGT_HIGH.GSM` (spec matches:
magic, version 4.5, one 52-bone "SwatGuy" skeleton). Static analysis
only — no runtime observation this session.

GSM = GSkinMesh (character/weapon models), GSA = GSkinAnimation.
Both are sequential little-endian section streams with short counts
— no chunk tags, no extensibility markers. The game reads them
through the file-manager stream interface (vtable +0x14 = read).

## GSM loader: SWAT_FN_GSM_LOAD

Fills a model object (fields below) from a stream; returns nonzero
on success, 0 with an error report on any short read. Sole observed
reference is a wrapper site at 0x57797e; the loader itself is
dispatched indirectly (vtable/thunk), so its upstream caller is not
in the static inventory.

1. **Magic** (16 bytes, compared 4 dwords at a time): accepted
   values are SWAT_G_GSM_MAGIC_ALT (0x665af8 — a second GUID-style
   magic sharing the `...0020afe636ee` tail; format identity
   unresolved) and SWAT_G_GSM_MAGIC. Neither → fail silently.
2. **Version** (one short, minor|major<<8): must be 0x403..0x405.
   Older → SWAT_STR_GSM_LOAD_ERROR; newer →
   SWAT_STR_GSM_TOO_NEW ("more recent than the executable").
   (Version read observed on the GSM-magic path; the alternate
   magic path's version handling is muddy in the decompile.)
3. Allocates the 0xa0 skeleton holder via
   SWAT_FN_SKELETON_RESOURCE_CTOR (name "default"…) → model+0x64,
   then **skeleton parse** (below).
4. Sections, counts as shorts, each allocating `count * stride`
   (stride in bytes) and reading field-by-field with a hard fail
   on any short read:

| file section | count → | array → | record (file = memory) |
|---|---|---|---|
| vertex→bone assignments | +0x68 | +0x6c | 8 B: 4 shorts (bone, first, num, pad) |
| vertex positions | +0x38 | +0x3c | 12 B: 3 floats |
| blended positions header | +0x40 (short) | +0x44 dword, +0x48 blob | 4-byte header then one raw block read (see below) |
| texture coords | +0x4c | +0x50 | 8 B: 2 floats (U,V; V pre-inverted by exporter) |
| effective vertices | +0x30 | +0x34 | 8 B: 4 shorts (texCoord, position, sharedList, hitDetect RGB15) |
| triangles | +0x54 | +0x58 | 8 B: 3 short indices + pad |
| triangle groups | +0x5c | +0x60 | 8 B: material id, first tri, tri count, pad |
| shared triangle lists | +0x74 (int, in shorts) | +0x70 | raw short stream, length*2 bytes |
| textures | +0x7c | +0x78 (ptrs) | len short + path; basename after last `\` only (no `/` handling); lookup via FUN_0055f8f0→FUN_0055fc00 |
| materials | +0x84 | +0x80 (ptrs to 0x38 objs) | SWAT_FN_GSM_MATERIAL_PARSE each |
| grips | +0x8c | +0x88 (ptrs to 0x54 objs) | SWAT_FN_GSM_GRIP_PARSE each |
| grippers | +0x94 | +0x90 (ptrs to 0x54 objs) | same parser; array allocated count*4+4 (grips: count*4) |

Blended positions: the loader does **not** parse entries. It reads
the 4-byte header (first blended index short + count int, per the
spec) into +0x44 and bulk-reads that many bytes into +0x48.
Blending is resolved later, at deform time (SWAT_FN_SKIN_UPDATE
already documented as doing per-bone vertex transform with group
blend). The spec's "assignments shortfall + 0xEEEE marker" case is
not special-cased in the loader — counts are taken at face value.

After materials: every triangle group's material id is checked
against the material count; out-of-range logs
SWAT_STR_SKIN_MATERIAL_INDEX but loading continues. At the end the
materials array is published to SWAT_G_SKIN_MATERIALS_PTR and the
triangle groups are qsorted by first-triangle
(SWAT_FN_GSM_GROUP_CMP at 0x577860). Returns 1.

## Skeleton parse: SWAT_FN_GSM_SKELETON_PARSE (shared GSM/GSA)

Reads skeleton count, then per skeleton: id short, name len+name
into 0x82-byte records at holder+0x94 (name inline, truncated).
Then bone count, and per bone (0x94-byte records at holder+0x50 —
the stride SWAT_FN_SKIN_UPDATE also uses): id short, name
len+name (stack buffer 332 chars, truncated copy), link short,
position (3 floats), quaternion (4 floats). Matrices are composed
with SWAT_FN_MATRIX_FROM_POS_QUAT: a local matrix at record+0x48
and copies at +0x6c (bind) / +0x78; root bones (link −1) get zeroed
parent fields at +0x88 instead of the parent's bind copy. Exact
bone field offsets beyond stride and the matrix slots are muddy in
the decompile (register/stack aliasing) — spec-level layout is in
the furrycat doc. Ends by setting holder+0x88 = 1 and calling
SWAT_FN_RESOURCE_MARK_OPEN (state=1). The holder ctor
(SWAT_FN_SKELETON_RESOURCE_CTOR, vtable SWAT_VT_SKELETON_RESOURCE)
can also clone name+bones from an existing holder.

## Materials and grips

`SWAT_FN_GSM_MATERIAL_PARSE` (0x38-byte objects): material id
short (read, not obviously stored), name len+name, map count;
per map: type short + texture id short — **only the first map is
kept** (texture ptr → +0x20, type → +0x24 if ≠ 0xffff); later maps
are read and dropped. Then float triples: the diffuse/ambient
colors are scaled ×255 (via FUN_0046b050 float→int) and packed
RGB into +0x2c; further floats (specular, ambient, opacity
falloff → `__ftol` → +0x30, one two-sided byte, self-illum /
shininess / shine-strength) follow the spec order. Field-level
attribution beyond +0x20/+0x24/+0x2c/+0x30 is approximate —
the decompile's stack aliasing is heavy here.

`SWAT_FN_GSM_GRIP_PARSE`: name len+name (buffer at object+0xc,
0x54-byte objects), 12 floats (0x30 bytes: 3×4 matrix + position)
stored verbatim, bone id short last. Grips and grippers use the
identical parser; grip↔gripper matching is by name at runtime
(not traced this session).

## GSA loader: SWAT_FN_GSA_LOAD

Magic SWAT_G_GSA_MAGIC + version word 0x401..0x402 (else the GSA
error strings). Then: three shorts read and discarded (the
framerate block — consistent with the doc's "game always plays at
10 fps"); skeleton holder allocated and parsed with the shared
parser, but only the bone count is kept (animation object +0x3a)
and the holder is destroyed at the end of load. For v4.2
(version > 0x400): an extra counted block is read raw into
+0x44/+0x48 via FUN_005736f0 (role unresolved — possibly an event
name table; see open questions).

Animated-bone list: count short → +0x38, ids raw into +0x3c, and a
bone→index map built at +0x40 (0xffff = not animated). Count 0
means all bones animated (bones-per-frame = skeleton bone count),
matching the spec.

Frames: count → +0x30; records of 0x2c bytes in an array with the
count dword at base−4 (vector-style). Per frame
(`SWAT_FN_GSA_FRAME_PARSE`): origin position (3 floats → record
+0x18), origin quaternion (4 floats → +0x08), root-bone offset
records (3 floats each, count from FUN_005736f0 — unresolved),
then one quaternion (0x10) per animated bone into the frame's
bone array. For v4.2: event count short, then per event a name
length (≤ 0x12a = 298 enforced) + name string passed to
FUN_0055a3b0 (event registration/dispatch helper; playback-time
consumption not traced). Any short read → 0x80004005.

## Runtime consumers already known

- SWAT_FN_SKIN_UPDATE (0x5744c0): forward-kinematics skin deform —
  per-bone vertex transform at bone stride 0x94, blended-position
  resolution, surface blit. It consumes exactly the arrays above.
- SWAT_FN_SKELETON_FK (0x573bb0): FK matrix stack writing bone
  world matrices (bone+0x18).

## Implications for a future format patch (not built)

- There is no chunk extensibility: a modern-format replacement
  cannot ride inside a `.gsm` file. The viable hook points are
  (a) intercept the stream handed to `SWAT_FN_GSM_LOAD` /
  `SWAT_FN_GSA_LOAD` (wrapper xref at 0x57797e for GSM) and
  transcode on the fly, or (b) hook the loaders and fill the same
  model/animation object layouts from another source. The object
  layouts above are the contract either way (count/array offset
  pairs +0x68/+0x6c … +0x94/+0x90 for GSM; frame record 0x2c for
  GSA).
- Texture paths are reduced to basename at load (last `\` only),
  so texture *content* replacement via loose files works through
  the normal texture path; nothing format-specific needed there.
- Version gates are hard (GSM 0x403–0x405, GSA 0x401–0x402) with
  fatal error strings — a transcoding shim must present as an
  accepted version or bypass the gate.

## Open questions

- Identity of SWAT_G_GSM_MAGIC_ALT (second accepted magic).
- FUN_005736f0: return used as a count in two places (GSA header
  block, frame root-bone records) — probably bone count accessor,
  unconfirmed.
- The v4.2 header block at animation+0x44/+0x48: event name table?
- Event playback path: FUN_0055a3b0 registration and where
  `sound=`/`itemsound=`/footstep events fire during playback.
- Exact bone-record field map (name/link/pos/quat offsets within
  the 0x94 stride) and grip object field offsets within 0x54.
- Multi-skeleton files: parser loops, but consumers use the first
  holder's bone count — anything ever ship with >1 skeleton?
- Upstream callers of both loaders (dispatched indirectly;
  wrapper at 0x57797e for GSM not yet identified).
- FUN_005732d0's clone path (param_1 → FUN_00573510) consumers.
