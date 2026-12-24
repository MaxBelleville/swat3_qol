#pragma once
// SWAT 3 address registry - image facts, engine/app globals and string literals.
// Part of the registry included by shared/swat_symbols.h; add new
// findings to the family file they belong to (never inline an address).
#include <stdint.h>

static const uintptr_t SWAT_EXE_BASE = 0x400000;
static const uintptr_t SWAT_GUID_DDRAW4 = 0x66b900;  // IID_IDirectDraw4 (9C59509A-39BD-11D1-8C4A-00C04FD930C5)
static const uintptr_t SWAT_G_SKIP_INTRO_FLAG = 0x69525c;  // cleared by the "-nointro" switch (string next door)
static const uintptr_t SWAT_G_MENU_DAT_LOWER = 0x695560;  // menu .dat name buffer, lower-case ("m1nu.dat" style, 9 bytes)
static const uintptr_t SWAT_STR_WINDOW_CLASS = 0x69556c;  // "Swat3Window" (class + mutex name)
static const uintptr_t SWAT_STR_NOINTER_SWITCH = 0x695d70;  // "-nointro" literal
static const uintptr_t SWAT_G_MENU_DAT_UPPER = 0x696468;  // same, upper-case
static const uintptr_t SWAT_G_CONSOLE_COMMAND_TABLE = 0x698060;  // {name, func, help} x44 + terminator
static const uintptr_t SWAT_G_CONSOLE_TABLE_FUNC0 = SWAT_G_CONSOLE_COMMAND_TABLE + 4;  // &entry[0].func
static const uintptr_t SWAT_STR_CONSOLE_CARET = 0x698a28;  // "|" the game console draw appends at line end
static const uintptr_t SWAT_G_RM_RESOLVE_PROPERTY_TABLE = 0x6aa1fc;  // 0x0c rows: code, direction/flag, property-key pointer
static const uintptr_t SWAT_G_CONSOLE_SUFFIX = 0x6b02a4;  // console suffix global (fs object name suffix)
static const uintptr_t SWAT_G_PENGINE = 0x6b0448;  // g_pEngine head ptr (Enhanced aliases: g_viewApp, g_limitApp, g_patchEngineHead, g_joinLog)
static const uintptr_t SWAT_G_GAME_TIME = 0x6b044c;  // accumulated game-time seconds (frame update)
static const uintptr_t SWAT_STR_CDKEY_REGISTRY_PATH = 0x6b363c;  // "SOFTWARE\WON\CDKeys"
static const uintptr_t SWAT_STR_EMPTY = 0x6c0d28;  // game's empty-string literal
static const uintptr_t SWAT_G_SCREENSIZE_W = 0x6c0d60;  // -screensize ints the engine parser discards (QoL writes them)
static const uintptr_t SWAT_G_SCREENSIZE_H = 0x6c0d64;
static const uintptr_t SWAT_G_DISPLAY_W = 0x6c0d68;  // native display size the engine starts with
static const uintptr_t SWAT_G_DISPLAY_H = 0x6c0d6c;
static const uintptr_t SWAT_G_NO_P2P = 0x6c0dd8;  // -nop2p / qol_nop2p flag
static const uintptr_t SWAT_G_ENGINE = 0x6c0ddc;  // engine object ptr (Enhanced aliases: g_wheelGame, g_rmApp, g_joinApp, g_ofcCoverChoiceGame)
static const uintptr_t SWAT_G_SPLASH_HWND = 0x6c0de8;  // splash dialog HWND global
static const uintptr_t SWAT_G_WON_UNRELIABLE = 0x6c9260;  // -wonunreliable / qol_wonunreliable flag
// AI tuning globals filled by SWAT_FN_BIG_4E7BC0 from the config table (stored as value*2/3)
static const uintptr_t SWAT_G_AI_MAX_VIEW_RANGE = 0x6a76ec;  // MaxViewRange (game default 1000)
static const uintptr_t SWAT_G_AI_REACT_SHORT = 0x6a7718;     // SuspectReactionRange_Short (250)
static const uintptr_t SWAT_G_AI_REACT_MED = 0x6a771c;       // SuspectReactionRange_Med (750)
static const uintptr_t SWAT_G_AI_THREAT_FLASHBANG = 0x6a7756; // Flashbang stimulus threat (150)
static const uintptr_t SWAT_G_AI_THREAT_YELL = 0x6a775a;      // YellAtSuspect stimulus threat (45)
static const uintptr_t SWAT_G_AI_SOUND_UNITS = 0x6a7764;      // UnitsPerSoundDecay (75)
static const uintptr_t SWAT_G_AI_SOUND_DECAY = 0x6a7768;      // DecayPerSecond (5)
static const uintptr_t SWAT_G_AI_REMEMBER_SOUND = 0x6a776a;   // RememberSound (-100)
static const uintptr_t SWAT_G_EDIT_PROMPTS = 0x6ca380;  // -editprompts flag
static const uintptr_t SWAT_G_ENGINE_HEAD_DATA = 0x6cad10;  // static engine-head struct the ptr above points at (fallback base in qol/gamefix)
static const uintptr_t SWAT_G_UI_REGISTRY = 0x6cad18;  // live UI object list reached through this ptr (array +4, count +8; shell.cpp menu scan)
static const uintptr_t SWAT_G_DD_DRIVER_GUID = 0x6cae18;  // driver GUID buffer (BSS, enumeration-filled)
static const uintptr_t SWAT_G_WON_CLIENT = 0x73f768;  // published WON client ptr
static const uintptr_t SWAT_EXE_IMAGE_END = 0x750000;
