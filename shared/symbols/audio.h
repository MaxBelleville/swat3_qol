#pragma once
// SWAT 3 address registry - sound, speech and radio.
// Part of the registry included by shared/swat_symbols.h; add new
// findings to the family file they belong to (never inline an address).
#include <stdint.h>

static const uintptr_t SWAT_FN_SPEECH_WRAPPER = 0x603320;  // direct-voice speech wrapper (mute/occlusion hook)
static const uintptr_t SWAT_FN_DSOUND_CREATE_THUNK = 0x639276;  // DirectSoundCreate thunk
