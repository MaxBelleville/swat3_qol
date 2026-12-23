# Distant textures: minification, mip mode and LOD - closed 2026-12-22

Symptom: a texture looks sharp up close and snaps to a blurry version after
moving a little further away (reported on a truck's graffiti). Question was
whether the exe swaps in a lower-resolution texture or otherwise reduces
quality by distance.

## Verdict

No distance-based texture quality logic exists in the exe or the frontend.
The snap is the mip level transition; the blur is ordinary minification
(a fixed-resolution texture covering few screen pixels) plus fog. Nothing was
missed.

## Evidence (runtime logs, `texlog` diagnostics, since stripped)

- Same texture surfaces bound close and far: `qoldrawtrace.txt` shows the
  truck draws at `tex 512x512` in both near and far views (no small variant).
- Zero texture re-uploads while walking (uncapped upload log): no content swap.
- `IDirectDrawSurface7::SetLOD` is never called (frontend stub, zero calls in
  the logs). `GetAttachedSurface` is only ever used for primary/z-buffer; no
  mip-chain surfaces are attached.
- The game sets mag/min LINEAR and mipfilter POINT (stage state `mip=1` on
  every texture). Our sampler upgrades linear+mips to anisotropic (filter 3,
  aniso from the ini).
- `Mipmaps=0` (single-level textures, no mip chain) still blurs at distance -
  hardware minification of level 0; it also shimmers when moving.

## What the exe does have

- The game generates its own mip chain (class-B mip generation, `0x5855F0`
  family); our backend additionally creates full chains and `GenerateMips` on
  upload (`backend_d3d11.cpp TexCreate/TexUpload`).
- `eng+0x39c` = lowres/mip mode: read by `TEXTURE_LOAD_FROM_STREAM`
  (`0x5661F0`); when set, textures larger than 128 px are downscaled once at
  load. It is not read per frame/per distance. Currently hi mode.

## Surface identity chain (attempted 2026-12-22, partial)

Goal: name a draw by SCN surface index. What was established:
- `PROCESS_57F3E0` (loadSurfs) decompile: `solid+0x90` = surf array, 0x54-byte
  records, and **record+0x00 = resolved texture object** (GET_TABLE of
  GET_OR_CREATE_I(name), stored in file order).
- Runtime capture (ASI cave at PROCESS_57F3E0 entry, ecx = solid): world solid
  has 7406 surfs; surf records dump correctly after load (deferred to first
  in-mission frame - they are zero at entry).
- The missing link is texture object -> DDraw `Surface*`. Scanning the
  texture object (0x400 bytes) for `Surface*`, `&f3`, `&f7`, `&tex`, or pixel
  bits finds nothing: the exe side does not reference our surface objects
  directly (lazy creation or another indirection).
- Corroborating oddity: the SCN face 599 (`l_semiside` 128x256, 5 verts,
  UV span 1.698x1.029) has no matching runtime draw; all 128x256 stage-0
  draws are high-vertex-count actors. It may not be the truck face at all.
- Closing the chain would need a hook in the exe's BSP surface traversal
  (surface index known before batching) - a larger project than the payoff.

## Final verdict (2026-12-22)

Per-stage bind log (every bind of a >=64px texture at stage 0 and 1): all
128x256 binds are stage 0; stage-1 binds are exclusively 128x128 lightmap
pages. The surf[599] face (`l_semiside` 128x256 over 540x163 units, ~4.2
world units per texel) is therefore plain diffuse minification of coarse
source art (plus fog) - no engine or frontend distance-based quality
reduction, no lightmap-path involvement. Closed.

## Practical knobs (ini)

- `MipBias=-1/-2`: bias toward nearer mips (sharper, more aliasing).
- `ForceMip0=1`: clamp MaxLOD to 0. With anisotropy it smears at grazing
  angles; with `Anisotropy=1` it is sharpest but shimmers.
- `Mipmaps=1` (recommended): smooth distance, no shimmer, snap softened by
  anisotropy.
- Per-class bias (Dec 2026): `MipBiasSmall` (stage-0 textures <=128px) and
  `MipBiasLightmap` (stage-1 pages) override the global `MipBias` for their
  class; when absent from the ini they follow `MipBias`. The sampler cache key
  carries the bias, so classes coexist per draw.

## Model LOD - does not exist (checked 2026-12-23)

- No `LOD` strings, symbols or functions in swat.exe (named project + raw
  string scan); model files are single-detail `.gsa`/`.gsm` with no LOD
  sections (the one `lod` byte hit in a sample is float data).
- The frontend `IDirectDrawSurface7::SetLOD` stub (no-op, GetLOD=0) is never
  called by the exe (see evidence above) - it is the D3D7 surface-mip call,
  not model LOD. Distance cost in-engine is handled by cell/portal culling.
  Closed: nothing to hook, nothing to expose.
