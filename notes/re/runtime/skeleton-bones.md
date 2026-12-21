# Skeleton / bones (ragdoll prerequisite, M4-adjacent)

Started 2026-12-19 while reviewing the "ragdoll from real SWAT data" feature.
Goal: map the engine's bone/joint structures so a ragdoll could be driven
from the actual skeleton instead of our own joint limits.

## Known pieces

- `SWAT_FN_SKELETON_FK` (0x573BB0, 582 B): forward-kinematics walker.
  Uses bone indices at `[this+0x50]` and `[this+0x54]`, 16-byte elements
  (`shl reg,4`), matrices at `+0x58`, plus fields `+0x88/+0x90/+0x98/+0x9C`.
  Calls `RESET_DEFAULT_573F40`, `INIT_MATRIX12_562A40`, `COPY_562FF0`,
  `MATH_562E70` (all in the 0x562xxx matrix cluster).
- Bone naming: 3ds Max Biped convention - error strings like
  "Bone 'Biped Thigh' not found" (0x6BC9E4), "'Biped Pelvis'" (0x6BCAC8),
  "'Biped Toe0'", "'Biped Foot'", "'Biped Calf'", "'Biped R Thigh'".
  The lookup lives in `PROCESS_61A5C0` (0x61A5C0; refs 0x61A606, 0x61A6C9).
- Related: `SWAT_FN_ANIMATION_SECTION_LOAD` (0x402610),
  `SWAT_FN_ANIMATION_ENTRY_CTOR/DTOR` (0x4029C0/0x402A40),
  `SWAT_FN_ANIMATION_LINE_PARSE` (0x402B00), `SWAT_FN_GET_ANIM_TABLE`
  (0x42D670), `SWAT_FN_ANIM_GET` (0x487A90), `SWAT_FN_ANIM_ENABLE/FLAG1/2`
  (0x467540/580/5B0), `SkelAnimMemLimit` string, "Skeletons : %dK" stats.
- `SWAT_FN_CAMOS_SECTION_PARSE` (0x40EBC0) / `CAMOTEX_SECTION_PARSE`
  (0x40EE90): character model sections (mesh/skin data source).

## Structure (from PROCESS_61A5C0 + SKELETON_FK, 2026-12-19)

Skeleton object (this in SKELETON_FK):
- +0x50 bone array base, +0x54 bone count, +0x58 root/global matrix.

Bone record (base + index):
- +0x18 world matrix (12 floats, FK output),
- +0x48 local matrix (12 floats, FK input),
- +0xA8 word (parent/flags - compared to 0 in the FK walk).
- The model side: [this+0x6C] -> model object; [model+0x2DC] = skeleton
  model data used by the bone-name binding.

SKELETON_FK (582 B, stack 0x1368):
1. Clears a 100-entry temp matrix array (0x30 = 48 bytes each) via
   RESET_DEFAULT_573F40.
2. Initializes a matrix at var_4h+4 (INIT_MATRIX12_562A40; value 0xBF800000
   = -1.0 written into one component).
3. For each bone i < [this+0x54]: copies parent world matrix from the temp
   array, composes with the bone local matrix ([bone+0x48]) via
   COPY_562FF0, multiplies by the root matrix ([this+0x58]) via MATH_562E70,
   stores the result into [bone+0x18] and the temp array for children.

PROCESS_61A5C0 (687 B) = biped bone binding: SET_ALL_MODEL_U16(model, 2),
then SET_MODEL_U16(name, 1) for each Biped bone (Pelvis, R/L Thigh, Calf,
Foot, Toe0, ...), logging "Bone '<name>' not found" when the index is 0.

## Per-frame path (2026-12-19)

SKELETON_FK callers: `SKIN_UPDATE+0x26` and `UPDATE_PAIR_5773C0+0x3E`.

- `SWAT_FN_SKIN_UPDATE` (0x5744C0, 792 B): skin/mesh update. this+0x78 =
  skeleton, this+0x70 = mesh, this+0x80 = another model part, this+0x74
  synced with skeleton+0x90, skeleton+0x88 passed into FK. After FK it runs
  PROCESS_56B9C0 x2 (render prep) and the skinning math (GET_U16_IDX_5736C0,
  MATH_564510, float blends into the vertex buffers).
- SKIN_UPDATE callers: ACTIVE_ENTRY_GET+0x2F, MODEL_RELEASE_ALL+0x20,
  DTOR_574200+0x29D, itself, PROCESS_5760D0 (+0x18/+0x9D),
  PROCESS_576580+0x2E, PROCESS_576DE0+0x6A.
- `UPDATE_PAIR_5773C0` caller: MODEL_SLOT_A+0xD6 (the two-actor pair case).

Ragdoll integration point: bone+0x18 world matrices written by SKELETON_FK
inside SKIN_UPDATE - read them after FK to seed a ragdoll, write them back
to drive the mesh.

## SKIN_UPDATE caller attribution (ASITrace-001121.log, 100k hit cap)

Armed 0x5744C0, 0x5760D0, 0x576580, 0x576DE0; SKIN_UPDATE hits grouped by R:
- 67,193 <- ACTIVE_ENTRY_GET+0x34  (per-frame actor render driver)
- 29,913 <- SKIN_UPDATE+0x5A7     (recursive sub-part)
- 1,234 <- PROCESS_5760D0+0x1D    (paired 1:1 with the driver, alternates)
- 268 <- DTOR_574200+0x2A2        (teardown)
- 39 <- PROCESS_576DE0+0x6F
- 34 <- MODEL_RELEASE_ALL+0x25    (teardown)
- 28 <- SKIN_UPDATE+0x5DD         (recursive sub-part)
- 9 <- PROCESS_576580+0x33

Conclusion: ACTIVE_ENTRY_GET is the true per-frame driver (iterates active
model entries); PROCESS_5760D0 drives an exactly-paired pass; recursive
self-calls cover multi-part models; release/dtor paths are one-shot.
Driver totals: PROCESS_5760D0 1,234, PROCESS_576DE0 39, PROCESS_576580 9.

## Next steps

4. Ragdoll integration points: where our renderer gets bone matrices for
   character draws (bone+0x18 world matrices are the natural source).

## SKELETON_FK parent-chain logic (assembly, 2026-12-21)

Frame: 0x1368. Matrix temp array = ESP+0xB4, 100 x 0x30 (fills the frame up to
the return address). Index stack = ESP+0x4C (word entries). Temp index T =
[ESP+0xB4], stack depth = [ESP+0x14], pending counter = [ESP+0x10], bone byte
offset = [ESP+0x18].

Per bone i (offset i*0x94):

1. T++; copy temp[T-1] -> temp[T]; compose the bone local matrix (+0x48) on
   it; store the result to bone+0x18 and multiply by the root (this+0x58).
2. If i+1 < boneCount: read v = word [bone_i + 0xA8].
   - v == i: depth++, pending++, indexStack[depth] = i.
   - else if v != indexStack[depth]: do { depth--; T--; } until
     v == indexStack[depth].
3. if pending != 0: pending--; else T--.

So the temp array is an ancestor-chain stack: a bone's world matrix stays on
top while the next bone is its descendant, and is popped back to the shared
ancestor otherwise. `0xA8` is NOT the parent - our own code reads the parent
from bone+0x14 (and enforces parent < i). In the traced chain shapes +0xA8
behaves like the value the next bone will pop to (it matched parent(i+1) in
DFS examples); its stored meaning is unresolved.

Safety:

- T has no bound check. boneCount > 100 (or a chain that keeps pushing) writes
  past the 100 matrices, i.e. over the saved return address/SEH frame - the
  wild-jump crash mechanism.
- depth has no bound check either: the index stack has only ~52 words before
  it reaches matrix[0] (0xB4-0x4C = 0x68 bytes), and the pop loop decrements
  depth and T below zero when the target value is absent, reading arbitrary
  stack until a match.
- The array is cleared 100 times on every call, even for 20-bone characters.
- The tail loop resets [this+0x98] (index list) to 0xFFFE for [this+0x9C]
  entries and stamps [this+0x90] = [PTR_DAT_006b0448+0x4C].
