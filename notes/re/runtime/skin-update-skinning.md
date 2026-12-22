# SKIN_UPDATE: how the skinned mesh consumes bone matrices

Reviewed 2026-12-20 (REA decompiles of 0x5744C0 SKIN_UPDATE, 0x564510 the vertex
transform, 0x5736C0 the index fetch, plus the render prep 0x56B9C0).

## What SKIN_UPDATE does (0x5744C0)

```
if (arg) [skin+0xb4] = 0;                      // arg = force flag
if ([skel+0x88]) SKELETON_FK(skel);            // dirty flag -> recompute world matrices
if (arg || [skin+0x74] != [skel+0x90]) {       // version tag: skeleton pose changed
    [skin+0x74] = [skel+0x90];
    if ([skin+0xb4]) { RENDER_PREP([skin+0x70]); return; }
    model = [skin+0x80];                       // model part
    boneMatrices = [model+0x6c];               // u16 bone index -> 12-float matrix
    srcVerts     = [model+0x3c];
    ...
    for each entry in [model+0x68]:
        (idx, count) = next pair;
        if (idx != 0xEEEE && count)
            VERTEX_TRANSFORM(dst = [skin+0x7c] + idx*12, src = srcVerts + idx*12,
                             count, stride 12);   // by the bone matrix in ECX
    for each vertex group in [model+0x40]:
        blend its influences: sum (boneEntry * weight), divide by total weight,
        store back into [skin+0x7c];
    RENDER_PREP([skin+0x70]);
}
```

## The vertex transform (0x564510)

Takes a 12-float matrix (ECX) and transforms `count` 3-float vertices with
stride 12:

```
out.x = in.x*M[0] + in.y*M[3] + in.z*M[6] + M[9]
out.y = in.x*M[1] + in.y*M[4] + in.z*M[7] + M[10]
out.z = in.x*M[2] + in.y*M[5] + in.z*M[8] + M[11]
```

That is exactly our `Xf` layout: three axis rows (images of e_x, e_y, e_z)
then the translation, applied to a row vector.

## What this means for the ragdoll pose layer

- The mesh is skinned by transforming each vertex with its bones' 3x4
  matrices, weighted per influence. A bone's ORIENTATION and TRANSLATION both
  move vertices directly.
- Therefore a bone orientation that disagrees with the segment between its
  joint position and its child's (what a swing clamp produces when the
  positions are owned by the point solver) warps the mesh - the stretched
  limbs seen in game.
- Roll about the bone's own axis is different: it rotates the vertices around
  that axis, which is the visible twist, but it does not move the joint or
  disconnect the bone from its child. That is why the pose layer clamps twist
  only, while swing stays with the point solver (which owns the positions).
- Each bone's matrix comes from its world matrix, which the renderer
  recomputes by composing the local matrices we write: the drawn bone matrix
  is exactly `XRotate(world0, qBone)` for the bones we touch (q applied after
  the rest matrix), and the animation local matrix for everything else.

## Open

- How the per-vertex blend normalizes (the loop accumulates weighted entries
  and stores back into the same buffer) - exact weights layout not fully
  read.
- Whether the model's bone index table can hold indices past the skeleton's
  bone count (the ragdoll validates nb <= 64 but never the model table).
