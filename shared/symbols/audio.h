#pragma once
// SWAT 3 address registry - sound, speech and radio.
// Part of the registry included by shared/swat_symbols.h; add new
// findings to the family file they belong to (never inline an address).
#include <stdint.h>

static const uintptr_t SWAT_FN_SPEECH_WRAPPER = 0x603320;  // direct-voice speech wrapper (mute/occlusion hook)
static const uintptr_t SWAT_FN_DSOUND_CREATE_THUNK = 0x639276;  // DirectSoundCreate thunk

// ---- CMP/WAV sound loading (notes/re/audio/cmp-sound.md, 2026-12-24) -------------------------
// The soundres stream-resource hierarchy: base ctor stamps vptr SWAT_VT_STREAM_RESOURCE_BASE,
// name at +4 (<=0x1f), id short at +9 from SWAT_G_RESOURCE_ID_COUNTER, file manager at +0x2c,
// open state short at +0x26, refcount at +0x28. Soundres adds: stream at +0x30, decoded/raw
// data size at +0x34, data start position at +0x38, CMP coded size at +0x3c (0 = WAV/raw).
static const uintptr_t SWAT_G_RESOURCE_ID_COUNTER = 0x6b1884;  // stream-resource id sequence (skips 0)
static const uintptr_t SWAT_FN_RESOURCE_CTOR_STREAM = 0x56b5d0;  // base ctor: vptr 65e924, name copy, id++, filemgr bind
static const uintptr_t SWAT_FN_RESOURCE_MARK_OPEN = 0x56b630;  // state(+0x26)=1, +0x2c = engine file manager (+0x4c slot)
static const uintptr_t SWAT_FN_RESOURCE_UNOPEN = 0x56b650;  // if refcount(+0x28)==0: state(+0x26)=0 (close paths)
static const uintptr_t SWAT_FN_SOUND_STREAM_OPEN = 0x57d240;  // open sound stream by name: <name>.cmp, then <name>.wav, then default.wav
static const uintptr_t SWAT_FN_SOUND_HEADER_LOAD = 0x57c800;  // soundres vtable+4: parse CMP header (DNSE) or WAV RIFF/fmt/data into +0x34/+0x38/+0x3c (not in Ghidra inventory; vtable-only)
static const uintptr_t SWAT_FN_SOUND_CLOSE = 0x568250;  // soundres close: release stream (+0x30), RESOURCE_UNOPEN
static const uintptr_t SWAT_FN_SOUND_NOT_FOUND = 0x5574f0;  // "%s: %s -- not found" report, sets *(this+0x37c)=1
static const uintptr_t SWAT_FN_SOUND_HEADER_FAIL = 0x556df0;  // header-parse failure: filemgr report with object name (+4), then 556e70
static const uintptr_t SWAT_FN_SOUND_ACQUIRE_STREAM = 0x57caf0;  // get voice stream: <2s -> decode-all, WAV -> raw adapter, CMP -> decode stream; duration = size/44100
static const uintptr_t SWAT_FN_SOUND_DECODE_SHORT = 0x57ce70;  // decode short sound fully to memory (WAV raw read / CMP decode), returns memory adapter
static const uintptr_t SWAT_FN_SOUND_STREAM_SETUP = 0x57ca10;  // lazy streaming setup: cached adapter seek to data end (obj+0x3c or +0x34)
static const uintptr_t SWAT_FN_SOUND_DECODE_INIT = 0x57ce40;  // CMP decode stream init: delta=inverse table[max], code length(+0x44)=8
static const uintptr_t SWAT_FN_SOUND_DECODE_READ = 0x59a5a0;  // CMP decode-read (SWAT_VT_CMP_DECODE_STREAM slot+0x14): LSB bit reader, sign bit, zero-code escape = new 4-bit length, sample += table[delta]
static const uintptr_t SWAT_FN_STREAM_ATTACH_SEEK = 0x59a570;  // stream wrapper attach: stream(+0x4c), start pos(+0x48), seek, attached(+0xc)=1
static const uintptr_t SWAT_FN_CMP_TABLES_BUILD = 0x57a1b0;  // build CMP tables at engine+0x3a8 (called (0xffff, 0xfff)): [3]=code->delta, [4]=inverse
static const uintptr_t SWAT_FN_DSOUND_INIT = 0x55d0f0;  // engine sound init: helpers+tables, DirectSoundCreate, primary buffer 22050 Hz stereo 16-bit, Play looping
static const uintptr_t SWAT_STR_EXT_CMP = 0x6ab13c;  // ".cmp" (ptr global at 0x6b02ac)
static const uintptr_t SWAT_STR_EXT_WAV = 0x6ab144;  // ".wav" (ptr global at 0x6b02a8)
static const uintptr_t SWAT_STR_DEFAULT_WAV = 0x6b1c6c;  // "default.wav" (stream-open fallback)
static const uintptr_t SWAT_STR_SOUNDRES_KIND = 0x6b1c78;  // "soundres" (right after SWAT_STR_DEFAULT_WAV)
