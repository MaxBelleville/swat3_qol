# CMP sound loading and decoding

Sources: REA/Ghidra decompilation of `swat_original.exe`
(sha256 `038bb1ee...b7737`, image base 0x400000), 2026-12-24.
External cross-reference: induktio's CMP format write-up and
`cmpreader.py` (github.com/induktio/swat3-tools) — the game's own
decoder below both confirms and corrects that description.
Sound data ships inside `Sound.res`; there are no loose `.cmp` files.

## The chain at a glance

```
soundres object (SWAT_VT_SOUNDRES)
  -> SWAT_FN_SOUND_STREAM_OPEN    try <name>.cmp, then <name>.wav, then default.wav
  -> SWAT_FN_SOUND_HEADER_LOAD    CMP header (DNSE) or WAV RIFF/fmt/data parse
  -> SWAT_FN_SOUND_ACQUIRE_STREAM <2 s: decode-all | WAV: raw adapter | CMP: decode stream
       -> SWAT_FN_SOUND_DECODE_SHORT   whole sound into memory (short path)
       -> SWAT_FN_SOUND_DECODE_READ    CMP bitstream decode (streaming path)
playback: SWAT_FN_DSOUND_INIT     DirectSoundCreate + primary buffer (22050 Hz stereo)
```

Static analysis only — no runtime observation this session.
`SWAT_FN_SOUND_HEADER_LOAD` has no Ghidra function boundary; it was
reached via its vtable slot and decompiled on the fly, so its
signature/params are approximate.

## Classes and objects

Stream-resource base (`SWAT_VT_STREAM_RESOURCE_BASE`), ctor
`SWAT_FN_RESOURCE_CTOR_STREAM`: name string at +4 (copied, max
0x1f chars, NUL at +0x23), id short at +9 from
`SWAT_G_RESOURCE_ID_COUNTER` (incremented, 0 skipped), open-state
short at +0x26, refcount at +0x28, file-manager pointer at +0x2c
(copied from engine+0x4c; the manager is reached through the engine
head at SWAT_G_ENGINE_HEAD_DATA, +4). `SWAT_FN_RESOURCE_MARK_OPEN`
sets state=1 and rebinds the manager; `SWAT_FN_RESOURCE_UNOPEN`
clears state when the refcount hits 0. Refcount helpers live at
0x447190 (increment, also marks a "open via vtable+4 if closed"
path) and 0x4471c0 (decrement, returns previous).

Soundres resource (`SWAT_VT_SOUNDRES` 0x665be4, kind string
"soundres"): +0x30 the opened stream, and the three header fields
the loader fills:

| offset | field | meaning |
|---|---|---|
| +0x34 | data size | decoded byte size (CMP) or `data` chunk size (WAV) |
| +0x38 | data position | stream offset of the sample data |
| +0x3c | coded size | CMP compressed size; **0 means WAV/raw** — the format discriminator used by every consumer below |

The sibling movie resource (`SWAT_VT_MOVIE_RESOURCE`, kind
"movie") shares the base; its open path builds a DirectShow graph
instead (function at 0x57bde0) — not audio, listed only so the two
vtables are not confused.

## Opening a sound by name: SWAT_FN_SOUND_STREAM_OPEN

Copy the object's name (+4); if it has no `.`, append `.cmp`
(SWAT_STR_EXT_CMP). Ask the file manager (engine+4, vtable+8) for
the stream. On failure the same name is tried with `.wav`
(SWAT_STR_EXT_WAV) appended, and finally the literal
SWAT_STR_DEFAULT_WAV ("default.wav", next to the game exe's data)
is opened; failure there reports through the not-found path
(`SWAT_FN_SOUND_NOT_FOUND`, logs "`%s: %s -- not found`", sets
`*(this+0x37c) = 1`) and an error cleanup (`FUN_00556e50`).

Observed order is .cmp → .wav → default.wav (extension appends in
that order in the decompile). The exact exists-vs-open roles of
the manager calls are muddy in the decompile (thiscall args in
registers), and the trailing mode parameter (callers pass 1 from
the header loader, 0 from the decode paths) is unresolved.

Practical consequence: **the stock game already loads WAV** for
any sound name that has no `.cmp` anywhere the file manager
searches. For names that exist in `Sound.res` as `.cmp`, the
`.cmp` is found first, so a loose `.wav` replacement is never
reached unless the name lookup itself is shadowed (mounted
archives / loose-file priority — not yet mapped) or a plugin
changes the order at this function.

## Header parse: SWAT_FN_SOUND_HEADER_LOAD

Calls `SWAT_FN_RESOURCE_MARK_OPEN`, then opens the stream via
`SWAT_FN_SOUND_STREAM_OPEN` and reads the first 0x20 bytes:

- CMP: first dword `0x45534e44` ("DNSE") and second dword `0x100`
  → +0x3c = dword at +8 (coded size), +0x34 = dword at +12
  (decoded size). Sample rate (dword at +16 in the file format)
  is **not stored** — see the format assumption below.
- Otherwise it seeks back to 0 and parses RIFF: requires "RIFF"
  and "WAVE", walks chunks, reads the `fmt ` chunk (size ≥ 0xe)
  and records the `data` chunk's size into +0x34 and its file
  position into +0x38. Chunk walk aligns sizes to even bytes.
- Neither: seek to 0x10-arg close, then `SWAT_FN_SOUND_HEADER_FAIL`
  (file-manager report with the object name, buffer 300 chars).

+0x38 is set from the stream tell at the `data` chunk in the WAV
branch, and from a final tell in both branches after the parse.

Open point: the `fmt ` chunk's rate/channels are read into stack
locals but no store to the soundres object was observed (the
decompile's stack aliasing here is poor). Every consumer assumes
22050 Hz mono 16-bit regardless — see below.

## Getting sample data: SWAT_FN_SOUND_ACQUIRE_STREAM and friends

Duration is computed as `size(+0x34) * (1/44100)` seconds in both
`SWAT_FN_SOUND_ACQUIRE_STREAM` and the short loader — i.e.
22050 samples/s × 2 bytes/sample. **A WAV replacement must be
22050 Hz mono 16-bit PCM or it will play at the wrong speed/pitch**
(derived from this constant; the fmt-chunk fields appear unused
for rate). This is an inference from the arithmetic, not yet
confirmed in-game.

`SWAT_FN_SOUND_ACQUIRE_STREAM` (name from the +4 field, duration
and size returned via out-params):

- Sound shorter than 2.0 s → `SWAT_FN_SOUND_DECODE_SHORT`
  (decode everything into memory, below).
- +0x3c == 0 (WAV): returns the raw stream, wrapped in the
  memory/raw adapter `SWAT_VT_MEMORY_STREAM` (0x20-byte object)
  when a cached stream exists, seeked to the data position.
- CMP: allocates the 0x50-byte decode-stream object
  (`SWAT_VT_CMP_DECODE_STREAM`), inits it
  (`SWAT_FN_SOUND_DECODE_INIT`), attaches the stream at the data
  position (`SWAT_FN_STREAM_ATTACH_SEEK`), and returns it for
  streaming decode.

`SWAT_FN_SOUND_STREAM_SETUP` is the lazy variant: opens the
stream, creates the memory adapter, seeks it to
`data_pos + (+0x3c or +0x34)`, caches it at +0x30.

`SWAT_FN_SOUND_DECODE_SHORT`: allocates `size(+0x34)` bytes.
WAV: seeks the stream to +0x38 and reads raw PCM. CMP: runs the
decode stream's read (slot +0x14) at +0x38 for +0x34 bytes. Then
copies the buffer, zero-pads to an allocation-sized frame, and
runs an overlap-add loop over the decoded samples (shifted adds
into a second buffer — exact windowing semantics not fully
resolved) before wrapping the result in the memory adapter.
Returns adapter, duration seconds (`size/44100`), byte size.

## The CMP decoder: SWAT_FN_SOUND_DECODE_READ

State lives in the decode-stream object (0x50 bytes), set up by
`SWAT_FN_SOUND_DECODE_INIT`: +0x10 delta accumulator seeded from
the inverse table at the max code, +0x14 current int16 sample,
+0x18 current code length in bits, +0x1c bits left in the bit
buffer, +0x20 the 32-bit bit buffer, +0x24 an 8-dword refill
buffer read from the attached stream, +0x44 refill index state
(8 = empty/refill, then sequential), +0x48 start position,
+0x4c attached stream.

Decoding (per sample, LSB-first bit order):

1. Read the sign bit. Then read `code_length` bits as the
   magnitude. Bits are pulled from the low end of the 32-bit
   buffer; refill reads 4 stream bytes at a time.
2. Sign bit 1 with magnitude 0 is the escape: read 4 more bits
   as the new code length, then decode a fresh codeword with it.
3. Delta-of-delta: accumulator +0x10 increases by the magnitude
   (sign 0) or decreases by it (sign 1). The sample +0x14 then
   advances by `forward_table[accumulator]` (int16 truncated),
   where the table is field +0xc of the tables object at
   engine+0x3a8.
4. Samples accumulate in blocks of 32 int16 into the caller's
   buffer (`param_2` is bytes wanted, halved to samples).

This matches induktio's description (second-difference coding,
variable-length codes, zero-code + 4-bit length escape) with one
correction: there is no `<<5` scaling in the game. The blog
reader's `<<5` and moving-average drift correction approximate
the game's table lookup. The tables are built by
`SWAT_FN_CMP_TABLES_BUILD` (called with max code 0xffff and
0xfff from `SWAT_FN_DSOUND_INIT`): field +0xc/+3 is the
4096-entry code→delta table (built with `__ftol` — apparently a
companding curve, exact formula unresolved), field +0x10/+4 is
its 131071-entry inverse. So a CMP→WAV conversion is **not**
bit-identical to in-game output, and converted WAVs carry no
quality the CMP does not already have after decoding.

## DirectSound init: SWAT_FN_DSOUND_INIT

Allocates two engine helpers (+0x3a4 via FUN_00566e20 —
unidentified — and the CMP tables object at +0x3a8), creates the
device through SWAT_FN_DSOUND_CREATE_THUNK (stored at +0x43c),
sets the cooperative level (vtable slot +0x18, level 2) with the
window handle from engine+0x10, creates the primary buffer
(+0x440; DSBUFFERDESC flags=1 primary-only) with a WAVEFORMATEX
of PCM stereo 22050 Hz 16-bit (nAvgBytes 88200, block align 4),
then plays it looping (vtable slot +0x30, args 0,0,1). Sole
direct caller observed: 0x55b4b0 (engine init; not analyzed
further). Per-voice buffer creation, mixing and 3D positioning
are downstream of the streams above and not mapped yet.

## Implications for a future WAV/OGG feature (not built)

- WAV support needs no plugin codec for stock-format files the
  loader already accepts — the missing piece is only *reaching*
  the WAV branch for names that also exist as `.cmp`: either
  file-manager shadowing (unmapped) or a plugin hook at
  `SWAT_FN_SOUND_STREAM_OPEN` (try `.wav` first when a loose/mod
  file exists) or at `SWAT_FN_SOUND_HEADER_LOAD`.
- OGG/MP3 would need a decode-to-PCM stage feeding the same
  consumers (adapter objects above expect 16-bit PCM at the
  hard-coded 22050 Hz mono assumption); resampling would be the
  plugin's job.
- Converted stock audio gains nothing: same lossy 22 kHz source,
  larger files, and (via cmpreader) slightly different samples
  than the game's table decoder. The value of standard formats
  is new/replacement *content* authored at full quality, not
  unpacking existing sounds. (Shipping converted files would
  also redistribute game assets — keep them out of the repo.)

## Open questions

- `fmt ` chunk fields: stored anywhere, or truly ignored beyond
  the presence/size check? (Determines whether off-format WAVs
  could ever work stock.)
- `SWAT_FN_SOUND_STREAM_OPEN` mode parameter (0 vs 1) and the
  exact exists/open manager-call roles.
- The overlap-add tail in `SWAT_FN_SOUND_DECODE_SHORT`
  (LAB_0057d095): exact windowing/purpose.
- The forward table's exact curve in `SWAT_FN_CMP_TABLES_BUILD`
  (the `__ftol` argument is lost in decompilation).
- Voice layer above the streams: per-voice DirectSound buffers,
  volume/pan law (candidate: the same tables object), 3D
  positioning, speech/radio channels (`SWAT_FN_SPEECH_WRAPPER`
  is the known speech entry).
- `FUN_00566e20` (engine+0x3a4 helper) and the sole caller of
  `SWAT_FN_DSOUND_INIT` (0x55b4b0) contexts.
- File-manager search order across archives vs loose files
  (decides whether a loose `.wav` can shadow a `.cmp` in
  `Sound.res` without plugin help).
