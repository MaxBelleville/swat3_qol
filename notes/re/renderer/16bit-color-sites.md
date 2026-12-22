# Every place swat.exe hardcodes 16-bit colour

Mapped 2026-12-13 (REA/Ghidra mask-immediate clustering + decompiles, cross-checked
against the SCNEdit clean-room source in `skylicht-engine/Samples/SCNEdit`).
Purpose: scope any future "32-bit" patch (cf. dgVoodoo creator Dege's analysis on the
Last Resort forum: display mode + format checks 16->32, plus patching the game's
bitmap converter routines - count unknown). Our two experiments (whole-surface 32-bit,
texture-only 32-bit) both failed at the sites marked HARDCODED below.

Mask-immediate census (exe-wide, scalar search): `0xf800` 5 hits, `0x07e0` 17,
`0x001f` 200+ (mostly unrelated small constants), `0x7c00` (555) **zero** - the game
is 565 wherever it packs pixels by hand.

## A. Display-mode gate (HARDCODED requirement)

- `FUN_0055bc80` end (0x55bd55): `cmp eax,0x10 / jz skip` on GetDisplayMode bitcount,
  else error box "Sorry, this program requires %d-bit color mode." (format string at
  0x6b1390) via `FUN_00556e70`, then **returns 1 anyway** - caller null-derefs (crash
  at 0x5560a8 in our Surface32Bit test). Already patched conditionally by
  `Patch16BitCheck` (gamefix.cpp, only with Surface32Bit on): JZ -> JMP.
- Second use of the same format string (0x55d6ee, in FUN_0055d690) is a null-DD-object
  check, not a bitcount check. Leave alone.
- `SetDisplayMode` is called by the game with bpp=16 from its video config
  (vtable+0x54 call in FUN_0055bc80 pushes 0x10); our frontend ignores the bpp argument.

## B. Texture-size limits (already patched at runtime)

- imm32 compares x4 at 0x565f82/0x565f8a/0x566278/0x566280 (WAD/mission texture loader)
  and imm16 compares x2 at 0x5844b4/0x5844c4 (TGA loader in FUN_00584480 region:
  `cmp cx,lim / ja fail` on width, `cmp ax,lim / ja fail` on height, plus >=4 checks;
  loader also requires TGA type 2, 32bpp, no colour map). Original 256 (Sierra) /
  1024 (Last Resort exe). `PatchTextureLimit` (gamefix.cpp) rewrites all six
  immediates + the two error-message pushes to `MaxTextureSize` (default 2048).
  Forum "high resolution targas" hack edits exactly the imm16 pair to 512.

## C. Bitmap converters (the real blockers for 32-bit)

1. `FUN_00431fa0` - per-pixel 8888->565 packer used by bitmap loading paths.
   Extracts channels with engine shift/mask globals (engine+0x14 masks,
   +0x20/+0x24/+0x28 shift bytes) but packs into **hardcoded 565 placements**
   (`0xf800f8 >> shift`, `0xf8 << shift`, `0xf800 << shift`). HARDCODED output.
   A second copy of the same idiom is the colour-key pixel test in
   `FUN_005685a0` (same constants, mask-programmable *compare* via globals at
   engine+0x14/+0x1c and shift bytes +0x20/+0x28 - semi-aware).
2. `FUN_0057f910` (runtime lightmap page writer) - after recomputing sample bytes
   (static lump bytes + ambient + dynamic adds), converts RGB888 sample bytes to
   page texels using display-format masks/shifts from engine globals
   (+0x14/+0x18/+0x1c masks, +0x20/+0x28/+0x30 shifts, 565 or 8888 depending on
   globals). **Mask-programmable** - the one converter that would follow a format
   change, *if* its input globals were set from an 8888 surface desc. Its output
   pointer arithmetic is `ushort*` though (`puVar20` steps 1 ushort per texel in
   the 565 branch; check before relying on this).
3. `FUN_0057fd50` (runtime dynamic lightmap adder) - format-agnostic: adds
   `int(colour*255*(1-d2/range2))` to sample *bytes*. SAFE at any page format.
4. `FUN_00564910` (editor lightmap builder) - writes sample bytes as
   `int(value)>>2` (6-bit) into the sample buffer subsequently packed 1:1 into
   page texels. Builder-only; baked .scn samples are therefore <=63/255 as stored
   in engine memory after the runtime copy (the lump bytes themselves are 8-bit).
5. `FUN_005280a0` - a ~127KB-pseudocode mega-function (mission/asset loading)
   containing scattered 565-mask immediates (0x07e0 x2, 0x03e0 x2, 0x001f x6).
   Not block-audited; treat as unmapped converter territory.
6. Texture loaders (WAD in the 0x565f80 region, TGA at 0x584480, BMP): row copies
   assume 2-byte pixels (verified empirically: forcing 8888 texture surfaces gave
   garbled purple/green textures - 565 rows memcpy'd into 4-byte-pitch buffers).
   HARDCODED packing at the copy loops (exact loop sites not individually mapped).

## D. Software rasterizer span blocks (0x5892c0 - ~0x59c000, many unrolled variants)

Dead code under our D3D11 frontend (the game uses the HW device path we provide),
but they are the largest single concentration of hardcoded 565 in the exe:
per-pixel loops writing `ushort` framebuffer pixels, fetching texels as
`(u & 0x1f | v & 0x3e0) * 2` (565 texel index), optional lighting-table blend
(`&DAT_006fe3c0[texel565value]`, tables at 0x6fe3c0/0x71e3c0), fixed-point
texture/z steppers in globals at 0x73f47c+. Variants cover flat/textured/lit/fog
spans. Any native 32-bit software path would need all of these rewritten.

## E. Colour-key paths

- `FUN_005685a0` (above) - compares a pixel against the colour key in 565 space
  with format shifts/masks from globals; semi-aware.
- Cursor/UI colour keys are raw 565 values from assets; with 8888 surfaces they
  never match (our Surface32Bit test: purple box around cursor).

## F. Movie path

- Game movie surfaces are created in the display format; DirectShow converts to
  16-bit for the game (Dege: forcing 32-bit display fixed movies for him).
  Our transcoded-movie proxy bypasses this entirely (32-bit frames via overlay).

## G. False positives from the census (not colour sites)

- `0x07e0` as a structfield offset (`[reg+0x7e0]`) in FUN_00407750, FUN_005e2650.
- `0x001f` is `31` - ubiquitous unrelated constant (loop bounds, &31 after shifts).

## SCNEdit cross-check (clean-room assumptions vs exe)

| SCNEdit assumption (scntypes.h / CLightmap) | Exe verification |
|---|---|
| surf_t: texture name[32], lmsize_h/v u16, width/height u16, flags, alpha | matches runtime surface struct use (lmsize bytes at surf+0x24/0x25 in FUN_0057fd50) |
| lMapHeader_t: pos = flat index into 128x128 page, uv_mults[4] = (w,h,x0,y0) | matches FUN_0057f910 page copy (pos at surf+0x26, stride = pageWidth-lmsize) |
| Lightmap lumps: raw RGB8 sample bytes, 1 sample = 1 page texel | matches FUN_0057f910 (sample buffer copied 1:1, then 565-converted) |
| light_styles == -1 surfaces unlit (skipped in createBitmaps) | builder FUN_00564910 checks surface+0x1c flag bits similarly |
| TEXSIZE = 128 page | matches page texture creation (128x128) in trace/runtime |

SCNEdit itself works in 32-bit internally (Irrlicht ECF_R8G8B8 bitmaps) and only
ever writes .scn headers/lumps - it never writes 565 texture data, so it gives no
guidance on converter sites; the exe list above is the authority.

## Verdict for a full 32-bit patch

Sites in classes A (1 check, patchable - done conditionally), B (done), C2/C3
(mask-aware, mostly follow format), and F (movies, bypassed by proxy) are tractable.
Class C1/C6 loaders (row packing), C5 (un-audited mega-loader), D (software spans,
dead under our frontend) and E (key values in assets) are the long tail Dege warned
about. Texture *assets* in .wad/.res/.scn-adjacent files are stored 565 anyway, so
even a perfect converter patch gains only smoother game-written gradients
(dynamic lightmaps, fades) - which our output dithering already fakes cheaply.

## Texture32Bit implementation (2026-12-20)

`Texture32Bit=1` (default off) forces diffuse texture surfaces to 8888 in the
frontend and registers their bases (`g_tex32Bases`). The five CPU converters
(0x584200 BMP24-A, 0x584320 BMP8-A, 0x584530 TGA32, 0x585240 BMP24-B, 0x585360
BMP8-B) are entry-detoured to C replacements (gamefix `PatchTexture32`) that
dword-write when the locked surface is registered, else fall back to the
original code via a prologue trampoline. Class-B mip generation (0x5855f0,
slot +0x38) is replaced format-aware (8888/565/4444 per surface, decided by
registry + source vtable). Lightmap pages (128x128) are never forced - they
stay with `Lightmap32Bit`; mipmapped surfaces and lowres/mip mode
(engine+0x39c) also stay 16-bit.

Format classes (live globals, dumped 2026-12-20): class B (vtable 0x665D48)
is 565 via the display globals (+0x14 masks f800/001f/07e0); class A (vtable
0x665CD0) is ARGB4444 via the texture globals (+0x2c masks f000/0f00/00f0/000f,
shifts 8/4/4/0). engine+0x388 is the `-monolmaps` mono-lightmap switch (gray =
avg of two samples), NOT a 32-bit switch - there is no native 32-bit texture
path in the exe. Verified working in missione and the main menu
(screenshot + soak, 2026-12-20).

## Menu32Bit (2026-12-20)

`Menu32Bit=1` (default off) targets the menu/briefing art, which loads as
sprites (vtable 0x665D88) through their own BMP converter copies (0x586440
24-bit, 0x5865D0 8-bit; dispatcher 0x586360). `PatchMenu32` detours both to
replacements that ask the frontend to flip the sprite surface to 8888
(API v7 menu32Flip), dword-write, replicate the magenta key detection on the
source pixel, and set the key through the wrapper (the frontend translates
the 565 key 0xF81F/0xF800F8 to 8888 magenta). The 565->8888 key translation
in CpuBlit/Gpu applies where the game stored a 565 key. Menu result verified
by screenshot (background art, emblem, text; transparency intact).

Limit found by testing: sprite surfaces are also written by the font/HUD
paths in missions (a crash in the font metrics code 0x432294 and an OOM), so
flips are gated to non-mission contexts (engine+0x4d4/+0x4d8 clear). In a
mission Menu32Bit is a no-op. Sprite wrappers cache the 16-bit pitch at +0x14;
the replacement updates it to the 8888 pitch after a flip.

Second limit (2026-12-20): flipping thin text strips (e.g. a 1717x24 string
bitmap) deadlocked the game on the Missions -> Standard screen (main thread
idle, waiting on a CRT heap lock; lock refcount was 0 at converter entry, so
not a nested-lock issue, and keeping the pre-flip buffer alive did not help).
Only art >= 128x128 is flipped now; text strips stay 565, which is where they
lose nothing. The Standard screen then loads and renders correctly.

Surface32Bit verdict: still not viable. ~20 SURFACE_LOCK callers write ushorts
(font glyphs 0x431fa0, colour-key test 0x5685a0, sprite helpers, square/mip
helpers), colour keys in assets are raw 565 values, and the display-mode chain
(0x55BC80 -> primary/back creation) assumes 16-bit throughout. The present
dither already hides the banding. The option and Patch16BitCheck were removed
2026-12-20; the experiment is documented here.
