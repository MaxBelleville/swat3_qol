# Backlog

## Performance RE (deferred)

Renderer is measured out: at ~1000 draws the D3D11 wrapper costs ~1.5 ms/frame
(draws ~1.1, uploads ~0.5, present ~0.2), the ASI BeginScene callback 0.0 ms.
The remaining ~50-140 ms/frame is in the game thread (worse with Last Resort
content, unchanged by `-noai`). Next step would be to hook and time the exe's
world/entity/animation update loops to find the owning subsystem, then decide
whether any of it can be safely throttled or culled (e.g. distance/visibility
using the cells/portals work). Not a quick fix.

## Lightmap32Bit=1 breaks rendering / stale draws

RESOLVED 2026-12-22 with option 1: the frontend no longer flips lightmap pages
to 8888 (the flip block was removed; a one-time `lightmap32: retired` log is
printed if the ini still asks for it). Pages stay 565 and the backend converts
them to ARGB8888 at upload. The ini key is documented as retired. The exe-side
lightmap32 caves/blmaps wrapper remain but are inert with an empty registry.


Symptom: with Lightmap32Bit=1 the picture shows missing geometry / black
regions (user screenshot 2026-12-22), i.e. something is not cleared or drawn.

What we know (see game-facts.md 619-649 and 16bit-color-sites.md):
- Lightmap pages are 128x128 565 textures. At first stage-1 bind the frontend
  flips the page to 8888 in place (new pitch = w*4) and registers the base in
  g_lm32Bases.
- Only FUN_0057F910's main loop is cave-patched (cave1 dword-writes when the
  destination is a registered 8888 page, cave2 resolves the lock base).
  Every other reader/writer of the page still assumes 565 (2-byte) rows and
  the old pitch: page clears, region updates, any uploader that bypasses the
  patched loop.
- `blmaps` suspends lightmap32 around the rebuild for exactly this reason.

Likely cause of the visual break: a 565 writer runs against a flipped page
(writes into half-rows at the 8888 pitch) or the flip changes the page format
under code that caches the pitch/format. It is a consistency problem: one
patched writer among many.

Options:
1. Conservative: stop flipping the CPU page at all. The renderer already
   converts lightmap pages to ARGB8888 at upload, and the lightmap
   sampling/post options (filter, smooth, blur, tonemap, deband) give the
   quality wins. This removes the whole class of bug.
2. Full: find and patch every writer/reader of lightmap pages to be
   format-aware (bigger, needs a fresh RE pass with the bad-alpha census
   re-added as a diagnostic).
3. Bisect: add a per-page write census (count 565-stride writes to flipped
   pages) to prove which writer corrupts them before deciding.

Recommendation: option 1 unless the 8888 CPU packing is shown to matter
visually; option 3 if we want to keep the feature.
