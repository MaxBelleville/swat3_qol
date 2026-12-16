// Canonical registry of SWAT 3 (v2.1) absolute addresses: every hard-coded
// hex pointer in the ASI and renderer code resolves to a name here.
//
// Sources: our own reverse-engineering notes (notes/game-facts.md,
// notes/16bit-color-sites.md, renderer-re-notes.md) and the SWAT3Enhanced
// decompile (SWAT3Enhancedv1/source/game.json + src comments — the
// "Enhanced" section at the bottom is theirs, for the phase-4 port).
// Variants (800x600/1366/1920/4GB/no-menu exes) differ only in a few
// immediates/strings, never in these addresses (verified by byte-diff).
//
// Naming: SWAT_FN_* functions, SWAT_G_* globals/data, SWAT_VT_* vtables,
// SWAT_STR_* string literals, SWAT_SITE_* mid-function patch sites
// (expressed as BaseFunction + offset where the containing function is
// known), SWAT_EXE_* image facts.
//
// Add new findings here (never inline a new hex address in code). If a
// name here is later found wrong, fix the VALUE here only.
#pragma once
#include <stdint.h>

static const uintptr_t SWAT_EXE_BASE = 0x400000;
static const uintptr_t SWAT_EXE_IMAGE_END = 0x750000;

// ---- engine / app globals --------------------------------------------------
static const uintptr_t SWAT_G_ENGINE = 0x6c0ddc;            // engine object ptr (Enhanced aliases: g_wheelGame, g_rmApp, g_joinApp, g_ofcCoverChoiceGame)
static const uintptr_t SWAT_G_PENGINE = 0x6b0448;           // g_pEngine head ptr (Enhanced aliases: g_viewApp, g_limitApp, g_patchEngineHead, g_joinLog)
static const uintptr_t SWAT_G_ENGINE_HEAD_DATA = 0x6cad10;  // static engine-head struct the ptr above points at (fallback base in qol/gamefix)
static const uintptr_t SWAT_G_DISPLAY_W = 0x6c0d68;         // native display size the engine starts with
static const uintptr_t SWAT_G_DISPLAY_H = 0x6c0d6c;
static const uintptr_t SWAT_G_SCREENSIZE_W = 0x6c0d60;      // -screensize ints the engine parser discards (QoL writes them)
static const uintptr_t SWAT_G_SCREENSIZE_H = 0x6c0d64;
static const uintptr_t SWAT_G_NO_P2P = 0x6c0dd8;            // -nop2p / qol_nop2p flag
static const uintptr_t SWAT_G_WON_UNRELIABLE = 0x6c9260;    // -wonunreliable / qol_wonunreliable flag
static const uintptr_t SWAT_G_EDIT_PROMPTS = 0x6ca380;      // -editprompts flag
static const uintptr_t SWAT_G_SKIP_INTRO_FLAG = 0x69525c;   // cleared by the "-nointro" switch (string next door)
static const uintptr_t SWAT_G_MENU_DAT_LOWER = 0x695560;    // menu .dat name buffer, lower-case ("m1nu.dat" style, 9 bytes)
static const uintptr_t SWAT_G_MENU_DAT_UPPER = 0x696468;    // same, upper-case
static const uintptr_t SWAT_STR_NOINTER_SWITCH = 0x695d70;  // "-nointro" literal
static const uintptr_t SWAT_STR_EMPTY = 0x6c0d28;           // game's empty-string literal
static const uintptr_t SWAT_STR_CONSOLE_CARET = 0x698a28;   // "|" the game console draw appends at line end
static const uintptr_t SWAT_G_CONSOLE_SUFFIX = 0x6b02a4;    // console suffix global (fs object name suffix)
static const uintptr_t SWAT_G_CONSOLE_COMMAND_TABLE = 0x698060;  // {name, func, help} x44 + terminator
static const uintptr_t SWAT_G_CONSOLE_TABLE_FUNC0 = SWAT_G_CONSOLE_COMMAND_TABLE + 4;   // &entry[0].func

// ---- vtables ---------------------------------------------------------------
static const uintptr_t SWAT_VT_EPROMPT = 0x663b04;          // prompt element (name at +0x68)
static const uintptr_t SWAT_VT_KEYMAP_PROMPT = 0x664420;    // Keyboard Mapping capture prompt
static const uintptr_t SWAT_VT_MENU_ELEMENT = 0x65ff9c;     // game's own command-menu HUD element
static const uintptr_t SWAT_VT_FLASHLIGHT_LIGHT = 0x6659fc; // player flashlight light object (152 bytes)
static const uintptr_t SWAT_VT_WHEEL_DOOR = 0x668914;       // regular door vtable (incremental doors check)
static const uintptr_t SWAT_VT_RM_FIELD_IMAGE = 0x663aec;   // briefing image field vtable (RMField::Apply)
static const uintptr_t SWAT_VT_RM_FIELD_TEXT = 0x663d88;    // briefing text field vtable
static const uintptr_t SWAT_VT_VEC8 = 0x65d3b4;             // vector-of-8-byte-elements class vtable
static const uintptr_t SWAT_VT_VEC8_BASE = 0x65d3a4;        // VEC8 base vtable (derived = base+0x10)
static const uintptr_t SWAT_VT_GROWBUF = 0x65d4ec;          // growable-buffer class vtable (ctor 0x409a90)
static const uintptr_t SWAT_VT_406E10_BASE = 0x65d51c;      // base vtable set by ctor 0x406e10
static const uintptr_t SWAT_VT_406E10_FINAL = 0x65ecdc;     // final vtable installed by 0x44ebc0 in that ctor chain
static const uintptr_t SWAT_VT_BLOB_MID = 0x65eecc;         // intermediate vptr set first by blob ctor 0x462110
static const uintptr_t SWAT_VT_ENGINE = 0x65d444;           // engine/app object vtable (ctor 0x403dd0)
static const uintptr_t SWAT_VT_WON_CLIENT = 0x666638;       // WON.net client object vtable (engine+0x800)
static const uintptr_t SWAT_VT_WON_CLIENT_SUB = 0x666648;   // embedded secondary vptr at client+0xc0
static const uintptr_t SWAT_VT_WON_BACKEND_LIST = 0x666608; // list backend vtable (param3=0, 0x48 bytes)

// ---- functions we call / hook ----------------------------------------------
static const uintptr_t SWAT_FN_IS_KIND_OF = 0x434780;       // M71HitEntity::IsKindOf(cls) (Enhanced)
static const uintptr_t SWAT_FN_WORLD_TRACE = 0x46f8b0;      // world trace: (res, from, to, ignore, flags, n)
static const uintptr_t SWAT_FN_TEXT_SET = 0x460fa0;         // RMText::Assign / UI set-text (Enhanced)
// data-file section parsers (see notes/swat-exe-functions.md)
static const uintptr_t SWAT_FN_AMMO_DEFS_LOAD = 0x4015a0;       // AmmoDefs section loader
static const uintptr_t SWAT_FN_AMMO_VS_BODY_PARSE = 0x4018b0;   // AmmoVsBody section parser (33 values)
static const uintptr_t SWAT_FN_AMMO_VS_MATERIALS_PARSE = 0x401a60; // AmmoVsMaterials section parser (12 values)
static const uintptr_t SWAT_FN_TABLE_ENTRY_COPY = 0x401ef0;     // 20-byte table entry copy-assign (3 dwords + 2 RMText)
static const uintptr_t SWAT_FN_CALL_N_TIMES = 0x401f40;         // call function pointer N times (construct-in-place helper)
static const uintptr_t SWAT_STR_EMPTY = 0x6c0d28;               // shared empty-string sentinel (null text -> this)
// core container/utility classes, batch 2 (notes/swat-exe-functions.md)
static const uintptr_t SWAT_FN_VEC8_PUSH_BACK = 0x402160;       // vector<8-byte elem> push_back (grow via vtable slot 1)
static const uintptr_t SWAT_FN_VEC8_DTOR = 0x4021e0;            // vector dtor: reset vptr, EM_FREE(data)
static const uintptr_t SWAT_FN_VEC8_SCALAR_DELETING_DTOR = 0x402200; // dtor + free-if-flag (vtable slot 0)
static const uintptr_t SWAT_FN_VEC8_RESET_VPTR = 0x4022d0;      // *this = 0 (vtable slot only)
static const uintptr_t SWAT_FN_NOOP_A = 0x403300;               // empty stub (~180 callers; retail log-macro sink)
static const uintptr_t SWAT_FN_NOOP_B = 0x405940;               // second empty stub (~70 callers; retail log-macro sink)
static const uintptr_t SWAT_FN_REF_RELEASE = 0x4037c0;          // refcount release: --[this+1], at 0 call vtbl[0](1)
static const uintptr_t SWAT_FN_CAPTURE_SET = 0x405c10;          // UI capture setter (SetCapture on first grab; slot +0x4b8)
static const uintptr_t SWAT_FN_CAPTURE_GET = 0x405c70;          // UI capture holder getter (+0x4b8)
static const uintptr_t SWAT_FN_RETURN0_STUB = 0x406300;         // return-0 default virtual
static const uintptr_t SWAT_FN_DERIVED_CTOR_406E10 = 0x406e10;  // ctor: vptr=SWAT_VT_406E10_BASE, [6]=0, base-chain call
static const uintptr_t SWAT_FN_RMTEXT_ASSIGN_CSTR = 0x4093c0;   // *this=0 then RMText::Assign(cstr or empty)
static const uintptr_t SWAT_FN_GROWBUF_CTOR = 0x409a90;         // growbuf ctor (vtable SWAT_VT_GROWBUF, size hint >=1)
static const uintptr_t SWAT_FN_GROWBUF_DTOR = 0x409ac0;         // growbuf dtor (free buffer when deleting flag)
static const uintptr_t SWAT_FN_NAME_TABLE_GET = 0x40a040;       // 3x42-entry name tables at +0x2c/+0xd4/+0x17c (bullet-hit caller only)
static const uintptr_t SWAT_FN_PURECALL_STUB = 0x629ec7;        // MSVC pure-virtual trap (__amsg_exit 0x19)
// cloneable base class (vtable SWAT_VT_406E10_BASE), batch 3
static const uintptr_t SWAT_FN_CLONEABLE_SET_ENABLED = 0x406c40;   // [this+4] = 1
static const uintptr_t SWAT_FN_CLONEABLE_GET_ENABLED = 0x406c50;   // return [this+4]
static const uintptr_t SWAT_FN_CLONEABLE_GET_NAME = 0x406c60;      // return &SWAT_STR_EMPTY
static const uintptr_t SWAT_FN_CLONEABLE_CLEAR_18 = 0x406cc0;      // [this+0x18] = 0
static const uintptr_t SWAT_FN_CLONEABLE_ACTIVATE = 0x406cd0;      // if enabled: vec_push(Clone()); return 1
static const uintptr_t SWAT_FN_CLONEABLE_INVOKE = 0x406db0;        // call vtable[6]() discard result
static const uintptr_t SWAT_FN_CLONEABLE_RETURN1 = 0x406dc0;       // return 1 (default-true predicate)
static const uintptr_t SWAT_FN_CLONEABLE_SCALAR_DELETING_DTOR = 0x406df0; // dtor 0x406e10 + free-if-flag
static const uintptr_t SWAT_FN_CLONEABLE_CLONE = 0x406d00;         // clone factory: new 0x28, copy fields, construct
static const uintptr_t SWAT_FN_VEC_PUSH_BACK = 0x555d10;          // generic dword-vector push_back (growbuf list)
// AmmoDefs/data-table internals, batch 16
static const uintptr_t SWAT_FN_AMMOVSBODY_TOKEN_PARSE = 0x401120;     // "(pct, pct, LTL|small|large)" -> {f, enum, f}
static const uintptr_t SWAT_FN_AMMOVSMATERIALS_TOKEN_PARSE = 0x401260; // "(pct, mat, mat)" -> {f, text, text}
static const uintptr_t SWAT_FN_DATATABLE_FIND = 0x401350;             // BST key lookup -> object ptr or 0
static const uintptr_t SWAT_FN_AMMODEFS_CLEANUP = 0x401c30;           // destroy 33-entry array + strings
static const uintptr_t SWAT_FN_AMMODEFS_LINE_PARSE = 0x401ca0;        // 9-token AmmoDefs line parser
static const uintptr_t SWAT_FN_VEC8_BASE_DTOR = 0x402020;             // VEC8 base dtor (vptr SWAT_VT_VEC8_BASE)
static const uintptr_t SWAT_FN_BST_INSERT = 0x402080;                 // BST insert u16 node (loader index builder)
// animation section loader + vec8 subclasses + ini getter, batch 17
static const uintptr_t SWAT_FN_ANIMATION_SECTION_LOAD = 0x402610;     // [Animation] section loader (fatal if missing)
static const uintptr_t SWAT_FN_ANIMATION_ENTRY_CTOR = 0x4029c0;       // animation entry ctor (sub-vptr 0x65d3fc)
static const uintptr_t SWAT_FN_ANIMATION_ENTRY_DTOR = 0x402a40;       // animation entry dtor (member releases)
static const uintptr_t SWAT_FN_ANIMATION_LINE_PARSE = 0x402b00;       // sscanf line parse (region/type enums)
static const uintptr_t SWAT_FN_DATATABLE_FIND_EX = 0x4024d0;          // BST find variant w/ optional index out-param
static const uintptr_t SWAT_FN_VEC8_SUBCLASS_DTOR_A = 0x402310;       // vec8 subclass dtor (vptrs 0x65d390/0x65d3ac)
static const uintptr_t SWAT_FN_VEC8_SUBOBJ_DTOR_A = 0x402fe0;         // sub-object dtor (vptr 0x65d3fc)
static const uintptr_t SWAT_FN_VEC8_SUBOBJ_DTOR_B = 0x4030f0;         // sub-object dtor (vptr 0x65d3ec)
static const uintptr_t SWAT_FN_VEC8_SUBCLASS_DTOR_B = 0x4031a0;       // vec8 subclass dtor (vptrs 0x65d3d8/0x65d3f4)
static const uintptr_t SWAT_FN_SMARTOBJ_RESET = 0x403730;             // release +0x10 refcounted obj + +4 smart-string, zero fields
static const uintptr_t SWAT_FN_INI_GET_STRING = 0x4043b0;             // ini string getter (key -> value object)
// MSVC CRT helpers (statically linked runtime, batch 3)
static const uintptr_t SWAT_FN_CRT_FPU_CTRL_WORD = 0x638965;      // fstcw getter
static const uintptr_t SWAT_FN_CRT_FPU_STATUS_WORD_A = 0x638948;  // fnstsw getter (twin of _B)
static const uintptr_t SWAT_FN_CRT_FPU_STATUS_WORD_B = 0x638956;  // fnstsw getter (twin of _A)
static const uintptr_t SWAT_FN_CRT_BIGNUM_SHR1 = 0x637e30;        // 96-bit integer >>1 across 3 dwords
static const uintptr_t SWAT_FN_CRT_BIGNUM_SHL1 = 0x637e02;        // 96-bit integer <<1 across 3 dwords
static const uintptr_t SWAT_FN_CRT_ADD_CARRY = 0x637d83;          // overflow-checked u32 add (returns carry)
static const uintptr_t SWAT_FN_CRT_TABLE_FIND = 0x637d46;         // linear search 12-byte records by key@+4
static const uintptr_t SWAT_FN_CRT_ISCTYPE = 0x637a8d;            // ctype bit predicate (tables 0x742280/0x6bda62)
static const uintptr_t SWAT_FN_CRT_FPCLASSIFY = 0x6378bd;         // double fpclassify by exp/mantissa bits
static const uintptr_t SWAT_FN_CRT_LDEXP_HELPER = 0x637894;       // rebuild double with biased exponent
static const uintptr_t SWAT_FN_CRT_UNLOCK_HELPER = 0x637547;      // LeaveCriticalSection on CRT lock table
static const uintptr_t SWAT_FN_CRT_LOCK_HELD_QUERY = 0x6370cd;    // lock[id] byte & 0x40 (held flag)
static const uintptr_t SWAT_FN_CRT_INT96_IS_ZERO = 0x636100;      // 3xu32 all zero?
static const uintptr_t SWAT_FN_CRT_INT96_ZERO = 0x6360f4;         // zero 3 dwords
static const uintptr_t SWAT_FN_CRT_INT96_COPY = 0x6360d9;         // copy 3 dwords
static const uintptr_t SWAT_FN_CRT_MASK_EMPTY_FROM = 0x635fae;    // no bits set at/after bitpos in 3-word mask?
static const uintptr_t SWAT_FN_CRT_IS_GOOD_CODE_PTR = 0x635f7f;   // !IsBadCodePtr
static const uintptr_t SWAT_FN_CRT_IS_GOOD_WRITE_PTR = 0x635f63;  // !IsBadWritePtr
static const uintptr_t SWAT_FN_CRT_IS_GOOD_READ_PTR = 0x635f47;   // !IsBadReadPtr
static const uintptr_t SWAT_FN_CRT_CTYPE_TABLE_CLEAR = 0x6353de;  // zero ctype table 0x742280 + CRT globals
static const uintptr_t SWAT_FN_CRT_LOCK_MAP = 0x6353ab;           // lock-id -> flag map (tentative; CRT init)
static const uintptr_t SWAT_FN_CRT_TABLE_FIND0 = 0x634afa;        // search 12-byte records by field +0
static const uintptr_t SWAT_FN_CRT_GET_EXP_BITS = 0x634488;       // double exponent bits (whole bits if inf/nan)
static const uintptr_t SWAT_FN_CRT_FPU_STATUS_CLASSIFY = 0x63442c; // FPU status bit 0x80000 ? 7 : 1
static const uintptr_t SWAT_FN_CRT_STRNLEN = 0x634279;            // bounded strlen
static const uintptr_t SWAT_FN_CRT_STREAM_READ_U32 = 0x632079;    // cursor += 4, return dword at old cursor
static const uintptr_t SWAT_FN_CRT_STREAM_READ_U16PACK = 0x632096; // cursor variant (verify packing in asm if needed)
static const uintptr_t SWAT_FN_CRT_QUERY_HANDLER = 0x631767;      // call global handler ptr 0x741ea4 if set
// derived blob class behind the cloneable base (vtable SWAT_VT_406E10_FINAL), batch 5
static const uintptr_t SWAT_FN_BLOB_APPEND = 0x44e710;            // set header fields + append bytes to growable buffer (+0x10)
static const uintptr_t SWAT_FN_BLOB_SET_VPTR = 0x44ebc0;          // *this = &SWAT_VT_406E10_FINAL (ctor tail)
static const uintptr_t SWAT_FN_BLOB_SCALAR_DELETING_DTOR = 0x44eba0; // vptr=final; free-if-flag (buffer not freed here)
static const uintptr_t SWAT_FN_BLOB_CLEAR = 0x44eec0;             // [this+4] = 0 (derived slot-2 override)
static const uintptr_t SWAT_FN_BLOB_MID_DTOR_BODY = 0x462110;     // mid dtor: mid vptr, release 2 members, blob vptr tail
static const uintptr_t SWAT_FN_BLOB_MEMBER_RELEASE = 0x44ebe0;    // refcount release variant (count at +0x14)
static const uintptr_t SWAT_FN_MID_SCALAR_DELETING_DTOR = 0x4620f0; // mid slot0: dtor body + free-if-flag
static const uintptr_t SWAT_FN_MID_CLEAR = 0x464100;              // mid slot2: clear both members, [this+4]=0
static const uintptr_t SWAT_FN_MID_ANY_PRED = 0x4621b0;           // mid slot4: memberA.slot4(x)+memberB.slot4(x) > 0
static const uintptr_t SWAT_FN_MID_FWD_A5 = 0x462050;             // mid slot5: forward to +0x18 member slot5
static const uintptr_t SWAT_FN_MID_FWD_A7 = 0x462060;             // mid slot7: forward to +0x18 member slot7
static const uintptr_t SWAT_FN_MID_FWD_B8 = 0x462070;             // mid slot8: forward to +0x1c member slot8 (null -> 0)
static const uintptr_t SWAT_FN_MID_FWD_BOTH9 = 0x462080;          // mid slot9: forward 4 params to both members slot9
// startup chain: entry -> WinMain -> engine ctor -> framework loop (notes/swat-exe-functions.md)
static const uintptr_t SWAT_FN_CRT_ENTRY = 0x62cb1d;              // MSVC WinMainCRTStartup (PE entry point)
static const uintptr_t SWAT_FN_WINMAIN = 0x4034d0;                // WinMain: mutex, preflight dialog, cmdline, framework run
static const uintptr_t SWAT_FN_CDKEY_PREFLIGHT = 0x4037e0;        // CD-key check (0 ok, -1 invalid, -2 no registry)
static const uintptr_t SWAT_FN_WINMAIN_PREFLIGHT = SWAT_FN_CDKEY_PREFLIGHT; // alias (early misnomer)
static const uintptr_t SWAT_FN_CDKEY_DIALOG_PROC = 0x4039c0;      // dialog 237: 5-segment key entry
static const uintptr_t SWAT_FN_PREFLIGHT_DIALOG_PROC = SWAT_FN_CDKEY_DIALOG_PROC; // alias
static const uintptr_t SWAT_FN_FRAMEWORK_RUN = 0x557a20;          // register class, create window, argv, message loop
static const uintptr_t SWAT_FN_FRAMEWORK_SHUTDOWN = 0x5578c0;     // post-loop teardown + DestroyWindow
static const uintptr_t SWAT_FN_FRAMEWORK_WNDPROC = 0x557f80;      // default WndProc forwarding to engine vtable
static const uintptr_t SWAT_FN_APP_INIT = 0x403d60;               // new(0x804) + engine ctor wrapper
static const uintptr_t SWAT_FN_ENGINE_CTOR = 0x403dd0;            // engine ctor (argv switches, winsock, video obj)
static const uintptr_t SWAT_STR_WINDOW_CLASS = 0x69556c;          // "Swat3Window" (class + mutex name)
// CD-key check chain (batch 7)
static const uintptr_t SWAT_FN_CDKEY_REGISTRY_CHECK = 0x5a42c0;   // read SOFTWARE\WON\CDKeys, validate
static const uintptr_t SWAT_FN_CDKEY_VALIDATE = 0x5a3f90;         // key validator (per-segment check)
static const uintptr_t SWAT_FN_CDKEY_FLAG_GET = 0x5a4490;         // validity flag bit from fetched registry object
static const uintptr_t SWAT_FN_REGISTRY_READER_CTOR = 0x5b91c0;   // registry reader object ctor (vtable 0x666820)
static const uintptr_t SWAT_FN_REGISTRY_FETCH = 0x5b9580;         // fetch named registry value (smart object out)
static const uintptr_t SWAT_FN_RMSTRING_ASSIGN = 0x5a3620;        // refcounted smart-string copy-assign
static const uintptr_t SWAT_FN_RMSTRING_RELEASE = 0x484a40;       // smart-string release (refcount byte at data[-1])
static const uintptr_t SWAT_STR_CDKEY_REGISTRY_PATH = 0x6b363c;   // "SOFTWARE\WON\CDKeys"
// WON.net client object (engine+0x800), batch 8
static const uintptr_t SWAT_FN_WON_CLIENT_CTOR = 0x5aeb80;        // ctor(1,1,0): base ctors, backend select by param3
static const uintptr_t SWAT_FN_WON_CLIENT_SETUP = 0x5aeaa0;       // assign global string, publish SWAT_G_WON_CLIENT, WSAStartup
static const uintptr_t SWAT_FN_WON_CLIENT_INIT = 0x5aef40;        // vtable slot1 one-time init
static const uintptr_t SWAT_FN_WON_VERSION_CHECK = 0x5aee70;      // wonapiversion.txt marker check (once)
static const uintptr_t SWAT_FN_WON_BACKEND_LIST_CTOR = 0x5b40f0;  // list backend ctor (critical section +0x18)
static const uintptr_t SWAT_FN_WON_BACKEND_FULL_CTOR = 0x5b4850;  // full backend ctor (0xe0, containers)
static const uintptr_t SWAT_FN_WSASTARTUP_REFCOUNTED = 0x5af960;  // WSAStartup(1.1) refcounted guard
static const uintptr_t SWAT_FN_ONCE_INVOKE_VT0 = 0x5b9b20;        // if !byte+5: set flags, call vtable[0]()
static const uintptr_t SWAT_G_WON_CLIENT = 0x73f768;              // published WON client ptr
// engine vtable tick chain (SWAT_VT_ENGINE slots), batch 9
static const uintptr_t SWAT_FN_ENGINE_MOUSE_TICK = 0x405c90;      // vtbl+0x58: per-frame mouse dispatch (capture-aware)
static const uintptr_t SWAT_FN_UI_DISPATCH_POINT = 0x425070;      // broadcast point to element list until handled
static const uintptr_t SWAT_FN_UI_ELEMENT_MOUSEMOVE = 0x409d60;   // tail-call element vtable+0x20
static const uintptr_t SWAT_FN_FRAMEWORK_FRAME = 0x5571a0;        // loop frame step: vtbl+0x70(timeGetTime) + presents
static const uintptr_t SWAT_FN_ENGINE_FRAME_UPDATE = 0x4059d0;    // vtbl+0x70: dt/timescale/game-time/subticks/stats
static const uintptr_t SWAT_FN_ENGINE_MESSAGE = 0x405900;         // vtbl+0x74: WM_COMMAND pre-dispatch (quit menu id)
static const uintptr_t SWAT_FN_ENGINE_COMMAND = 0x407d10;         // vtbl slot1: menu/command switch (lanlobby/wonhq/modes)
static const uintptr_t SWAT_FN_ENGINE_ERROR_POPUP = 0x557040;     // vtbl slot21: MessageBox + deferred cleanup
static const uintptr_t SWAT_G_GAME_TIME = 0x6b044c;               // accumulated game-time seconds (frame update)
// stock DirectDraw video init (batch 10)
static const uintptr_t SWAT_FN_VIDEO_INIT = 0x55b6a0;             // mode select + DirectDrawCreate + QI IDD4 + renderer alloc
static const uintptr_t SWAT_FN_VIDEO_ENUM_MODES = 0x55d690;       // EnumDisplayModes + per-mode surface probes
static const uintptr_t SWAT_FN_RENDERER_MODE3_CTOR = 0x57ab10;    // software renderer ctor (0x240ee8, color tables)
static const uintptr_t SWAT_FN_RENDERER_STD_CTOR = 0x57a3e0;      // hardware renderer ctor (0x11fefc, modes 1/2)
static const uintptr_t SWAT_VT_RENDERER_SW = 0x665b78;            // software renderer vtable (7 slots)
static const uintptr_t SWAT_VT_RENDERER_HW = 0x665b40;            // hardware renderer vtable (16 slots read)
static const uintptr_t SWAT_VT_RENDERER_BASE = 0x665b5c;          // shared base vtable set during renderer destruction
static const uintptr_t SWAT_FN_RENDERER_SCALAR_DELETING_DTOR = 0x57ad30; // shared slot0: body + free-if-flag
static const uintptr_t SWAT_FN_RENDERER_DTOR_BODY = 0x57ad50;     // vptr=base, destroy 100-elem array member
static const uintptr_t SWAT_FN_ARRAY_CONSTRUCT = 0x62a5a5;        // array construct helper (elem size/count/ctor/dtor)
static const uintptr_t SWAT_FN_ARRAY_DESTROY = 0x62a4c7;          // array destroy helper (dtor loop + cleanup)
static const uintptr_t SWAT_FN_JOIN_ROSTER_ENTRY_CTOR = 0x436a10; // JoinRoster entry ctor (0x374; engine+0x4dc + manager list)
static const uintptr_t SWAT_FN_SUBSYSTEM_CTOR = SWAT_FN_JOIN_ROSTER_ENTRY_CTOR; // alias (early placeholder name)
static const uintptr_t SWAT_FN_JOIN_ROSTER_SUBENTRY_CTOR = 0x436bc0; // 0x24-byte sub-entry init (13-entry array at +0x120)
static const uintptr_t SWAT_FN_ROSTER_FIND_OR_CREATE = 0x43eec0;  // packet type 0xc: find-or-create roster entry
static const uintptr_t SWAT_GUID_DDRAW4 = 0x66b900;               // IID_IDirectDraw4 (9C59509A-39BD-11D1-8C4A-00C04FD930C5)
static const uintptr_t SWAT_G_DD_DRIVER_GUID = 0x6cae18;          // driver GUID buffer (BSS, enumeration-filled)
static const uintptr_t SWAT_FN_ENGINE_VIDEO_START = 0x4049a0;     // mode pick (global or engine+0x664) -> VIDEO_INIT -> SET_MODE -> splash
static const uintptr_t SWAT_FN_SPLASH_DIALOG_PROC = 0x405810;     // dialog 242 proc (progress-bar splash; confirmed)
static const uintptr_t SWAT_FN_ENGINE_DTOR_BODY = 0x404630;       // engine teardown (members in reverse order)
static const uintptr_t SWAT_FN_VEC8_SUBCLASS_DTOR_C = 0x404530;   // vec8-family dtor body (vptr 0x65d4fc)
static const uintptr_t SWAT_FN_PAUSE_ENTER = 0x405950;            // pause counter++ (sound/channel suspend at 1)
static const uintptr_t SWAT_FN_PAUSE_LEAVE = 0x4059b0;            // pause counter-- (resume at 0)
static const uintptr_t SWAT_FN_CAPTURE_RELEASE = 0x405c50;        // clear capture slot + ReleaseCapture()
static const uintptr_t SWAT_FN_LIST_INSERT = 0x406310;            // find-free slot else push_back
static const uintptr_t SWAT_FN_LIST_REMOVE = 0x406350;            // zero list slot by value
static const uintptr_t SWAT_FN_LIST_REMOVE_RELEASE = 0x406380;    // zero list slot + destroy object
static const uintptr_t SWAT_FN_ENGINE_COND_FORWARD = 0x4063c0;    // if [+0x4c4] forward to 0x46ece0
static const uintptr_t SWAT_FN_BRIGHTNESS_UP = 0x406520;          // +0x778 += 10 clamp 100, apply (tentative)
static const uintptr_t SWAT_FN_BRIGHTNESS_DOWN = 0x406550;        // +0x778 -= 10 clamp 10, apply (tentative)
static const uintptr_t SWAT_FN_STRING_INTERN = 0x406580;          // BST insert-or-find string interning
static const uintptr_t SWAT_FN_SCREEN_STACK_OP = 0x406720;        // screen push/activate transition (tentative)
static const uintptr_t SWAT_FN_SCREEN_POP = 0x4068f0;             // deactivate top screen, resume previous
static const uintptr_t SWAT_FN_SCREEN_STACK_CLEAR = 0x4069d0;     // pop screens until empty
static const uintptr_t SWAT_FN_START_SINGLE_PLAYER = 0x406a00;    // mission launch: player0 setup + world init
static const uintptr_t SWAT_FN_START_FROM_PARAMS = 0x406e30;      // param-struct variant of mission launch
static const uintptr_t SWAT_FN_WORLD_INIT = 0x406ff0;             // seed, STATE_ENTER(7), world subsystem allocs
// lazy data-table getters + stop/mission flow, batch 19
static const uintptr_t SWAT_FN_STOP_GAME = 0x4071d0;              // destroy world objects + roster cleanup
static const uintptr_t SWAT_FN_FORWARD_449A90 = 0x407410;         // tail-thunk to 0x449a90 (3 args)
static const uintptr_t SWAT_FN_STOP_GAME_CLEANUP = 0x407430;      // menu/table teardown (+0x4f8 pair release)
static const uintptr_t SWAT_FN_MENU_TEARDOWN = 0x4075a0;          // menu/table teardown (no +0x4f8 block)
static const uintptr_t SWAT_FN_GET_STRING_TABLE = 0x4076a0;       // lazy StringDataTable (strings.dat, +0x7dc)
static const uintptr_t SWAT_FN_DESTROY_STRING_CONFIG_TABLES = 0x407710; // release String + Config tables
static const uintptr_t SWAT_FN_GET_MENUSTRINGS_TABLE = 0x407750;  // lazy MenuStrings table (+0x7e0)
static const uintptr_t SWAT_FN_GET_CONFIG_TABLE = 0x4077c0;       // lazy ConfigDataTable (+0x7f4)
static const uintptr_t SWAT_FN_GET_DIALOG_TABLE = 0x407830;       // lazy DialogDataTable (+0x7c8)
static const uintptr_t SWAT_FN_GET_MAPLOAD_TABLE = 0x4078f0;      // lazy MapLoadDataTable (+0x7e8)
static const uintptr_t SWAT_FN_GET_OFFICER_TABLE = 0x407950;      // lazy OfficerDataTable (+0x7ec)
static const uintptr_t SWAT_FN_GET_CHAR_TABLE = 0x407ba0;         // lazy CharDataTable (+0x7f0)
static const uintptr_t SWAT_FN_GET_AMMO_TABLE = 0x4079b0;         // lazy AmmoDataTable (ammodefs.dat, +0x7c0)
static const uintptr_t SWAT_FN_GET_GUN_TABLE = 0x4079f0;          // lazy GunDataTable (+0x7cc)
static const uintptr_t SWAT_FN_GET_ARMOR_TABLE = 0x407a30;        // lazy ArmorDataTable (+0x7d0)
static const uintptr_t SWAT_FN_GET_SKIN_TABLE = 0x407a60;         // lazy SkinDataTable (+0x7b8)
static const uintptr_t SWAT_FN_GET_EFFECT_TABLE = 0x407aa0;       // lazy EffectDataTable (+0x7c4)
static const uintptr_t SWAT_FN_GET_SPRITE_TABLE = 0x407ae0;       // lazy SpriteDataTable (+0x7bc)
static const uintptr_t SWAT_FN_GET_CAMO_TABLE = 0x407b20;         // lazy CamoDataTable (+0x7d4)
static const uintptr_t SWAT_FN_GET_MPMODEL_TABLE = 0x407b60;      // lazy MPModelDataTable (+0x7d8)
static const uintptr_t SWAT_FN_GET_FIELD_7F8 = 0x407c00;          // return [this+0x7f8]
static const uintptr_t SWAT_FN_GET_FIELD_7FC = 0x407c10;          // return [this+0x7fc]
static const uintptr_t SWAT_FN_GET_FIELD_7AC = 0x407c20;          // return [this+0x7ac]
static const uintptr_t SWAT_FN_ENSURE_MENU_SCREEN = 0x4081a0;     // create Menu.dat screen + prompt_nosound once
static const uintptr_t SWAT_FN_TWOSTRING_ENTRY_CTOR = 0x408a30;   // two-string entry ctor (type=5)
static const uintptr_t SWAT_FN_TWOSTRING_ENTRY_DTOR = 0x408ad0;   // two-string entry dtor (5 releases)
static const uintptr_t SWAT_FN_DISCONNECT_TO_MENU = 0x408b50;     // stop game -> menu + disconnect prompt
static const uintptr_t SWAT_FN_RETURN_TO_MENU = 0x408c90;         // state resolution back to menu/mission
static const uintptr_t SWAT_FN_BUILD_DEBRIEF_SCREEN = 0x409070;   // CareerDebrief/Dead/Lose screen pick
static const uintptr_t SWAT_FN_POST_MISSION_DISPATCH = 0x4093f0;  // post-mission probes + command queue (tentative)
// smart-string core + name tables + font loader, batch 20
static const uintptr_t SWAT_FN_POSTMISSION_ACTOR_MARK = 0x409680; // actor flag marking by table byte (tentative)
static const uintptr_t SWAT_FN_VEC8_SUBOBJ_DTOR_C = 0x4098d0;     // sub-object dtor (vptr 0x65d4fc)
static const uintptr_t SWAT_FN_VEC8_SUBOBJ_DTOR_D = 0x409980;     // sub-object dtor (vptr 0x65d4f4)
static const uintptr_t SWAT_FN_VEC8_SUBOBJ_DTOR_E = 0x409a30;     // sub-object dtor (vptr 0x65d4d4)
static const uintptr_t SWAT_FN_GROWBUF_SUBCTOR = 0x409af0;        // growbuf member ctor (vptr 0x65d4f4)
static const uintptr_t SWAT_FN_RMSTRING_RESERVE = 0x409b10;       // smart-string ensure/assign core
static const uintptr_t SWAT_FN_RMSTRING_ALLOC = 0x409c30;         // rounded-up string buffer alloc + register
static const uintptr_t SWAT_FN_NAME_TABLE_GET2 = 0x40a0a0;        // name-table getter II (+0x80/+0x128/+0x1d0; bullet-hit caller)
static const uintptr_t SWAT_FN_LISTOBJ_DTOR = 0x40a120;           // ptr-list dtor (entries [9], special [0xe])
static const uintptr_t SWAT_FN_ARMOR_FIND_OR_LOAD = 0x40a280;     // armor table find-or-load from armor.dat
static const uintptr_t SWAT_FN_VEC8_SUBOBJ_DTOR_F = 0x40a9d0;     // sub-object dtor (vptr 0x65d5bc)
static const uintptr_t SWAT_FN_NAMETABLE_DTOR = 0x40aa70;         // destroy six 21-entry string arrays
static const uintptr_t SWAT_FN_FONT_TABLE_LOAD = 0x40ad20;        // font description loader (tentative; calls 0x40bee0)
// campaigns loader + dualobj subclasses, batch 22
static const uintptr_t SWAT_FN_CAMPAIGNS_FILE_LOAD = 0x410120;    // per-file campaign line parser (tentative)
static const uintptr_t SWAT_FN_CAMPAIGN_SUBOBJ_DTOR_A = 0x410b30; // campaign sub-object dtor (vptr 0x65d77c)
static const uintptr_t SWAT_FN_CAMPAIGN_SUBOBJ_DTOR_B = 0x410b80; // campaign sub-object dtor twin B
static const uintptr_t SWAT_FN_CAMPAIGN_SUBOBJ_DTOR_C = 0x410bd0; // campaign sub-object dtor twin C
static const uintptr_t SWAT_FN_NESTEDLIST_APPLY2 = 0x410c20;      // nested-list match alloc/push (tentative)
static const uintptr_t SWAT_FN_ENGINE_MEMBER_CTOR = 0x410d30;     // startup member ctor (vptr 0x65d784)
static const uintptr_t SWAT_FN_ENGINE_MEMBER_DTOR = 0x410d60;     // engine member dtor (subobj chain 0x65d73c)
static const uintptr_t SWAT_FN_CAMPAIGNS_SCAN = 0x410e40;         // .\\campaigns\\*.dat directory scan + load
static const uintptr_t SWAT_FN_CAMPAIGN_LIST_DTOR = 0x411090;     // campaign list class dtor (vptr 0x65d78c)
static const uintptr_t SWAT_FN_CAMPAIGN_LOAD_BY_INDEX = 0x411110; // load campaign by list index (name -> load)
static const uintptr_t SWAT_FN_CAMPAIGN_OPEN_LOAD = 0x411140;     // campaign open+construct (path builder)
static const uintptr_t SWAT_FN_CAMPAIGN_OBJ_DTOR_A = 0x4112f0;    // campaign object dtor (vptr 0x65d7b4)
static const uintptr_t SWAT_FN_CAMPAIGN_LOAD = 0x411450;          // campaign load/parse
static const uintptr_t SWAT_FN_CAMPAIGN_OBJ_DTOR_B = 0x4116a0;    // campaign object dtor (vptr 0x65d7d8)
static const uintptr_t SWAT_FN_CAMPAIGN_SELECT_APPLY = 0x411720;  // select campaign + nested apply (tentative)
static const uintptr_t SWAT_FN_CAMPAIGN_LOAD2 = 0x4118b0;         // campaign load variant (static-init guard)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65D784 = 0x411b20;     // sub-object dtor (vptr 0x65d784)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65D734 = 0x411ba0;     // sub-object dtor (vptr 0x65d734)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65D73C = 0x411c20;     // sub-object dtor (vptr 0x65d73c)
static const uintptr_t SWAT_FN_CAMPAIGN_SET_VPTR = 0x411d00;      // vptr = 0x65d77c setter
static const uintptr_t SWAT_FN_ENTRY_PREDICATE = 0x411d10;        // flag-inverted vtable[0]() boolean
static const uintptr_t SWAT_FN_STRING_ASSIGN_OR_EMPTY = 0x411d50; // TEXT_SET(param or empty) + release
static const uintptr_t SWAT_FN_SMARTOBJ_DESTROY = 0x411db0;       // destroy *this via slot+4(1)
static const uintptr_t SWAT_FN_PICK_RANDOM_FILTERED = 0x412340;   // filtered random index pick (<=100 candidates)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR4 = 0x412410;        // two-string entry dtor (4 releases)
static const uintptr_t SWAT_FN_WEAPON_LINE_PARSE = 0x412480;      // bounded sscanf line parse (tentative)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65D818 = 0x412690;     // sub-object dtor (vptr 0x65d818)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR = 0x412740;  // dualobj subclass dtor (65d804 chain)
static const uintptr_t SWAT_FN_DUALOBJ_CTOR2 = 0x4127e0;          // dualobj ctor 2 (vptr 0x65d828, sscanf line)
static const uintptr_t SWAT_FN_DUALOBJ_DTOR_C = 0x4129a0;         // dualobj dtor twin C
static const uintptr_t SWAT_FN_SCROLL_CLAMP_ADJUST = 0x412de0;    // clamped counter adjust (tentative)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_CTOR_A = 0x412f70; // subclass ctor (vptr 0x65d898)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_A = 0x413020; // subclass dtor A
static const uintptr_t SWAT_FN_TIMED_ENTRY_STAMP = 0x4130f0;      // find-or-create stamped entry (toggle)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_CTOR_B = 0x4131f0; // subclass ctor (vptr 0x65d910)
static const uintptr_t SWAT_FN_DUALOBJ_DTOR_D = 0x413230;         // dualobj dtor twin D
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_CTOR_C = 0x413310; // subclass ctor (vptr 0x65d980)
static const uintptr_t SWAT_FN_DUALOBJ_DTOR_E = 0x413350;         // dualobj dtor twin E
static const uintptr_t SWAT_FN_DUALOBJ_CTOR3 = 0x413470;          // dualobj ctor 3 (vptr 0x65d9f0)
// chat/font widgets + dualobj variants, batch 23
static const uintptr_t SWAT_FN_DUALOBJ_DTOR_F = 0x413910;         // dualobj dtor twin F (65d6d4 chain)
static const uintptr_t SWAT_FN_LIST_LAYOUT_DRAW = 0x414000;       // entry rect layout + fn-ptr calls (tentative)
static const uintptr_t SWAT_FN_DUALOBJ_CTOR4 = 0x414270;          // dualobj ctor (vptr 0x65da58, sscanf line)
static const uintptr_t SWAT_FN_DUALOBJ_DTOR_G = 0x414410;         // dualobj dtor G (string array release)
static const uintptr_t SWAT_FN_SCROLL_CLAMP_B = 0x4144f0;         // clamped counter adjust (field +0x34)
static const uintptr_t SWAT_FN_RING_PUSH = 0x414540;              // 50-slot ring push with shift (tentative)
static const uintptr_t SWAT_FN_FONT_SINGLETON_A = 0x414790;       // lazy font object A (global 0x6c0fd0)
static const uintptr_t SWAT_FN_FONT_SINGLETON_B = 0x414910;       // lazy font object B (global 0x6c0fd4)
static const uintptr_t SWAT_FN_FONT_CTOR = 0x414a90;              // font object ctor (7 Hel 11pt registrations)
static const uintptr_t SWAT_FN_FONT_BASE_CTOR = 0x414c80;         // font base ctor tail (vptr 0x65d6cc)
static const uintptr_t SWAT_FN_FONT_DTOR = 0x414cd0;              // font dtor (clears both globals)
static const uintptr_t SWAT_FN_INI_GET_STRING2 = 0x4154c0;        // ini getter variant (post-load hooks)
static const uintptr_t SWAT_FN_CHAT_APPEND = 0x415860;            // chat line append/tokenize (tentative)
static const uintptr_t SWAT_FN_CHAT_ENTER_ROOM = 0x415ea0;        // append NET_ME_ENTER_ROOM line
static const uintptr_t SWAT_FN_SCROLL_CLAMP_C = 0x415ef0;         // clamped counter adjust (field +0x6c)
static const uintptr_t SWAT_FN_DUALOBJ_CTOR5 = 0x415f30;          // dualobj ctor (vptr 0x65db30, gold font, sscanf)
static const uintptr_t SWAT_FN_DUALOBJ_DTOR_H = 0x4160a0;         // dualobj dtor H
static const uintptr_t SWAT_FN_CHAT_REFRESH = 0x4168f0;           // chat redraw/refresh (font ensure + append)
static const uintptr_t SWAT_FN_MEMBER_CTOR_416D40 = 0x416d40;     // member ctor tail (555bd0 + vptr 0x65d6c4)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65DB28 = 0x416d60;     // sub-object dtor (vptr 0x65db28)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65D908 = 0x416e00;     // sub-object dtor (vptr 0x65d908)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR5 = 0x416e80;        // two-string entry dtor (2 releases)
static const uintptr_t SWAT_FN_DUALOBJ_CTOR6 = 0x416f40;          // dualobj ctor (vptr 0x65db98)
// config getters + table facades + state predicates, batch 30
static const uintptr_t SWAT_FN_CFG_GET_STRING = 0x42d270;         // config string by key (+found out-flag)
static const uintptr_t SWAT_FN_CFG_GET_INT = 0x42d2b0;            // config int by key (tentative)
static const uintptr_t SWAT_FN_CFG_GET_FLOAT = 0x42d300;          // config float by key
static const uintptr_t SWAT_FN_CFG_GET_FLOAT2 = 0x42d360;         // config float variant
static const uintptr_t SWAT_FN_CFG_GET_MULTI = 0x42d400;          // config multi-out getter
static const uintptr_t SWAT_FN_INDEXED_GETTER_A = 0x42d230;       // bounds-checked entry[0]
static const uintptr_t SWAT_FN_INDEXED_GETTER_B = 0x42d250;       // bounds-checked entry[1]
static const uintptr_t SWAT_FN_LOG_FORMAT = 0x42d4b0;             // vsprintf -> engine log
static const uintptr_t SWAT_FN_MS_TO_SEC = 0x42d4f0;              // duration * 0.001 via 0x55a730
static const uintptr_t SWAT_FN_SKIN_FWD_461240 = 0x42d530;        // skin table facade -> 0x461240
static const uintptr_t SWAT_FN_SKIN_FWD_443CA0 = 0x42d550;        // skin table facade -> 0x443ca0
static const uintptr_t SWAT_FN_CHAR_FWD_443BE0 = 0x42d570;        // char table facade -> 0x443be0
static const uintptr_t SWAT_FN_FWD_465F10 = 0x42d590;             // forward 0x465f10
static const uintptr_t SWAT_FN_FWD_443CA0_A = 0x42d5b0;           // forward 0x443ca0 (a)
static const uintptr_t SWAT_FN_FWD_55E060 = 0x42d5d0;             // forward 0x55e060(p,0)
static const uintptr_t SWAT_FN_FWD_465F10_BOOL = 0x42d5f0;        // bool via 0x465f10 out-flag
static const uintptr_t SWAT_FN_FWD_DATATABLE_FIND_EX = 0x42d630;  // forward DATATABLE_FIND_EX
static const uintptr_t SWAT_FN_FWD_443CA0_B = 0x42d650;           // forward 0x443ca0 (b)
static const uintptr_t SWAT_FN_GET_ANIM_TABLE = 0x42d670;         // AnimDataTable mod-aware loader
static const uintptr_t SWAT_FN_GET_TRANS_TABLE = 0x42d6f0;        // TransDataTable mod-aware loader
static const uintptr_t SWAT_FN_GET_SCRIPT_TABLE = 0x42d770;       // ScriptDataTable mod-aware loader
static const uintptr_t SWAT_FN_GET_ITEM_TABLE = 0x42d9e0;         // ItemDataTable mod-aware loader
static const uintptr_t SWAT_FN_EFFECT_FWD_FIND = 0x42d7f0;        // effect table -> BST_FIND_OR_DEFAULT
static const uintptr_t SWAT_FN_EFFECT_FWD_INDEXED = 0x42d810;     // effect table -> INDEXED_GETTER2
static const uintptr_t SWAT_FN_GET_LOCALIZED_STRING = 0x42d860;   // menustrings resolve + TEXT_SET
static const uintptr_t SWAT_FN_CFG_GET_FLOAT_DEFAULT = 0x42d900;  // config float with default fallback
static const uintptr_t SWAT_FN_MAPS_FWD_443CA0 = 0x42d970;        // maps table facade -> 0x443ca0
static const uintptr_t SWAT_FN_MAPLOAD_FWD = 0x42d990;            // mapload table facade -> 0x448400
static const uintptr_t SWAT_FN_OFFICER_FWD = 0x42d9c0;            // officer table facade -> 0x44fea0
static const uintptr_t SWAT_FN_SPRITE_FWD_443BE0 = 0x42da60;      // sprite table facade -> 0x443be0
static const uintptr_t SWAT_FN_SPRITE_FWD_443CA0 = 0x42da80;      // sprite table facade -> 0x443ca0
static const uintptr_t SWAT_FN_ENSURE_AMMO_TABLE = 0x42daa0;      // ensure AmmoDataTable loaded
static const uintptr_t SWAT_FN_ENSURE_CAMO_TABLE = 0x42dab0;      // ensure CamoDataTable loaded
static const uintptr_t SWAT_FN_ARMOR_FACADE = 0x42dac0;           // armor table + FIND_OR_LOAD facade
static const uintptr_t SWAT_FN_ENSURE_GUN_TABLE = 0x42dae0;       // ensure GunDataTable loaded
static const uintptr_t SWAT_FN_GUN_FWD_443BE0 = 0x42daf0;         // gun table facade -> 0x443be0
static const uintptr_t SWAT_FN_GUN_FWD_443CA0 = 0x42db10;         // gun table facade -> 0x443ca0
static const uintptr_t SWAT_FN_DIALOG_FWD_COMPOSITE = 0x42db30;   // dialog table -> COMPOSITE_KEY_FIND
static const uintptr_t SWAT_FN_WORLD_TRACE_A = 0x42db80;          // world trace forward (vtbl+0x34)
static const uintptr_t SWAT_FN_WORLD_TRACE_B = 0x42dbb0;          // world trace forward (vtbl+0x38)
static const uintptr_t SWAT_FN_DEFAULT_STRING_BY_ENUM = 0x42dbf0; // default strings table [idx*2]
static const uintptr_t SWAT_FN_STRINGMAP_FIND_FWD = 0x42dc00;     // forward STRINGMAP_FIND
static const uintptr_t SWAT_FN_VECPAIR_GET = 0x42dc20;            // dual vec3 out via 0x55e830
static const uintptr_t SWAT_FN_ROSTER_NAME_GET = 0x42dc70;        // roster name string (or empty)
static const uintptr_t SWAT_FN_SEED_GET = 0x42dc90;               // roster seed field +0xa8
static const uintptr_t SWAT_FN_GET_FIELD_79C = 0x42dcb0;          // return [engine+0x79c]
static const uintptr_t SWAT_FN_FILE_EXISTS_OR_EXT = 0x42dcc0;     // dot check else append ext + exists
static const uintptr_t SWAT_FN_BITMAP_RESOLVE = 0x42dd70;         // append .bmp + exists check
static const uintptr_t SWAT_FN_TEXTURE_ENSURE = 0x42de30;         // texture ensure/init (tentative)
static const uintptr_t SWAT_FN_TEXTURE_ENSURE2 = 0x42dea0;        // texture ensure variant
static const uintptr_t SWAT_FN_TEXTURE_CREATE = 0x42def0;         // "CreateTexture %d" maker + count++
static const uintptr_t SWAT_FN_TEXTURED_QUAD = 0x42dfa0;          // textured quad draw (tentative)
static const uintptr_t SWAT_FN_MODE_IS_NOT_SW = 0x42e080;         // engine+0x244 != 3
static const uintptr_t SWAT_FN_ROSTER_FLAG_BIT1 = 0x42e0a0;       // roster+0x74 & 2
static const uintptr_t SWAT_FN_ROSTER_FLAGS_A = 0x42e0c0;         // roster flags (bit0?1:bit3)
static const uintptr_t SWAT_FN_ROSTER_FLAGS_B = 0x42e0e0;         // roster flags bit2&&bit0
static const uintptr_t SWAT_FN_ROSTER_FLAG_BIT0 = 0x42e100;       // roster+0x74 & 1
static const uintptr_t SWAT_FN_GET_FIELD_554 = 0x42e120;          // return [engine+0x554]
static const uintptr_t SWAT_FN_GET_FIELD_558 = 0x42e130;          // return [engine+0x558]
static const uintptr_t SWAT_FN_ROSTER_COMPOUND_FLAG = 0x42e140;   // compound flag predicate
static const uintptr_t SWAT_FN_ENGINE_MASK_TEST = 0x42e170;       // engine+0x66c & param
static const uintptr_t SWAT_FN_GET_FIELD_53C = 0x42e190;          // return [engine+0x53c]
static const uintptr_t SWAT_FN_GET_FIELD_684 = 0x42e1b0;          // return [engine+0x684]
static const uintptr_t SWAT_FN_MODE_IS_2 = 0x42e1c0;              // engine+0x554 == 2
static const uintptr_t SWAT_FN_SET_FIELD_3C8 = 0x42e1e0;          // [engine+0x3c8] = param
static const uintptr_t SWAT_FN_ROSTER_GET_88 = 0x42e1f0;          // roster+0x88 (mission active)
static const uintptr_t SWAT_FN_ROSTER_GET_8C = 0x42e210;          // roster+0x8c
static const uintptr_t SWAT_FN_ROSTER_GET_33C = 0x42e230;         // roster+0x33c
static const uintptr_t SWAT_FN_TABLE_BYTE1_PRED = 0x42e250;       // GET_FIELD_7AC obj byte+0x1c == 1
static const uintptr_t SWAT_FN_ROSTER_IS_1 = 0x42e2c0;            // roster+0xe4 == 1 (packed)
static const uintptr_t SWAT_FN_ROSTER_MODE_IS_3 = 0x42e2e0;       // roster+0x44 == 3
static const uintptr_t SWAT_FN_ROSTER_MODE_IS_2 = 0x42e300;       // roster+0x44 == 2
static const uintptr_t SWAT_FN_ROSTER_MODE_IS_0 = 0x42e320;       // roster+0x44 == 0
static const uintptr_t SWAT_FN_ROSTER_GET_84 = 0x42e360;          // roster+0x84
static const uintptr_t SWAT_FN_FWD_45E2F0 = 0x42e380;             // GET_FIELD_7FC dispatch + 0x45e2f0
static const uintptr_t SWAT_FN_FWD_43A690 = 0x42e3b0;             // forward 0x43a690
static const uintptr_t SWAT_FN_FWD_43A750 = 0x42e3d0;             // forward 0x43a750
static const uintptr_t SWAT_FN_FWD_43A790 = 0x42e3f0;             // forward 0x43a790
static const uintptr_t SWAT_FN_NAME_GET_43A800 = 0x42e410;        // name string via 0x43a800 (+0xc)
static const uintptr_t SWAT_FN_FLOAT_GET_43A800 = 0x42e460;       // float field +0x10 via 0x43a800 (default 1.0)
static const uintptr_t SWAT_FN_FWD_43A860 = 0x42e4a0;             // forward 0x43a860
static const uintptr_t SWAT_FN_FWD_43A8B0 = 0x42e4c0;             // forward 0x43a8b0
static const uintptr_t SWAT_FN_FWD_43A970 = 0x42e4e0;             // forward 0x43a970
static const uintptr_t SWAT_FN_FWD_43A920 = 0x42e500;             // forward 0x43a920
static const uintptr_t SWAT_FN_PACK4 = 0x42e520;                  // pack 2 ints + 4 bytes (tentative)
static const uintptr_t SWAT_FN_WORLD_DISPATCH7 = 0x42e610;        // world-context chooser dispatch (tentative)
static const uintptr_t SWAT_FN_WORLD_DISPATCH1 = 0x42e670;        // world-context chooser -> 0x603980
static const uintptr_t SWAT_FN_GATED_INIT_42E6B0 = 0x42e6b0;      // flag-gated init (counter 0x42e980)
static const uintptr_t SWAT_FN_COUNTER_INC_MAX = 0x42e980;       // counter triplet inc (val/count/max)
static const uintptr_t SWAT_FN_MISSION_CLEANUP = 0x42e9a0;        // mission-state cleanup (472530 + loop)
static const uintptr_t SWAT_FN_PAIR_VALIDATE = 0x42eb10;          // dual lookup validation (tentative)
static const uintptr_t SWAT_FN_FWD_460BB0 = 0x42eb90;             // forward 0x460bb0
static const uintptr_t SWAT_FN_CLIENT_FWD_4E4F00 = 0x42ebb0;      // guarded forward 0x4e4f00 (client present)
static const uintptr_t SWAT_FN_TRACERAY_COUNTER = 0x42ebd0;       // TraceRay stats bump + actor find
static const uintptr_t SWAT_FN_STRING_COLLECT = 0x42ec40;         // collect trimmed strings (<=100)
static const uintptr_t SWAT_FN_KEYVALUE_PARSE = 0x42ecb0;         // sscanf key/value parse (tentative)
static const uintptr_t SWAT_FN_CREATE_BY_NAME = 0x42eed0;         // create object by type name (tentative)
static const uintptr_t SWAT_FN_WORLD_FWD_5F3120 = 0x42f1b0;       // guarded forward 0x5f3120 (+0x14088)
static const uintptr_t SWAT_FN_WORLD_FWD_5F9C00 = 0x42f330;       // guarded forward 0x5f9c00 (+0x1408c)
static const uintptr_t SWAT_FN_FWD_460B00 = 0x42f370;             // forward 0x460b00
static const uintptr_t SWAT_FN_SEGMENT_HELPER = 0x42f390;         // segment/intersect helper (tentative)
static const uintptr_t SWAT_FN_COLOR_PACK = 0x42f4f0;             // pack color bytes -> 0x6066660
static const uintptr_t SWAT_FN_FWD_454FF0 = 0x42f540;             // forward 0x454ff0
static const uintptr_t SWAT_FN_BIG_QUERY_42F560 = 0x42f560;       // multi-param query (tentative)
static const uintptr_t SWAT_FN_VPTR_RESET_PAIR = 0x42f6d0;        // both fields vptr = 0x65d56c
static const uintptr_t SWAT_FN_CLIENT_FWD_4E03D0 = 0x42f740;      // guarded forward 0x4e03d0
static const uintptr_t SWAT_FN_CLIENT_FWD_4E03F0 = 0x42f760;      // guarded forward 0x4e03f0
static const uintptr_t SWAT_FN_CLIENT_FWD_4DEDA0 = 0x42f780;      // guarded forward 0x4deda0
static const uintptr_t SWAT_FN_CLIENT_FWD_4E0540 = 0x42f7a0;      // guarded forward 0x4e0540
static const uintptr_t SWAT_FN_CLIENT_FWD_4E06B0 = 0x42f7c0;      // guarded forward 0x4e06b0
static const uintptr_t SWAT_FN_CMD_PARSE = 0x42f800;              // string command parser (tentative)
static const uintptr_t SWAT_FN_CLIENT_PREDICATE = 0x42fbd0;       // client-present predicate (+roster mode)
static const uintptr_t SWAT_FN_ACTOR_COLOR_NAME = 0x42fc10;       // color name by actor state
static const uintptr_t SWAT_FN_COLOR_NAME_BY_ENUM = 0x42fd20;     // enum -> color name string
static const uintptr_t SWAT_FN_COLOR_VALUE_BY_NAME = 0x42fda0;    // name -> RGB float triple
// startup subsystems + Lines3D + parsers, batch 37
static const uintptr_t SWAT_FN_GUN_BST_FIND_OR_ERROR = 0x445020;  // gun BST find-or-error (idx out)
static const uintptr_t SWAT_FN_GUN_VALIDITY2 = 0x4450e0;          // gun entry validity (field+0xc==0)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E8A4 = 0x4451b0;     // sub-object dtor (vptr 0x65e8a4)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_D = 0x445260; // subclass dtor (65e890 chain)
static const uintptr_t SWAT_FN_TRIPLE_ARRAY_CTOR = 0x445880;      // ctor: 3 small arrays (2/3/3 elems)
static const uintptr_t SWAT_FN_TRIPLE_ARRAY_DTOR = 0x445920;      // dtor for triple-array class
static const uintptr_t SWAT_FN_OFFICER_ITEM_PARSE_BIG = 0x4459e0; // officer item line parser (tentative)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E8C8 = 0x446040;     // sub-object dtor (vptr 0x65e8c8)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_E = 0x4460f0; // subclass dtor (65e8b4 chain)
static const uintptr_t SWAT_FN_STARTUP_SUBSYS_A = 0x446190;       // startup subsystem A ctor (0x34)
static const uintptr_t SWAT_FN_STARTUP_SUBSYS_B = 0x446530;       // startup subsystem B ctor (0x34)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E8E4 = 0x446910;     // sub-object dtor (vptr 0x65e8e4)
static const uintptr_t SWAT_FN_BST_INSERT4 = 0x446970;            // BST insert (names at obj+8)
static const uintptr_t SWAT_FN_GROWBUF_CTOR2 = 0x446a50;          // growbuf-style ctor (vptr 0x65e8ec, min 1)
static const uintptr_t SWAT_FN_MEMBER_CTOR_TAIL2 = 0x446a80;      // member ctor tail (555bd0 + vptr 0x65e8e4)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR12 = 0x446ae0;       // two-string entry dtor (3 releases)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_F = 0x446b60; // subclass dtor F (0x65e8dc)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_G = 0x446c90; // subclass dtor G (0x65e8e0)
static const uintptr_t SWAT_FN_LINES3D_CTOR = 0x446d20;           // Lines3D ctor (register "Lines3D")
static const uintptr_t SWAT_FN_LINES3D_DTOR = 0x446d80;           // Lines3D dtor
static const uintptr_t SWAT_FN_LINES3D_SET_BUFFER = 0x446e10;     // Lines3D buffer set (realloc+memcpy)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E944 = 0x4471f0;     // sub-object dtor (vptr 0x65e944)
static const uintptr_t SWAT_FN_LINES3D_SUBDTOR = 0x447270;        // Lines3D sub-dtor (0x65e94c chain)
static const uintptr_t SWAT_FN_STARTUP_SUBSYS_C = 0x447320;       // startup subsystem C ctor (name param)
static const uintptr_t SWAT_FN_STARTUP_SUBSYS_C_DTOR = 0x4473f0;  // subsystem C dtor (sets DAT_6c3b28)
static const uintptr_t SWAT_FN_FLUSH_GUARDED = 0x4474b0;          // guarded flush (DAT_6c3b28 gate)
static const uintptr_t SWAT_FN_TEXT_DRAW_GUARDED = 0x4474e0;     // guarded text draw (DAT_6c3b28 gate)
static const uintptr_t SWAT_FN_BST_FIND_OR_ERROR3 = 0x447640;     // BST find-or-error variant (obj[9] names)
static const uintptr_t SWAT_FN_BST_FIND_OBJECT = 0x4476e0;        // BST find -> object ptr (obj+0x24 names)
static const uintptr_t SWAT_FN_FIELD_RESETTER2 = 0x447bb0;        // field resetter (8 fields zeroed)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR13 = 0x447bd0;       // two-string entry dtor (7 releases)
static const uintptr_t SWAT_FN_BIG_SSCANF_LINE = 0x447c70;        // 10-conversion sscanf line parser
static const uintptr_t SWAT_FN_OFFICER_ITEM_PARSE = 0x447e60;     // officer item format parser
static const uintptr_t SWAT_FN_MEDAL_FORMAT_PARSE = 0x447ff0;     // medal format parser
// BST core + screen modes + dispatcher, batch 38
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E9F8 = 0x448190;     // sub-object dtor (vptr 0x65e9f8)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_H = 0x448240; // subclass dtor (65e9e4 chain)
static const uintptr_t SWAT_FN_BST_FIND_OBJ = 0x448400;           // BST find -> object (idx out-param)
static const uintptr_t SWAT_FN_BST_FIND_OR_LOG = 0x448440;        // BST find-or-logs-not-found
static const uintptr_t SWAT_FN_BST_COUNT_NAME = 0x4484e0;         // count entries by name (BST_AROUND)
static const uintptr_t SWAT_FN_MEMBER_CTOR_65EA2C = 0x4489b0;     // member ctor (vptr 0x65ea2c at +0x18)
static const uintptr_t SWAT_FN_MEMBER_DTOR_65EA2C = 0x448a30;     // member dtor (release chain)
static const uintptr_t SWAT_FN_BIG_SSCANF_LINE2 = 0x448ab0;       // 8-token sscanf line parser
static const uintptr_t SWAT_FN_MEMBER_CTOR_TAIL3 = 0x448d40;      // member ctor tail (555bd0 + vptr 0x65ea2c)
static const uintptr_t SWAT_FN_MEMBER_DTOR_TAIL3 = 0x448d60;      // member dtor tail (vptr 0x65ea2c)
static const uintptr_t SWAT_FN_BST_FIND = 0x448d90;               // BST core find -> index or -1
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65EA1C = 0x448f30;     // sub-object dtor (vptr 0x65ea1c)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_I = 0x448fe0; // subclass dtor (65ea08 chain)
static const uintptr_t SWAT_FN_SUBSYS_D_CTOR = 0x4491e0;          // subsystem D ctor (vptr 0x65eb24, 0x38 suballoc)
static const uintptr_t SWAT_FN_SUBSYS_D_DTOR = 0x449460;          // subsystem D dtor (3 subscreens + pause leave)
static const uintptr_t SWAT_FN_CTOR_TAIL_4493C0 = 0x4493c0;       // ctor tail (65d6cc base + member)
static const uintptr_t SWAT_FN_PROFILE_REFRESH = 0x449620;        // profile tables refresh (create/apply/getters)
static const uintptr_t SWAT_FN_SCREEN_MODE_SWITCH = 0x4498a0;     // screen mode switch (SET_MODE variants)
static const uintptr_t SWAT_FN_GAMMA_SET = 0x449970;              // scaled gamma setter (tentative)
static const uintptr_t SWAT_FN_NAME_RESOLVE_SLOT = 0x4499c0;      // slot -> table string resolve
static const uintptr_t SWAT_FN_MISSION_FWD_A = 0x449a20;          // mission-guarded forward 0x44bac0
static const uintptr_t SWAT_FN_MISSION_FWD_B = 0x449a50;          // mission-guarded forward 0x44bbc0
static const uintptr_t SWAT_FN_SET_FLAG_50 = 0x449a80;            // [this+0x50] = 1
static const uintptr_t SWAT_FN_BIG_COMMAND_DISPATCH = 0x449a90;   // big command dispatcher (unmapped detail)
static const uintptr_t SWAT_FN_COMPUTED_GETTER = 0x44a3d0;        // (a*b)/c+d computed getter
static const uintptr_t SWAT_FN_ACTOR_ACTIVATE = 0x44a580;         // actor activate + random packet
static const uintptr_t SWAT_FN_STOP_AND_RESTART = 0x44a780;       // deactivate + queue packet + stop + state0
static const uintptr_t SWAT_FN_DUALOBJ_DTOR_I2 = 0x44abc0;        // dualobj dtor twin (65d6d4)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_J = 0x44ad50; // subclass dtor (65ea54 chain)
// profile apply + stream format + objective checks, batch 39
static const uintptr_t SWAT_FN_PROFILE_APPLY_WORLD = 0x44b740;    // clear refs + queue cloneable + refresh
static const uintptr_t SWAT_FN_PROFILE_CTOR_44B800 = 0x44b800;    // profile ctor (vptr 0x65eb8c, 10-elem array)
static const uintptr_t SWAT_FN_PROFILE_DTOR_44B800 = 0x44b940;    // profile dtor (array destroy)
static const uintptr_t SWAT_FN_ENTRY_FIELD_SET = 0x44ba40;        // conditional fields + scaled recompute + refresh
static const uintptr_t SWAT_FN_TYPE_TABLE_LOOKUP_A = 0x44bac0;    // static type table A lookup (0x69c718)
static const uintptr_t SWAT_FN_TYPE_TABLE_LOOKUP_B = 0x44bbc0;    // static type table B lookup (0x69c788)
static const uintptr_t SWAT_FN_OBJ65EBF8_CTOR = 0x44c130;         // ctor (mission flag -> 0x536350, vptr 0x65ebf8)
static const uintptr_t SWAT_FN_OBJ65EBF8_DTOR = 0x44c1c0;         // dtor mini (65ebf8 + 536440)
static const uintptr_t SWAT_FN_BST_FIND_OBJ2 = 0x44c880;          // BST find -> object (via 44c8b0)
static const uintptr_t SWAT_FN_BST_FIND_CORE_WRAP = 0x44c8b0;      // TEXT_SET + BST find core wrapper
static const uintptr_t SWAT_FN_FILE_LOAD_ENTRIES = 0x44c920;      // file line-loop entry loader
static const uintptr_t SWAT_FN_STREAM_READ_VALIDATE = 0x44ccc0;   // stream read-validate (count + records)
static const uintptr_t SWAT_FN_STREAM_READ_ENTRIES = 0x44cd50;    // stream read entries (alloc+register+push)
static const uintptr_t SWAT_FN_ENTRY_RESET2 = 0x44cf90;           // entry reset (zero fields + TEXT_SET empty)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR14 = 0x44d000;       // two-string dtor (2 releases)
static const uintptr_t SWAT_FN_LINE_FORMAT_PARSE = 0x44d050;      // sscanf line format parser
static const uintptr_t SWAT_FN_NAME_VALUE_FIND_A = 0x44d2a0;      // name->value table A (0x69cb6c)
static const uintptr_t SWAT_FN_NAME_BY_INDEX_A = 0x44d2e0;        // index->name table A
static const uintptr_t SWAT_FN_NAME_VALUE_FIND_B = 0x44d2f0;      // name->value table B (0x69cc54)
static const uintptr_t SWAT_FN_ENTRY_DESERIALIZE = 0x44d330;      // entry deserialize (stream -> fields)
static const uintptr_t SWAT_FN_ENTRY_SERIALIZE = 0x44d3b0;        // entry serialize (fields -> packet)
static const uintptr_t SWAT_FN_STREAM_READ_ENTRY = 0x44d420;      // 0xc4-byte record reader
static const uintptr_t SWAT_FN_OBJECTIVE_CHECK = 0x44d4d0;        // ARREST_NEUTRALIZE objective validation
static const uintptr_t SWAT_FN_ACTOR_COUNT_KIND3 = 0x44d7a0;      // count actors kind==3 w/ flags
static const uintptr_t SWAT_FN_TRIGGER_COUNT = 0x44d890;          // count triggers flag 0x400
static const uintptr_t SWAT_FN_BST_FIND_CORE2 = 0x44d910;         // BST find core variant (idx or -1)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65ECA4 = 0x44dab0;     // sub-object dtor (vptr 0x65eca4)
static const uintptr_t SWAT_FN_BST_INSERT5 = 0x44db10;            // BST insert flavor 5 (obj+0xe names)
static const uintptr_t SWAT_FN_PAIR_COMPARE = 0x44dc20;           // {string,int} pair qsort comparator
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_K = 0x44dca0; // subclass dtor (65ec90 chain)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_L = 0x44de80; // subclass dtor (65ecb4 chain)
// wheel payloads + big buffer + loadout tables, batch 40
static const uintptr_t SWAT_FN_ENTRY_REMOVE_MATCH = 0x44f0d0;    // entry table: remove matching entries
static const uintptr_t SWAT_FN_WHEEL_PAYLOAD_SEND_A = 0x44f130;   // wheel payload dispatch A
static const uintptr_t SWAT_FN_WHEEL_PAYLOAD_SEND_B = 0x44f170;   // wheel payload dispatch B
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65ED2C = 0x44f1b0;    // sub-object dtor (vptr 0x65ed2c)
static const uintptr_t SWAT_FN_ENTRY_FIND_OR_CREATE = 0x44f210;   // entry table find-or-create (keyed)
static const uintptr_t SWAT_FN_ENTRY_AGE_UPDATE = 0x44f2b0;      // entry age update / expiry removal
static const uintptr_t SWAT_FN_ENTRY_VALIDATE_SERVER = 0x44f330; // validate entries vs server actor table
static const uintptr_t SWAT_FN_WHEEL_PAYLOAD_BUILD_A = 0x44f3d0; // wheel payload build A (packet init + entries)
static const uintptr_t SWAT_FN_WHEEL_PAYLOAD_BUILD_B = 0x44f590; // wheel payload build B (buffer writes)
static const uintptr_t SWAT_FN_BLOBBUF_CTOR = 0x44f7d0;          // blob-buffer ctor (vptr 0x65e234)
static const uintptr_t SWAT_FN_WHEEL_SEND_WRAP = 0x44f970;       // wheel send wrapper (0x450de0 + member)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65ED2C_B = 0x44fb20;  // sub-object dtor (vptr 0x65ed2c) twin
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65ED24 = 0x44fba0;    // sub-object dtor (vptr 0x65ed24)
static const uintptr_t SWAT_FN_BIGBUF_WRITE = 0x44fc00;          // big growable buffer write (grow+append)
static const uintptr_t SWAT_FN_ENTRYTABLE_DTOR = 0x44fdf0;       // entry table dtor (vptr 0x65ed34)
static const uintptr_t SWAT_FN_STRINGTABLE_FIND = 0x44fea0;      // numeric-key BST find (entry[0])
static const uintptr_t SWAT_FN_TWOSTRING_DTOR15 = 0x450350;      // two-string dtor (5 releases)
static const uintptr_t SWAT_FN_FILELINE_PARSE2 = 0x4503d0;       // file line parser (font create)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65ED48 = 0x450990;    // sub-object dtor (vptr 0x65ed48)
static const uintptr_t SWAT_FN_BST_INSERT_NUM2 = 0x4509f0;       // BST insert (numeric names)
static const uintptr_t SWAT_FN_ITEMBUF_RESET = 0x450b80;         // item buffer ctor/reset (0x800 default)
static const uintptr_t SWAT_FN_ITEMBUF_RELEASE = 0x450bd0;       // item buffer release
static const uintptr_t SWAT_FN_ITEMBUF_FILL = 0x450bf0;          // item buffer fill from record
static const uintptr_t SWAT_FN_BIG_SEND = 0x450de0;              // big sender (blob + 0x44ee60)
static const uintptr_t SWAT_FN_LOADOUT_CTOR = 0x4511a0;          // loadout table ctor (vptr 0x65ed7c)
static const uintptr_t SWAT_FN_LOADOUT_DTOR = 0x451430;          // loadout table dtor
static const uintptr_t SWAT_FN_LOADOUT_RESET = 0x4515f0;         // loadout reset
static const uintptr_t SWAT_FN_MEMBER_DTOR_4517E0 = 0x4517e0;    // member dtor (0x65ed84 + 0x65ea2c)
static const uintptr_t SWAT_FN_LOADOUT_INIT = 0x451880;          // loadout init/defaults (pulls tables)
static const uintptr_t SWAT_FN_LOADOUT_COPY_IN = 0x451ae0;       // loadout copy-in from record
static const uintptr_t SWAT_FN_LOADOUT_SLOT_LOAD = 0x451b80;     // per-slot loader (ini + table find)
static const uintptr_t SWAT_FN_SLOT_BYTE_SET = 0x451ef0;         // slot meta byte set (0x1c stride)
static const uintptr_t SWAT_FN_SLOT_BYTE_GET = 0x451f20;         // slot meta byte get
static const uintptr_t SWAT_FN_SLOT_THRESHOLD = 0x451f50;        // slot threshold check by category
static const uintptr_t SWAT_FN_SLOT_INDEX_RESOLVE = 0x451fd0;    // slot index resolver (roster-aware)
// spawn registry + join entries + gun stats, batch 32
static const uintptr_t SWAT_FN_NODE_PTR_GET = 0x4340b0;           // nodes base + idx*8
static const uintptr_t SWAT_FN_NODE_SET = 0x4340d0;               // node set w/ grow (vtbl+4)
static const uintptr_t SWAT_FN_ENTITY_BASE_CTOR_TAIL = 0x434140;  // vptr=0x65e6cc + spawn-temp backlink
static const uintptr_t SWAT_FN_ENTITY_LOG = 0x434160;             // vsprintf + Client/Server entity log
static const uintptr_t SWAT_FN_SPECIAL_ID_DISPATCH = 0x4341f0;    // 0xfde9/0xfdea vtbl dispatch
static const uintptr_t SWAT_FN_CLASS_REGISTRY_INIT = 0x4342e0;    // one-time spawn-class table init ("trigger"...)
static const uintptr_t SWAT_FN_CLASS_REGISTRY_COUNT = 0x4345a0;   // walk class list (<=100)
static const uintptr_t SWAT_FN_SUBOBJ_GET_4 = 0x434730;           // return [*this+4]+4
static const uintptr_t SWAT_FN_SUBOBJ_GET_PACKED16 = 0x434740;    // packed u16 pair from subobj
static const uintptr_t SWAT_FN_SUBOBJ_NAME_PTR = 0x434750;        // return [this+4]+0x12 (name)
static const uintptr_t SWAT_FN_SUBOBJ_NAME_SET = 0x434760;        // strncpy 0x20 into name (+0x12)
static const uintptr_t SWAT_FN_LINKED_CONTAINS = 0x4347c0;        // linked-list contains by id (+4)
static const uintptr_t SWAT_FN_COND_DESTROY = 0x4347f0;           // type1 ? 460a60 : roster unlink
static const uintptr_t SWAT_FN_GLOBAL_DESTROY = 0x434980;         // DAT_6c3abc vtbl[0](1) + zero
static const uintptr_t SWAT_FN_BIG_FN_4349A0 = 0x4349a0;          // unmapped large function (tentative)
static const uintptr_t SWAT_FN_JOINENTRY_RESET = 0x4351e0;        // join entry reset (TEXT_SET empty + zeros)
static const uintptr_t SWAT_FN_JOINENTRY_BIGSET = 0x435210;       // join entry big setter (9 params, tentative)
static const uintptr_t SWAT_FN_JOINENTRY_CTOR = 0x435430;         // join entry ctor (field defaults)
static const uintptr_t SWAT_FN_JOINENTRY_DTOR = 0x4354b0;         // join entry dtor (4 releases + free +0x60)
static const uintptr_t SWAT_FN_JOINROSTER_APPLY = 0x435580;       // roster apply big function (tentative)
static const uintptr_t SWAT_FN_JOINENTRY_CONFIGURE = 0x435b10;    // join entry configure (9 params)
static const uintptr_t SWAT_FN_JOINENTRY_ASSIGN = 0x435db0;       // join entry assign from packet
static const uintptr_t SWAT_FN_JOINENTRY_COPY = 0x435ee0;         // join entry copy-assign variant
static const uintptr_t SWAT_FN_GUN_SELECT_A = 0x436070;           // gun A select + clamp-apply
static const uintptr_t SWAT_FN_GUN_CLAMP_A1 = 0x436100;           // gun A clamp setter 1 (type-pair fields)
static const uintptr_t SWAT_FN_GUN_CLAMP_A2 = 0x4361b0;           // gun A clamp setter 2
static const uintptr_t SWAT_FN_GUN_SELECT_B = 0x436260;           // gun B select + clamp-apply
static const uintptr_t SWAT_FN_GUN_CLAMP_B1 = 0x4362f0;           // gun B clamp setter 1
static const uintptr_t SWAT_FN_GUN_CLAMP_B2 = 0x4363a0;           // gun B clamp setter 2
static const uintptr_t SWAT_FN_DIM_SET_W = 0x436450;              // width clamp 1..0x13 (partner sum<=0x14)
static const uintptr_t SWAT_FN_DIM_SET_MID = 0x4364d0;            // mid clamp 1..10
static const uintptr_t SWAT_FN_DIM_SET_H = 0x436530;              // height clamp 1..0x13 (partner sum)
static const uintptr_t SWAT_FN_GUN_APPLY_ENTRY = 0x4365b0;        // apply gun stats to entry by MPModel index
static const uintptr_t SWAT_FN_CAMO_SET = 0x436840;               // camo index setter -> name TEXT_SET
static const uintptr_t SWAT_FN_REFCOUNTED_SET_28 = 0x4368b0;      // set +0x28 (release/addref)
static const uintptr_t SWAT_FN_REFCOUNTED_SET_2C = 0x4368e0;      // set +0x2c (release/addref)
static const uintptr_t SWAT_FN_REFCOUNTED_SET_30 = 0x436910;      // set +0x30 (release/addref)
static const uintptr_t SWAT_FN_REFCOUNTED_SET_34 = 0x436940;      // set +0x34 (release/addref)
static const uintptr_t SWAT_FN_BUFFER_COPY_ASSIGN = 0x436970;     // alloc count<<5 + memcpy from param+0x50
static const uintptr_t SWAT_FN_BUFFER_STR_FIND = 0x4369c0;        // find string in 0x20-stride buffer
static const uintptr_t SWAT_FN_ROSTER_ENTRY_DTOR2 = 0x436c30;     // roster entry subclass dtor
static const uintptr_t SWAT_FN_ROSTER_ENTRY_RESET = 0x436e30;     // roster entry reset (fields zero, [0x2f]=10)
// roster entries + briefing/screens, batch 33
static const uintptr_t SWAT_FN_ROSTER_ENTRY_COPY_FROM = 0x4371e0; // entry copy-from-packet block
static const uintptr_t SWAT_FN_ROSTER_SET_CURRENT = 0x437380;     // set current entry (+0x304) + buffer rebuild
static const uintptr_t SWAT_FN_ROSTER_VALIDATE_ALL = 0x4374d0;    // all entries pass 0x4476e0?
static const uintptr_t SWAT_FN_ROSTER_SUBLIST_REBUILD = 0x4376a0; // free + rebuild sublist (0x22 stride)
static const uintptr_t SWAT_FN_ROSTER_APPLY_PACKET = 0x4377e0;    // entry apply from ushort packet
static const uintptr_t SWAT_FN_ROSTER_SWEEP = 0x437970;           // flagged-entry sweep + cleanup calls
static const uintptr_t SWAT_FN_ROSTER_PRUNE = 0x437c20;           // prune flagged entries, rebuild counts
static const uintptr_t SWAT_FN_ROSTER_ENTRY_COPY = 0x437d10;      // entry deep copy (incl sublist)
static const uintptr_t SWAT_FN_MISSION_PLAYER_INIT = 0x437f00;    // mission/player init (tentative)
static const uintptr_t SWAT_FN_GET_SUBOBJ_FIELD8 = 0x438460;      // [this+0x1c] ? *[+8] : 0
static const uintptr_t SWAT_FN_GET_OBJECTIVE_STRING = 0x438470;   // objectives.dat lazy resolve
static const uintptr_t SWAT_FN_BLOB_SEQ_APPEND_A = 0x438500;      // seq blob append type 0x24
static const uintptr_t SWAT_FN_BLOB_SEQ_APPEND_B = 0x4385d0;      // seq blob append type 0x28 + send
static const uintptr_t SWAT_FN_COND_TEXT_OR_FWD = 0x438720;       // [+0x8c] ? 438670 : textset 47c070
static const uintptr_t SWAT_FN_ROSTER_ENTRY_INIT2 = 0x438750;     // entry init (TEXT_SET + sublist rebuild)
static const uintptr_t SWAT_FN_DUAL_STRING_GET = 0x438790;        // [+0xd0]/[+0xd4] string by param
static const uintptr_t SWAT_FN_BRIEFING_TEXT_PARSE = 0x4387c0;    // briefing text tokenizer/parser
static const uintptr_t SWAT_FN_BRIEFING_RENDER = 0x438a40;        // briefing entries render walk
static const uintptr_t SWAT_FN_SCREEN_NEXT = 0x438b40;            // screen index next (wrap)
static const uintptr_t SWAT_FN_SCREEN_PREV = 0x438d90;            // screen index prev (wrap)
static const uintptr_t SWAT_FN_SCREEN_APPLY_TEXT = 0x438f90;      // screen apply/resolve text
static const uintptr_t SWAT_FN_INI_GET_STRING3 = 0x439240;        // ini getter variant III
static const uintptr_t SWAT_FN_DUAL_GETTER_118 = 0x4392f0;        // [+0x118] or [+0x11c] by param
static const uintptr_t SWAT_FN_FIND_FIRST_FLAG14 = 0x439310;      // first entry with field+0x14 != 0
static const uintptr_t SWAT_FN_FIND_BY_FIELD_C = 0x439380;        // find by field +0xc
static const uintptr_t SWAT_FN_FIND_BY_FIELD_18 = 0x4393c0;       // find by field +0x18
static const uintptr_t SWAT_FN_FIND_BY_FIELD_38 = 0x439400;       // find by field +0x38
static const uintptr_t SWAT_FN_FIND_BY_NAME2 = 0x439440;          // find by entry name ([0] strcmp)
static const uintptr_t SWAT_FN_ROSTER_ENTRY_REGISTER = 0x439490;  // push + index store + gun apply + refresh
static const uintptr_t SWAT_FN_ROSTER_ENTRY_UNREGISTER = 0x439540; // unregister + destroy + reselect
static const uintptr_t SWAT_FN_ROSTER_ENTRY_CREATE = 0x4396a0;    // create entry from packet fields
static const uintptr_t SWAT_FN_ROSTER_ENTRY_REMOVE_DESTROY = 0x439a60; // unregister + destroy + free
static const uintptr_t SWAT_FN_ROSTER_ENTRY_SETFIELD = 0x439be0;  // set field+0xc + mode gun apply
static const uintptr_t SWAT_FN_ROSTER_ENTRY_ACTIVATE_IDX = 0x439d90; // activate entry by index (current switch)
// roster removal + preferences UI, batch 35
static const uintptr_t SWAT_FN_ROSTER_REMOVE_BY_ID = 0x43f0c0;    // remove by id (+0x78) + current adjust
static const uintptr_t SWAT_FN_ROSTER_SET_CURRENT_IF_EXISTS = 0x43f150; // id exists -> SET_CURRENT
static const uintptr_t SWAT_FN_ROSTER_PURGE_BY_ID = 0x43f1a0;     // purge entries by id (unregister+free)
static const uintptr_t SWAT_FN_ROSTER_FIND_REMOVE_NAME = 0x43f330; // find by name (+0x40) + remove
static const uintptr_t SWAT_FN_ROSTER_STALE_PURGE = 0x43f410;     // zero-flag entries -> remove-by-id
static const uintptr_t SWAT_FN_ROSTER_FIND_BY_ID = 0x43f490;      // find by id (+0x78)
static const uintptr_t SWAT_FN_DUALOBJ4_CTOR_TAIL = 0x43f4d0;     // ctor4 tail (30000,3000 params, vptr 0x65e7e4)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_C = 0x43f520; // subclass dtor C (65e76c, clears global)
static const uintptr_t SWAT_FN_ROSTER_PACKET_6D = 0x43f660;       // type 0x6d packet handler (find-or-create+apply)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E7DC = 0x43f7d0;     // sub-object dtor (vptr 0x65e7dc)
static const uintptr_t SWAT_FN_STARTUP_MEMBER_CTOR3 = 0x43f930;   // startup member ctor (vptr 0x65e878)
static const uintptr_t SWAT_FN_STARTUP_MEMBER_DTOR3 = 0x43fc20;   // startup member dtor (array destroy)
static const uintptr_t SWAT_FN_INDEXED_GETTER_D = 0x43fe20;       // return [this+0x2c + idx*4]
static const uintptr_t SWAT_FN_KEYBIND_CAPTURE = 0x43fe30;        // keyboard capture -> CFG_SET_BUCKET + apply
static const uintptr_t SWAT_FN_VIDEO_MODE_APPLY = 0x440420;       // mode apply after KEYMAP_APPLY (tentative)
static const uintptr_t SWAT_FN_PREF_ADJUST_UP = 0x440520;         // preference adjust +step (switch)
static const uintptr_t SWAT_FN_PREF_ADJUST_DOWN = 0x4407a0;       // preference adjust -step (switch)
static const uintptr_t SWAT_FN_RESOLUTION_PICKER = 0x440a20;      // scan mode table, fallback 640x480
static const uintptr_t SWAT_FN_ADAPTER_CYCLER = 0x440af0;         // adapter state cycler + VIDEO_INIT
static const uintptr_t SWAT_FN_PREF_LABEL_DISPATCH = 0x440bd0;    // category -> label string switch
static const uintptr_t SWAT_FN_STRING_RESETTER = 0x440d20;        // *this=0 + TEXT_SET(param)
static const uintptr_t SWAT_FN_PREF_LABEL_RES = 0x440d40;         // "%d X %d" resolution label
static const uintptr_t SWAT_FN_PREF_LABEL_ADAPTER = 0x440d90;     // adapter label (software/engine fields)
static const uintptr_t SWAT_FN_PREF_LABEL_DETAIL = 0x440e10;      // detail low/med/high label
static const uintptr_t SWAT_FN_PREF_LABEL_NUM_A = 0x440e60;       // numeric label field +0x14
static const uintptr_t SWAT_FN_PREF_LABEL_NUM_B = 0x440eb0;       // numeric label field +0x18
static const uintptr_t SWAT_FN_PREF_LABEL_NUM_C = 0x440f00;       // numeric label field +0x1c
static const uintptr_t SWAT_FN_PREF_LABEL_DIFF = 0x440f50;        // difficulty easy/med/hard label
static const uintptr_t SWAT_FN_PREF_LABEL_BLOOD = 0x440fa0;       // blood on/off label
static const uintptr_t SWAT_FN_PREF_LABEL_INVMOUSE = 0x440fe0;    // invert-mouse label
static const uintptr_t SWAT_FN_PREF_LABEL_FIELD13C = 0x441020;    // numeric label field +0x13c
static const uintptr_t SWAT_FN_PREF_LABEL_FLOAT = 0x441070;       // float label (__ftol)
static const uintptr_t SWAT_FN_PREF_LABEL_MS_A = 0x4410d0;        // "%d milliseconds" field +0x148
static const uintptr_t SWAT_FN_PREF_LABEL_MS_B = 0x441130;        // "%d milliseconds" field +0x14c
static const uintptr_t SWAT_FN_PREF_LABEL_DUAL = 0x441190;        // dual-table string by index
static const uintptr_t SWAT_FN_CONFIG_APPLY_BIG = 0x441210;       // config apply/persist giant (unmapped)
// MP profiles + gun picks + parsers, batch 36
static const uintptr_t SWAT_FN_MPOFC_LOAD = 0x4425d0;             // mpofc.dat profile loader
static const uintptr_t SWAT_FN_MPOFC_APPLY_DEFAULTS = 0x442cb0;   // profile defaults (DfltNickName gen)
static const uintptr_t SWAT_FN_PROFILE_CURRENT_GET = 0x442e60;    // current profile (local embedded fallback)
static const uintptr_t SWAT_FN_PROFILE_SET_BY_PTR = 0x442eb0;     // set current profile by ptr
static const uintptr_t SWAT_FN_PROFILE_SET_BY_INDEX = 0x442f20;   // set current profile by index
static const uintptr_t SWAT_FN_PROFILE_DEFAULTS = 0x442f60;       // random default names filler
static const uintptr_t SWAT_FN_PROFILE_TABLE_LOAD = 0x4430a0;     // 50-entry profile names table load
static const uintptr_t SWAT_FN_PROFILE_FIELD_SET_A = 0x443170;    // profile field0 setter (idx<10)
static const uintptr_t SWAT_FN_PROFILE_FIELD_SET_B = 0x4431b0;    // profile field setter B
static const uintptr_t SWAT_FN_PROFILE_FIELD_SET_C = 0x4431f0;    // profile field setter C
static const uintptr_t SWAT_FN_PROFILE_FIELD_SET_D = 0x443230;    // profile field+0xc setter
static const uintptr_t SWAT_FN_PROFILE_FIELD_GET_A = 0x443260;    // profile field+0 getter
static const uintptr_t SWAT_FN_PROFILE_FIELD_GET_B = 0x4432a0;    // profile field+4 getter
static const uintptr_t SWAT_FN_PROFILE_FIELD_GET_C = 0x4432e0;    // profile field+8 getter
static const uintptr_t SWAT_FN_PROFILE_FIELD_GET_D = 0x443320;    // profile field+0xc getter
static const uintptr_t SWAT_FN_PROFILE_ENSURE = 0x443350;         // ensure profile exists (defaults+alloc+push)
static const uintptr_t SWAT_FN_PROFILE_NAME_FALLBACK = 0x4435c0;  // empty name -> "0" sentinel resolve
static const uintptr_t SWAT_FN_PROFILE_LINE_PARSE = 0x4436f0;     // profile line parser (4 tokens + ints)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E878 = 0x4439e0;     // sub-object dtor (vptr 0x65e878)
static const uintptr_t SWAT_FN_BST_FIND_OR_ERROR2 = 0x443be0;     // BST find-or-error (idx out)
static const uintptr_t SWAT_FN_INDEXED_GETTER_DEFAULT = 0x443ca0; // bounds getter w/ [0] default
static const uintptr_t SWAT_FN_BST_FIND_OR_CREATE = 0x4440f0;     // BST find-or-create (path helpers)
static const uintptr_t SWAT_FN_RANDOM_GUN_PICK = 0x444280;        // weighted/uniform random gun pick
static const uintptr_t SWAT_FN_RANDOM_GUN_FILTERED = 0x444470;    // filtered random gun pick (+0xc==0)
static const uintptr_t SWAT_FN_STRUCT_RESET_SELFREF = 0x444590;   // struct reset (self-ref +0x2b)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR11 = 0x4445c0;       // two-string dtor (7 releases)
static const uintptr_t SWAT_FN_TOKEN_CHAIN_VALIDATE = 0x444660;   // 10x chained token validator
static const uintptr_t SWAT_FN_PAREN_FLOAT_LIST = 0x444cc0;       // "(f, f, ...)" float list parser
static const uintptr_t SWAT_FN_AMMO_FORMAT_PARSE = 0x444e70;      // ammo format parser ("()" -> {-1,0,0})
static const uintptr_t SWAT_FN_GUN_NAME_BY_INDEX = 0x444fe0;      // gun name by index ("<unknown>" fallback)
// roster slots + packet build, batch 33
static const uintptr_t SWAT_FN_SLOT_PICKER = 0x43a320;            // free-slot picker (mode-based range)
static const uintptr_t SWAT_FN_TEAM_COUNT_RECOMPUTE = 0x43a380;   // recount valid slots + net refresh
static const uintptr_t SWAT_FN_SLOT_LABEL = 0x43a440;             // OPS_SLOT_AI label / entry name
static const uintptr_t SWAT_FN_SUBTYPE_LABEL = 0x43a4e0;          // OPS_GAMESUBTYPE_* label getter
static const uintptr_t SWAT_FN_ENTRY_STATS_COPY = 0x43a690;       // copy 8 u16 stats fields by id
static const uintptr_t SWAT_FN_SLOT_EXISTS = 0x43a750;            // entry exists by slot (+0xc)
static const uintptr_t SWAT_FN_SLOT_MPMODEL_NAME = 0x43a790;      // slot -> mpmodel name via u16+0x52
static const uintptr_t SWAT_FN_SLOT_MPMODEL_OBJ = 0x43a800;       // slot -> mpmodel object via u16+0x52
static const uintptr_t SWAT_FN_SLOT_NAME = 0x43a860;              // slot -> entry name (or empty)
static const uintptr_t SWAT_FN_SLOT_CAMO_OBJ = 0x43a8b0;          // slot -> camo object via u16+0x54
static const uintptr_t SWAT_FN_SLOT_FIELD4 = 0x43a920;            // slot -> field+4 (fallback -1)
static const uintptr_t SWAT_FN_SLOT_FIELD8 = 0x43a970;            // slot -> field+8
static const uintptr_t SWAT_FN_SCREEN_NAME_BY_IDX = 0x43a9b0;     // screen name by index (7fc table)
static const uintptr_t SWAT_FN_ROSTER_SYNC_SWEEP = 0x43aa00;     // roster/actor sync sweep
static const uintptr_t SWAT_FN_BITFIELD_UNPACK = 0x43acd0;        // unpack [this+0x2fc] flag bits
static const uintptr_t SWAT_FN_PAIR_CLAMP_CORE = 0x43ae00;        // pair clamp core (sum constraint)
static const uintptr_t SWAT_FN_PAIR_ADJUST_F0_A = 0x43ad10;       // paired clamp adjust +0xf0 (a)
static const uintptr_t SWAT_FN_PAIR_ADJUST_F0_B = 0x43ae50;       // paired clamp adjust +0xf0 (b)
static const uintptr_t SWAT_FN_PAIR_NEGATE_F0 = 0x43af40;         // paired clamp negate-toggle +0xf0
static const uintptr_t SWAT_FN_PAIR_ADJUST_F4_A = 0x43afd0;       // paired clamp adjust +0xf4 (a)
static const uintptr_t SWAT_FN_PAIR_ADJUST_F4_B = 0x43b0c0;       // paired clamp adjust +0xf4 (b)
static const uintptr_t SWAT_FN_PAIR_NEGATE_F4 = 0x43b1b0;         // paired clamp negate-toggle +0xf4
static const uintptr_t SWAT_FN_SET_FIELD_F8 = 0x43b240;           // [this+0xf8] = param
static const uintptr_t SWAT_FN_CLAMP_F8_INC = 0x43b250;           // +0xf8 +1 clamp [0,0x78]
static const uintptr_t SWAT_FN_CLAMP_F8_DEC = 0x43b2a0;           // +0xf8 -1 clamp [0,0x78]
static const uintptr_t SWAT_FN_CLAMP_F8_NEGATE = 0x43b2f0;        // +0xf8 negate-toggle clamp
static const uintptr_t SWAT_FN_CLAMP_100_INC = 0x43b330;          // +0x100 +1 clamp [0,100]
static const uintptr_t SWAT_FN_CLAMP_100_DEC = 0x43b360;          // +0x100 -1 clamp [0,100]
static const uintptr_t SWAT_FN_CLAMP_E0_INC = 0x43b390;          // +0xe0 +1 clamp [1,100]
static const uintptr_t SWAT_FN_CLAMP_E0_DEC = 0x43b3c0;           // +0xe0 -1 clamp w/ mode wrap
static const uintptr_t SWAT_FN_MODE_VALIDATE_BYTE = 0x43b400;     // mode-based validity byte
static const uintptr_t SWAT_FN_GUN_VALIDITY = 0x43b450;           // gun index validity (2 - field!=0)
static const uintptr_t SWAT_FN_MODE_SET = 0x43b4a0;               // [this+0x44]=mode + 437f00 transitions
static const uintptr_t SWAT_FN_FIND_WITH_FALLBACK = 0x43b500;     // slot find with low-slot preference
static const uintptr_t SWAT_FN_ENTRY_PACK_FIELDS = 0x43b590;      // entry -> packet field pack
static const uintptr_t SWAT_FN_ENTRY_COPY_TO_THIS = 0x43b660;     // entry -> this copy (3 strncpy)
static const uintptr_t SWAT_FN_ROSTER_PACKET_BUILD = 0x43b910;    // type-0xc roster packet build
static const uintptr_t SWAT_FN_ROSTER_APPLY_TAGGED = 0x43ba70;    // tagged apply (u16 or 0x7fff sentinel)
static const uintptr_t SWAT_FN_BIG_FN_43BAC0 = 0x43bac0;          // unmapped large function (33k units)
// name dispatch + roster purge + layouts, batch 34
static const uintptr_t SWAT_FN_FIELD_RESETTER = 0x43d190;         // zero fields, [0x42]=1
static const uintptr_t SWAT_FN_INDEXED_GETTER_C = 0x43d1b0;       // bounds-checked array[idx] getter
static const uintptr_t SWAT_FN_DUALOBJ_CTOR_TAIL = 0x43d1d0;      // ctor tail (vptr 0x65e75c, callback slot)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E764 = 0x43d220;     // sub-object dtor (vptr 0x65e764)
static const uintptr_t SWAT_FN_NAME_DISPATCH = 0x43d280;          // name->handler linear dispatch (status/scene/players)
static const uintptr_t SWAT_FN_ENTRY_PREDICATE2 = 0x43d350;       // entry+0x300 gate + callback predicate
static const uintptr_t SWAT_FN_ENTRY_PREDICATE_COUNT = 0x43d390;  // count of predicate-passing entries
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E750 = 0x43d550;     // sub-object dtor (vptr 0x65e750)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E748 = 0x43d5d0;     // sub-object dtor (vptr 0x65e748)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E764B = 0x43d6b0;    // sub-object dtor twin (vptr 0x65e764)
static const uintptr_t SWAT_FN_LIST_REMOVE_BY_ID = 0x43d730;     // remove entries by id (entry+8)
static const uintptr_t SWAT_FN_PAIR_RELEASE = 0x43d940;          // release [0] and [1] members if set
static const uintptr_t SWAT_FN_LIST_REMOVE_BY_FIELD2 = 0x43d960;  // remove entries by field[2]
static const uintptr_t SWAT_FN_DUALOBJ_CTOR4 = 0x43d9c0;          // dualobj ctor 4 (vptr 0x65e7d4)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E7DC = 0x43deb0;     // sub-object dtor (vptr 0x65e7dc)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR_B = 0x43df50; // subclass dtor (65e76c chain)
static const uintptr_t SWAT_FN_ROSTER_PURGE = 0x43e160;           // purge entries failing client test
static const uintptr_t SWAT_FN_LIST_LAYOUT_DRAW2 = 0x43e760;      // entry rect layout variant (+0xc0 entries)
static const uintptr_t SWAT_FN_ROSTER_CLEAR_CURRENT = 0x43ee60;   // clear current roster index entry
// entity iterators + font/text + table factory, batch 31
static const uintptr_t SWAT_FN_PREFIX_CLASSIFY_A = 0x430010;      // 2-char prefix classify A (strnicmp chain)
static const uintptr_t SWAT_FN_PREFIX_CLASSIFY_B = 0x430080;      // 2-char prefix classify B
static const uintptr_t SWAT_FN_SLOT_PREDICATE = 0x4300f0;         // id<10 + field+0x14 nonzero
static const uintptr_t SWAT_FN_ACTOR_TOUCH = 0x430130;            // get obj + texture + conditional apply
static const uintptr_t SWAT_FN_PHYSICS_APPLY_WRAP = 0x4302a0;     // velocity-gated physics apply wrapper
static const uintptr_t SWAT_FN_PHYSICS_APPLY = 0x430320;          // velocity/timeout setters apply
static const uintptr_t SWAT_FN_FWD_55DEB0 = 0x430450;             // forward 0x55deb0(p,0)
static const uintptr_t SWAT_FN_FWD_55DF40_BOOL = 0x430470;        // bool via 0x55df40==0
static const uintptr_t SWAT_FN_FWD_55DE50 = 0x430490;             // forward 0x55de50
static const uintptr_t SWAT_FN_GET_OR_CREATE_55DE70 = 0x4304b0;   // 55df40 test -> 55de70 create
static const uintptr_t SWAT_FN_TRACERAY_BUMP = 0x4304e0;          // TraceRay counters++ + find 0x55e860
static const uintptr_t SWAT_FN_FWD_560E00 = 0x4305f0;             // forward 0x560e00
static const uintptr_t SWAT_FN_WORLD_GUARDED_TEXTSET = 0x430620;  // guarded TEXT_SET + 0x499d30
static const uintptr_t SWAT_FN_FWD_55E9A0 = 0x4306c0;             // forward 0x55e9a0([engine+0x4f8],...)
static const uintptr_t SWAT_FN_WORLD_GET_C114 = 0x430720;         // return [world]+0xc114
static const uintptr_t SWAT_FN_WORLD_CHOOSER = 0x430770;          // 472920 vs 472880 by world presence
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_A = 0x430790;      // iterator find (434780 gate)
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_B = 0x430830;      // iterator find (4347c0 gate)
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_C = 0x430880;      // iterator find (434750 name)
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_D = 0x4308e0;      // iterator find variant D
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_E = 0x430940;      // iterator find (dual predicate)
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_F = 0x4309b0;      // iterator find variant F
static const uintptr_t SWAT_FN_SET_FIELD_18 = 0x430a20;           // 472530(0,0) + [this+0x18]=param
static const uintptr_t SWAT_FN_ACTOR_ITER_TEST = 0x430a40;        // iterator + vtbl+0xa0 test
static const uintptr_t SWAT_FN_TEMPLATE_INIT_A = 0x430ab0;        // init-from-template A (472530+473d30)
static const uintptr_t SWAT_FN_NEAREST_ACTOR = 0x430b40;          // nearest by distance (46f550, 1e8 sentinel)
static const uintptr_t SWAT_FN_TEMPLATE_INIT_B = 0x430bf0;        // init-from-template B (float param)
static const uintptr_t SWAT_FN_NEAREST_BY_POS = 0x430c80;         // nearest by squared distance
static const uintptr_t SWAT_FN_ITER_INIT_A = 0x430cf0;            // iterate-init variant A
static const uintptr_t SWAT_FN_ITER_INIT_B = 0x430e40;            // iterate-init variant B
static const uintptr_t SWAT_FN_ITER_THUNK = 0x430f90;             // thunk: 472920()
static const uintptr_t SWAT_FN_ACTOR_FIND_BY_ID_A = 0x430fa0;     // find by 434780 id (4728d0 iter)
static const uintptr_t SWAT_FN_ACTOR_FIND_BY_ID_B = 0x430fe0;     // find by 434780 id (472920 iter)
static const uintptr_t SWAT_FN_ACTOR_FIND_BY_CLASS = 0x431020;    // find by 4347c0 class (472920 iter)
static const uintptr_t SWAT_FN_ENTITY_BASE_CTOR = 0x4310a0;       // entity base ctor (0x88, vptr 0x65e5ac)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E5B8 = 0x431160;     // sub-object dtor (vptr 0x65e5b8)
static const uintptr_t SWAT_FN_ENTITY_BASE_DTOR = 0x4311e0;       // entity base dtor (0x65e5ac chain)
static const uintptr_t SWAT_FN_ENTITY_RELEASE = 0x4312c0;         // --refcount[+0xc], destroy at 0
static const uintptr_t SWAT_FN_LIST_PUSH_OR_ADD = 0x4312f0;       // 555d10 append else ENTITYLIST_ADD
static const uintptr_t SWAT_FN_LIST_PUSH_OR_ASSIGN = 0x431320;    // 555d10 append else 0x460c00 assign
static const uintptr_t SWAT_FN_DUALPATH_APPLY = 0x431350;         // [+0x84]==0 ? 471070 : 44efc0 paths
static const uintptr_t SWAT_FN_TARGETNAME_SET = 0x431390;         // "TargetName" ini -> strncpy + vtbl+0x10
static const uintptr_t SWAT_FN_ENTITY_FWD_14 = 0x4313d0;          // [this+0x34] vtbl+0x14 + collect +0x28s
static const uintptr_t SWAT_FN_ENTITY_FWD_18 = 0x431420;          // [+0x34] vtbl+0x18 thunk
static const uintptr_t SWAT_FN_ENTITY_FWD_1C = 0x431430;          // [+0x34] vtbl+0x1c thunk
static const uintptr_t SWAT_FN_ENTITY_FWD_28 = 0x431440;          // [+0x34] vtbl+0x28 thunk
static const uintptr_t SWAT_FN_ENTITY_BROADCAST_ON = 0x431450;    // list vtbl+0x1c(p,1) + [+0x34]+0x20
static const uintptr_t SWAT_FN_ENTITY_FWD_24 = 0x431490;          // [+0x34] vtbl+0x24 thunk
static const uintptr_t SWAT_FN_ENTITY_FWD_SPECIAL = 0x4314a0;     // id 65000 -> 471110 else vtbl+0x2c
static const uintptr_t SWAT_FN_FWD_471110 = 0x4314e0;             // forward 0x471110
static const uintptr_t SWAT_FN_FWD_471070 = 0x431500;             // forward 471070(p,10,p,3)
static const uintptr_t SWAT_FN_ENTITY_REFRESH = 0x431520;         // vtbl+0x40 + timeGetTime stamp + collect
static const uintptr_t SWAT_FN_ENTITY_BROADCAST_OFF = 0x431570;   // list vtbl+0x1c(p,0) + [+0x34]+0x44
static const uintptr_t SWAT_FN_ENTITY_SPECIAL_REFRESH = 0x4315b0; // id 65000 + refresh variant
static const uintptr_t SWAT_FN_ENTITY_REFRESH2 = 0x431650;        // 471110 + refresh-if-unstamped
static const uintptr_t SWAT_FN_ENTITY_FWD_4C = 0x4316d0;          // [+0x34] vtbl+0x4c forward
static const uintptr_t SWAT_FN_ENTITY_INIT_U16 = 0x4316f0;        // 472610 + u16 fields from param obj
static const uintptr_t SWAT_FN_U16X4_COPY = 0x431720;             // 4xu16 copy (permuted middle)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E5B8 = 0x431770;     // sub-object dtor (vptr 0x65e5b8)
static const uintptr_t SWAT_FN_ENTITY_SUBCLASS_DTOR = 0x4318a0;   // entity subclass dtor (0x65e5c0 chain)
static const uintptr_t SWAT_FN_DATAFILE_READ_LOOP = 0x4319b0;     // data-file line processor (tentative)
static const uintptr_t SWAT_FN_LINEAR_NAME_FIND = 0x431b70;       // linear find by entry+0xc name
static const uintptr_t SWAT_FN_TWOSTRING_DTOR10 = 0x431c50;       // two-string dtor (3 releases)
static const uintptr_t SWAT_FN_PARAMS_PARSE2 = 0x431cb0;          // 4-token sscanf params parse
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E5D4 = 0x431df0;     // sub-object dtor (vptr 0x65e5d4)
static const uintptr_t SWAT_FN_FONT_LOAD = 0x431e70;              // font load (alloc 0x1824, create, build)
static const uintptr_t SWAT_FN_FONT_RELEASE = 0x431ef0;           // font release (free + string release)
static const uintptr_t SWAT_FN_FONT_RELOAD = 0x431f10;            // font reload + build
static const uintptr_t SWAT_FN_FONT_GLYPH_W_A = 0x431f40;         // glyph metric table A [(c&0xff)-0x20]
static const uintptr_t SWAT_FN_FONT_GLYPH_W_B = 0x431f70;         // glyph metric table B [(c&0xff)-0x20]
static const uintptr_t SWAT_FN_FONT_BUILD_METRICS = 0x431fa0;     // build glyph metrics into font struct
static const uintptr_t SWAT_FN_TEXT_DRAW_A = 0x4323d0;            // text draw wrapper A (55f520+5686b0->432410)
static const uintptr_t SWAT_FN_TEXT_DRAW_CORE = 0x432410;         // text draw core (glyph layout+blit)
static const uintptr_t SWAT_FN_TEXT_DRAW_B = 0x4325b0;            // text draw wrapper B (->432600)
static const uintptr_t SWAT_FN_TEXT_DRAW_CORE2 = 0x432600;        // text draw core variant
static const uintptr_t SWAT_FN_TEXT_WIDTH = 0x432920;             // 2-char width measure (tab/nl = 0)
static const uintptr_t SWAT_FN_TEXT_WIDTH_THUNK = 0x432990;       // thunk -> 4329b0
static const uintptr_t SWAT_FN_TEXT_LAYOUT_ENGINE = 0x4329b0;     // word-wrap layout loop
static const uintptr_t SWAT_FN_FONT_GET_8 = 0x432b20;             // return [font+8]
static const uintptr_t SWAT_FN_FONT_GET_RECT = 0x432b30;          // rect copy via 55f4b0
static const uintptr_t SWAT_FN_TEXT_DRAW_SEG_A = 0x432b60;        // segmented text draw A
static const uintptr_t SWAT_FN_TEXT_DRAW_SEG_B = 0x432c00;        // segmented text draw B
static const uintptr_t SWAT_FN_DUALOBJ_BASE_CTOR = 0x432d20;      // dualobj base ctor tail (65d6cc)
static const uintptr_t SWAT_FN_DUALOBJ_SUBCLASS_DTOR2 = 0x432de0; // subclass dtor (65e5e0: destroy + 2 releases)
static const uintptr_t SWAT_FN_REFCOUNTED_SET_TRIPLE = 0x432ed0;  // triple refcounted field setter
static const uintptr_t SWAT_FN_REFCOUNTED_SET_78 = 0x432f90;      // set field +0x78 (release/addref)
static const uintptr_t SWAT_FN_REFCOUNTED_SET_7C = 0x432fc0;      // set field +0x7c (release/addref)
static const uintptr_t SWAT_FN_REFCOUNTED_SET_80 = 0x432ff0;      // set field +0x80 (release/addref)
static const uintptr_t SWAT_FN_SCHEDULE_ACTION = 0x433810;        // timed-action enqueue (sorted insert)
static const uintptr_t SWAT_FN_SCHEDULE_FWD = 0x433980;           // conditional schedule forward (vtbl+0x18 test)
static const uintptr_t SWAT_FN_SCHEDULE_SEQ_A = 0x4339c0;         // seq++ forward 0x450de0 variant
static const uintptr_t SWAT_FN_SCHEDULE_SEQ_B = 0x433a30;         // seq++ forward 0x44f970 variant
static const uintptr_t SWAT_FN_DUAL_FORWARD_10 = 0x433aa0;        // dual vtbl+0x10 forward (+0x78/+0x80)
static const uintptr_t SWAT_FN_CAN_CONTINUE = 0x433ad0;           // can-continue check (mission/timers)
static const uintptr_t SWAT_FN_TABLE_EXISTS = 0x433b70;           // BST exists-check by name (obj+4)
static const uintptr_t SWAT_FN_TABLE_CREATE_OR_FIND = 0x433c30;   // table create-or-find factory core
static const uintptr_t SWAT_FN_TABLE_UNLOAD = 0x433d80;           // unload table by name
static const uintptr_t SWAT_FN_TABLES_REPORT = 0x433f50;          // "Loaded game data tables:" report
static const uintptr_t SWAT_FN_BST_INSERT3 = 0x433fb0;            // BST insert flavor 3 (obj+4 names)
// factory thunks (alloc -> product ctor in 0x5fxxxx-0x61xxxx), batch 24
static const uintptr_t SWAT_FN_FACTORY_417850 = 0x417850;         // alloc 0x8c -> ctor 0x5f08b0 (mTimer)
static const uintptr_t SWAT_FN_FACTORY_417D90 = 0x417d90;         // alloc 0xf0 -> ctor 0x5f5200
static const uintptr_t SWAT_FN_FACTORY_4182D0 = 0x4182d0;         // alloc 0x48 -> ctor 0x5f9890
static const uintptr_t SWAT_FN_FACTORY_418810 = 0x418810;         // alloc 0x5b4 -> ctor 0x601b40 (mSelection)
static const uintptr_t SWAT_FN_FACTORY_418D50 = 0x418d50;         // alloc 0x9c -> ctor 0x605a50
static const uintptr_t SWAT_FN_FACTORY_419290 = 0x419290;         // alloc 0x694 -> ctor 0x60a280
static const uintptr_t SWAT_FN_FACTORY_4197D0 = 0x4197d0;         // alloc 0xa0 -> ctor 0x60e440
static const uintptr_t SWAT_FN_FACTORY_419D10 = 0x419d10;         // alloc 0x514 -> ctor 0x615420
static const uintptr_t SWAT_FN_FACTORY_41A250 = 0x41a250;         // alloc 0xfdc -> ctor 0x6178f0
static const uintptr_t SWAT_FN_FACTORY_41A4F0 = 0x41a4f0;         // alloc 0xfdc -> ctor 0x617b00
static const uintptr_t SWAT_FN_FACTORY_41A790 = 0x41a790;         // alloc 0xfdc -> ctor 0x617d10
static const uintptr_t SWAT_FN_FACTORY_41A8D0 = 0x41a8d0;         // alloc 0xbc -> ctor 0x6182d0
static const uintptr_t SWAT_FN_FACTORY_41AF10 = 0x41af10;         // alloc 0x60 -> ctor 0x619aa0
static const uintptr_t SWAT_FN_FACTORY_41AFF0 = 0x41aff0;         // alloc 0x60 -> ctor 0x619bb0
static const uintptr_t SWAT_FN_DUALOBJ6_DTOR = 0x4170e0;          // dualobj6 teardown (0x65db98 chain)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR6 = 0x417400;        // two-string dtor (vptr 0x65d56c)
static const uintptr_t SWAT_FN_MULTI_VPTR_RESET = 0x41aab0;       // set 7 sub-vptrs to 0x65d56c, main 0x65dcdc
// world/session + actors + vec helpers, batch 25
static const uintptr_t SWAT_FN_KEYED_ENTRY_UPSERT = 0x41b0f0;     // 5-dword entry find-or-append by string key
static const uintptr_t SWAT_FN_TABLE_LOOKUP_A = 0x41b1b0;         // 0x10-stride table lookup (out flag byte)
static const uintptr_t SWAT_FN_TABLE_LOOKUP_B = 0x41b240;         // 0x10-stride table lookup (out dword)
static const uintptr_t SWAT_FN_TABLE_FIND_RECURSIVE = 0x41b2d0;   // recursive parent-chain table find
static const uintptr_t SWAT_FN_TABLE_APPLY_ALL = 0x41b340;        // apply 0x4711e0(byte,byte) per entry
static const uintptr_t SWAT_FN_ENTRY5_INIT = 0x41b390;            // 5-field entry ctor {p1,p2,i+1,b4,b5}
static const uintptr_t SWAT_FN_FORWARD_VT24 = 0x41b3c0;           // *(param1+*[this+4]) vtbl+0x24 (p2,p3)
static const uintptr_t SWAT_FN_WORLD_CTOR = 0x41b4e0;             // world object ctor (0xc14c, vptr 0x65e140)
static const uintptr_t SWAT_FN_WORLD_DTOR = 0x41b640;             // world object dtor
static const uintptr_t SWAT_FN_WORLD_CLEANUP_PARTS = 0x41b730;    // world cleanup helper (432ed0/ff0/fc0 + 44ef50)
static const uintptr_t SWAT_FN_MISSION_START_SEQUENCE = 0x41b780; // swt_start/char_start loops + session begin
static const uintptr_t SWAT_FN_WHEEL_SEND_2D = 0x41b900;          // thunk: WHEEL_CLIENT_SEND(0x2d,0,0,0,0,1)
static const uintptr_t SWAT_FN_CLIENT_STOPPED = 0x41b920;         // log "Client %d Stopped" + clear flag
static const uintptr_t SWAT_FN_WORLD_BLOB_ATTACH = 0x41b950;      // blob attach step (tentative)
static const uintptr_t SWAT_FN_VEC8_SUBOBJ_DTOR_J = 0x41bef0;     // sub-object dtor (vptr 0x65e234)
static const uintptr_t SWAT_FN_WORLD_JOIN_STEP = 0x41bf40;        // world join/session step (tentative)
static const uintptr_t SWAT_FN_BLOB_INIT = 0x41c2b0;              // blob init wrapper (zero fields, chunk 0x80, append)
static const uintptr_t SWAT_FN_ROSTER_UNLINK = 0x41c9d0;          // dual-list index unlink + 1000ms stamp
static const uintptr_t SWAT_FN_ENTITY_SPAWN_A = 0x41ca60;         // spawn by packet type param[3]
static const uintptr_t SWAT_FN_ENTITY_SPAWN_B = 0x41cb80;         // spawn by packet type param[2]
static const uintptr_t SWAT_FN_ENTITY_SPAWN_BY_NAME = 0x41cca0;   // spawn by classname lookup
static const uintptr_t SWAT_FN_WORLD_FWD_54 = 0x41cdf0;           // [this+0xc0b0] vtbl+0x54 forward (null-guarded)
static const uintptr_t SWAT_FN_WORLD_FWD_58 = 0x41ce00;           // [this+0xc0b0] vtbl+0x58 forward (null-guarded)
static const uintptr_t SWAT_FN_WORLD_TICK = 0x41ce10;             // world/session per-frame update (tentative)
static const uintptr_t SWAT_FN_VEC3_ADD_SCALAR = 0x41d380;        // out = vec + scalar (component-wise)
static const uintptr_t SWAT_FN_CHANNEL_SET_FLAG = 0x41d3d0;       // byte at this+0xc0d0+idx = val (+notify)
static const uintptr_t SWAT_FN_MESH_RESOLVE = 0x41d400;           // string->mesh resolve + create/push (tentative)
static const uintptr_t SWAT_FN_GATHER_STRINGS = 0x41d5d0;         // concat list strings into global buffers
static const uintptr_t SWAT_FN_WHEEL_SEND_11 = 0x41d670;          // thunk: WHEEL_CLIENT_SEND(0x11,...)
static const uintptr_t SWAT_FN_COPY10 = 0x41d890;                 // 10-byte record copy
static const uintptr_t SWAT_FN_ACTOR_PREDICATE = 0x41dd10;        // actor filter (kind gate + per-type tests)
static const uintptr_t SWAT_FN_ACTOR_FIND_BY_NAME_ID = 0x41df20;  // find actor by type-name + id field
static const uintptr_t SWAT_FN_ACTOR_FIND_BY_KIND = 0x41df90;     // find actor by kind byte (+0xaf4)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E288 = 0x41e0b0;     // sub-object dtor (vptr 0x65e288)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E22C = 0x41e140;     // sub-object dtor (vptr 0x65e22c)
static const uintptr_t SWAT_FN_FORWARD_472530 = 0x41e1a0;         // thunk: FUN_472530(0,0)
static const uintptr_t SWAT_FN_ACTOR_MOVE_STEP = 0x41e240;        // actor movement/steering step
static const uintptr_t SWAT_FN_ACTOR_INTEGRATE = 0x41e500;        // actor integrate (type switch)
static const uintptr_t SWAT_FN_LOS_CACHE_LOOKUP = 0x41e890;       // segment cache find/insert (bidirectional)
static const uintptr_t SWAT_FN_VEC3_SUB = 0x41e950;               // out = a - b (fastcall this=a)
static const uintptr_t SWAT_FN_VEC3_LENGTH = 0x41e980;            // vec3 length (ST0 return; decompile empty)
static const uintptr_t SWAT_FN_VEC3_ASSIGN = 0x41e9c0;            // vec3 assign w/ dirty-check invalidate
static const uintptr_t SWAT_FN_VEC2S_COPY = 0x41e9f0;             // u16-pair copy
static const uintptr_t SWAT_FN_ACTOR_CTOR = 0x41ea10;             // actor/world entry ctor (vptr 0x65e2a0)
static const uintptr_t SWAT_FN_ACTOR_DTOR = 0x41eb90;             // actor/world entry dtor
static const uintptr_t SWAT_FN_TIMED_ACTION = 0x41ec40;           // schedule timed action via 0x433810 (tentative)
static const uintptr_t SWAT_FN_PERIODIC_UPDATE = 0x41ec80;        // throttled periodic update (tentative)
// analyzer-gap finds (batch 25 addendum)
static const uintptr_t SWAT_FN_VEC8_SUBCLASS_CTOR = 0x401000;     // first .text function: 0x65d390-class ctor (static init)
static const uintptr_t SWAT_FN_SUBOBJ_SCALAR_DTOR_65E234 = 0x41bf20; // scalar-deleting wrapper for 0x41bef0 body
// physics/console batch 26
static const uintptr_t SWAT_FN_FORWARD_41F2F0 = 0x41f2f0;         // [+0x7c] vtbl+0x24/+0x30 forward + post-check
static const uintptr_t SWAT_FN_FORWARD_41F350 = 0x41f350;         // [+0x7c] vtbl+0x28 forward
static const uintptr_t SWAT_FN_THROTTLED_DISPATCH = 0x41fa20;     // type 0x58 time-window gated schedule
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E38C = 0x41fab0;     // sub-object dtor (vptr 0x65e38c)
static const uintptr_t SWAT_FN_ACTOR_SWEEP = 0x41fb60;            // per-actor delta sweep -> collision resolve
static const uintptr_t SWAT_FN_COLLISION_RESOLVE = 0x41fcc0;      // collision detection/resolution (recursive)
static const uintptr_t SWAT_FN_SEGMENT_CACHE_FIND = 0x4200f0;     // segment cache lookup (second table view)
static const uintptr_t SWAT_FN_BLEND_WEIGHTS = 0x4201d0;          // complementary pair weights from +0x184 fields
static const uintptr_t SWAT_FN_RAYMARCH_STEP = 0x420320;          // trace-step loop A (radius-dist advance)
static const uintptr_t SWAT_FN_RAYMARCH_STEP_B = 0x420460;        // trace-step loop B
static const uintptr_t SWAT_FN_ACTOR_PHYSICS_STEP = 0x420590;     // actor physics step (trace/normalize/scale)
static const uintptr_t SWAT_FN_VEC3_ADD_ASSIGN = 0x420b30;        // this += vec
static const uintptr_t SWAT_FN_VEC3_SCALE_OUT = 0x420b60;         // out = this * scalar
static const uintptr_t SWAT_FN_VEC3_DISTANCE = 0x420bc0;          // distance between vec3s
static const uintptr_t SWAT_FN_VEC3_NORMALIZE = 0x420c00;         // normalize in place (zero-safe)
static const uintptr_t SWAT_FN_ACTOR_MOVE_STEP2 = 0x420c50;       // actor move variant (2304 teleport check)
static const uintptr_t SWAT_FN_CONSOLE_CTOR = 0x421040;           // console object ctor (0x107c, 512-entry array)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65D784 = 0x4211c0;     // sub-object dtor (vptr 0x65d784)
static const uintptr_t SWAT_FN_CONSOLE_DTOR = 0x421240;           // console object dtor
static const uintptr_t SWAT_FN_CONSOLE_RENDER_LINES = 0x4214a0;   // console visible-lines render
static const uintptr_t SWAT_FN_CONSOLE_KEY_DISPATCH = 0x421890;   // key -> command string -> CONSOLE_EXECUTE
// bindings/stringmap/UI broadcasts, batch 27
static const uintptr_t SWAT_FN_EXEC_SCRIPT_FILE = 0x422aa0;       // resolve file, execute lines via console
static const uintptr_t SWAT_FN_BINDING_SET = 0x422e50;            // name->object binding set/remove (+0x1038 list)
static const uintptr_t SWAT_FN_STRINGMAP_FIND = 0x4231e0;         // string map find-or-insert, returns value str
static const uintptr_t SWAT_FN_STRINGMAP_UPSERT = 0x423260;       // string map upsert (key+value)
static const uintptr_t SWAT_FN_LOOKAT_COMPUTE = 0x4244b0;         // flag-gated lookat delta log (tentative)
static const uintptr_t SWAT_FN_OPEN_WITH_SHELL = 0x424c90;        // ShellExecuteA in cwd wrapper
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E438 = 0x424e00;     // sub-object dtor (vptr 0x65e438)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR7 = 0x424e80;        // two-string dtor variant (460f90 x2)
static const uintptr_t SWAT_FN_BROADCAST_VT4C = 0x424f30;         // list broadcast vtbl+0x4c forward (subtick A)
static const uintptr_t SWAT_FN_BROADCAST_VT60_REV = 0x424f60;     // list broadcast vtbl+0x60 reverse (subtick B)
static const uintptr_t SWAT_FN_BROADCAST_409D60 = 0x424f80;       // short-circuit dispatch via 0x409d60 thunk
static const uintptr_t SWAT_FN_BROADCAST_409DA0 = 0x424fd0;       // short-circuit dispatch via 0x409da0 thunk
static const uintptr_t SWAT_FN_BROADCAST_409D90 = 0x425020;       // short-circuit dispatch via 0x409d90 thunk
static const uintptr_t SWAT_FN_BROADCAST_VT40 = 0x4250c0;         // list broadcast vtbl+0x40 (engine key slot8)
static const uintptr_t SWAT_FN_BROADCAST_VT44 = 0x425110;         // list broadcast vtbl+0x44 (engine key slot9)
static const uintptr_t SWAT_FN_BROADCAST_VT48 = 0x425160;         // list broadcast vtbl+0x48
static const uintptr_t SWAT_FN_BROADCAST_VT58 = 0x4251e0;         // list broadcast vtbl+0x58 (void)
static const uintptr_t SWAT_FN_BROADCAST_VT54 = 0x425210;         // list broadcast vtbl+0x54 (void)
static const uintptr_t SWAT_FN_TEXT_LAYOUT = 0x425260;            // text measure/layout into RECT (tentative)
// file managers + SCI messages, batch 28
static const uintptr_t SWAT_FN_COMPOSITE_KEY_FIND = 0x425780;     // sprintf-composed key BST lookup
static const uintptr_t SWAT_FN_BIGLIST_DTOR = 0x425900;           // nested-list dtor (0x65e454 chain)
static const uintptr_t SWAT_FN_SCI_MESSAGE_PARSE = 0x426650;      // SCI message file parser (state +0x50)
static const uintptr_t SWAT_FN_LISTOBJ_DTOR2 = 0x426ad0;          // list-object dtor (0x65e480)
static const uintptr_t SWAT_FN_LIST_CLEAR = 0x426b80;             // clear list entries via 0x55e250
static const uintptr_t SWAT_FN_DIALOG_LINE_CHECK = 0x426bc0;      // last-char '!' name test (tentative)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E480 = 0x426c20;     // sub-object dtor (vptr 0x65e480)
static const uintptr_t SWAT_FN_BST_FIND_INDEX = 0x426ca0;         // BST find -> u16 index or -1
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E468 = 0x426d70;     // sub-object dtor (vptr 0x65e468)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E470 = 0x426e60;     // sub-object dtor (vptr 0x65e470)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR8 = 0x426ee0;        // two-string entry dtor (3 releases)
static const uintptr_t SWAT_FN_OBJ65E488_CTOR = 0x426f80;         // ctor (vptr 0x65e488, member 0x65e440)
static const uintptr_t SWAT_FN_OBJ65E488_DTOR = 0x427030;         // dtor for 0x426f80 class (8 releases)
static const uintptr_t SWAT_FN_INDEXED_STRING_COPY = 0x427140;    // copy list[idx] string to buffer
static const uintptr_t SWAT_FN_STARTUP_MEMBER_CTOR2 = 0x427190;   // startup member ctor (0x65e48c family)
static const uintptr_t SWAT_FN_STARTUP_MEMBER_DTOR2 = 0x4272d0;   // startup member dtor
static const uintptr_t SWAT_FN_FILEMGR_BUILD = 0x427390;          // startup: exe-dir paths + open + register dirs
static const uintptr_t SWAT_FN_REGISTER_SEARCH_DIRS = 0x427670;  // strtok search-dir registration
static const uintptr_t SWAT_FN_FILEMGR_OPEN = 0x4278f0;           // file-manager open/search implementation
// mod applicators + entity list + params parsers, batch 29
static const uintptr_t SWAT_FN_MISSION_NAME_MATCH = 0x429290;     // "Mission_Main" name compare loop (tentative)
static const uintptr_t SWAT_FN_MISSION_NAME_MATCH_WRAP = 0x429470; // GET_FIELD_7F8 + name match wrapper
static const uintptr_t SWAT_FN_BIG_FN_429490 = 0x429490;          // unmapped large function (22k decompile units)
static const uintptr_t SWAT_FN_RESETTER_42A1C0 = 0x42a1c0;        // vptr=0x65d794, zero [1..3]
static const uintptr_t SWAT_FN_BIG_FN_WRAP = 0x42a1e0;            // GET_FIELD_7F8 + 0x429490 wrapper
static const uintptr_t SWAT_FN_MOD_APPLY_AMMO = 0x42a200;         // modammodefs.dat applicator
static const uintptr_t SWAT_FN_MOD_APPLY_CAMO = 0x42a260;         // modcamo.dat applicator
static const uintptr_t SWAT_FN_MOD_APPLY_MPMODELS = 0x42a2c0;     // modmpmodels.dat applicator
static const uintptr_t SWAT_FN_MOD_APPLY_GUNS = 0x42a320;         // modguns.dat applicator
static const uintptr_t SWAT_FN_MOD_APPLY_SKINS = 0x42a380;        // modskins.dat applicator
static const uintptr_t SWAT_FN_MOD_APPLY_EFFECTS = 0x42a3e0;      // modeffects.dat applicator
static const uintptr_t SWAT_FN_MOD_APPLY_SPRITES = 0x42a440;      // modsprites.dat applicator
static const uintptr_t SWAT_FN_MOD_APPLY_STRINGS = 0x42a4a0;      // Pattern-A strings applicator
static const uintptr_t SWAT_FN_MOD_APPLY_MENUSTRINGS = 0x42a680;  // Pattern-A menustrings applicator
static const uintptr_t SWAT_FN_MOD_APPLY_CONFIG = 0x42a7f0;       // modconfig.dat applicator
static const uintptr_t SWAT_FN_MOD_APPLY_ITEMS = 0x42a850;        // moditems.dat applicator wrapper
static const uintptr_t SWAT_FN_ITEMS_SECTION_PARSE = 0x42a8b0;    // Items section parser
static const uintptr_t SWAT_FN_MOD_FILE_APPLY = 0x42ab60;         // generic mod-file applicator (filename param)
static const uintptr_t SWAT_FN_ROSTER_ACTIVATE = 0x42acc0;        // BST index -> roster entry activate (+0xc4)
static const uintptr_t SWAT_FN_ROSTER_DEACTIVATE = 0x42ad40;      // roster+0xc4 = 0 + notify 0x55b2d0(1,0)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E4A8 = 0x42ae50;     // sub-object dtor (vptr 0x65e4a8)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E498 = 0x42af00;     // sub-object dtor (vptr 0x65e498)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E490 = 0x42af80;     // sub-object dtor (vptr 0x65e490)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR9 = 0x42afe0;        // two-string entry dtor (5 releases)
static const uintptr_t SWAT_FN_BST_INSERT_NUMERIC = 0x42b060;     // BST insert by short key compare
static const uintptr_t SWAT_FN_BST_FIND_OR_DEFAULT = 0x42b260;    // BST find w/ default fallback 0x42e120
static const uintptr_t SWAT_FN_INDEXED_GETTER2 = 0x42b320;        // double-indirection indexed getter
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E288B = 0x42b780;    // sub-object dtor (vptr 0x65e288, member form)
static const uintptr_t SWAT_FN_PARAMS_SECTION_PARSE = 0x42b800;   // parameters section sscanf parser
static const uintptr_t SWAT_FN_STRING_ID_RESOLVE = 0x42b9c0;      // string-id resolve/register (tentative)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E4D0 = 0x42bdd0;     // sub-object dtor (vptr 0x65e4d0)
static const uintptr_t SWAT_FN_U16X4_INIT = 0x42be30;             // four-u16 field init
static const uintptr_t SWAT_FN_ENTITYLIST_SUBCLASS_DTOR = 0x42beb0; // entity-list subclass dtor (0x65e4bc chain)
static const uintptr_t SWAT_FN_ENTITYLIST_CTOR = 0x42bf50;        // entity list ctor (0x1000 slots, mode param)
static const uintptr_t SWAT_FN_ENTITYLIST_DTOR = 0x42bfe0;        // entity list dtor (destroy entries if mode)
static const uintptr_t SWAT_FN_ENTITYLIST_ADD = 0x42c030;         // add (free slot or append; full fatal)
static const uintptr_t SWAT_FN_ENTITYLIST_SET_AT = 0x42c0a0;      // set-at index (destroy old, grow count)
static const uintptr_t SWAT_FN_ENTITYLIST_REMOVE_AT = 0x42c0f0;   // destroy + zero slot
static const uintptr_t SWAT_FN_ENTITYLIST_REMOVE_VALUE = 0x42c120; // zero slot by ptr value
static const uintptr_t SWAT_FN_ENTITYLIST_INDEX_OF = 0x42c160;    // index-of ptr or -1
static const uintptr_t SWAT_FN_ENTITYLIST_FIND_NAME = 0x42c190;   // cursor name find -> entry+0x34 object
static const uintptr_t SWAT_FN_ENTITYLIST_APPLY_A = 0x42c210;     // broadcast 0x4711b0 gated (entry+0x84==0)
static const uintptr_t SWAT_FN_ENTITYLIST_APPLY_B = 0x42c270;     // broadcast 0x431420
static const uintptr_t SWAT_FN_ENTITYLIST_APPLY_C = 0x42c2b0;     // broadcast 0x431430
static const uintptr_t SWAT_FN_ENTITYLIST_SWEEP = 0x42c2f0;       // two-phase sweep (431450 + actor sweep + 431490)
static const uintptr_t SWAT_FN_ENTITYLIST_APPLY_D = 0x42c360;     // broadcast 0x4312e0
static const uintptr_t SWAT_FN_ENTITYLIST_APPLY_E = 0x42c3a0;     // broadcast 0x431440
static const uintptr_t SWAT_FN_ENTITYLIST_APPLY_F = 0x42c3e0;     // broadcast 0x431570(param)
static const uintptr_t SWAT_FN_ENTITYLIST_GATED = 0x42c420;       // gated broadcast 0x4711d0 -> 0x431350
static const uintptr_t SWAT_FN_ENTITYLIST_APPLY_G = 0x42c470;     // broadcast 0x431500(p1,p2)
static const uintptr_t SWAT_FN_ENTITYLIST_GATHER = 0x42c4b0;      // gather via 0x4316d0 count advance
static const uintptr_t SWAT_FN_BST_FIND_OR_ERROR = 0x42c650;      // BST find; miss -> fatal-style log + default
static const uintptr_t SWAT_FN_MEMBER_DTOR_65E508 = 0x42cb20;     // member dtor (vptr 0x65e508 at +8)
static const uintptr_t SWAT_FN_MISSION_PARAMS_PARSE = 0x42cbb0;   // mission params sscanf parse (tentative)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E508 = 0x42ce80;     // sub-object dtor (vptr 0x65e508)
static const uintptr_t SWAT_FN_SUBOBJ_DTOR_65E4F8 = 0x42cfb0;     // sub-object dtor (vptr 0x65e4f8)
// dualobj family + camo parsers + nested lists, batch 21
static const uintptr_t SWAT_FN_DUALOBJ_CTOR = 0x40e000;           // dual-member ctor (vptr chain 65d6cc->65d5f0, radii max)
static const uintptr_t SWAT_FN_DUALOBJ_DTOR = 0x40e140;           // dual-member dtor (full)
static const uintptr_t SWAT_FN_DUALOBJ_DTOR_TAIL = 0x40e3b0;      // dual-member dtor tail (unregister 55fe10)
static const uintptr_t SWAT_FN_CLONEABLE_CLONE2 = 0x40e420;       // 0x1c clone factory (vptr 0x65d568, deep copy)
static const uintptr_t SWAT_FN_VEC8_SUBOBJ_DTOR_G = 0x40e4f0;     // sub-object dtor (vptr 0x65d6c4)
static const uintptr_t SWAT_FN_BUFFER_RELEASE = 0x40e570;         // EM_FREE buffer at +0x10, zero fields
static const uintptr_t SWAT_FN_DUALOBJ_DTOR_A = 0x40e5c0;         // dual-member dtor twin A
static const uintptr_t SWAT_FN_DUALOBJ_DTOR_B = 0x40e670;         // dual-member dtor twin B
static const uintptr_t SWAT_FN_MULTIOBJ_DTOR = 0x40e960;          // multi-member dtor (5 sub-vptrs -> VEC8 base)
static const uintptr_t SWAT_FN_CAMOS_SECTION_PARSE = 0x40ebc0;    // Camos section parser
static const uintptr_t SWAT_FN_CAMOTEX_SECTION_PARSE = 0x40ee90;  // CamoTex section parser
static const uintptr_t SWAT_FN_WILDCARD_MATCH = 0x40f1a0;         // *-wildcard matcher over entry array (tentative)
static const uintptr_t SWAT_FN_PICK_RANDOM_BY_BYTE = 0x40f330;    // random index pick by entry byte
static const uintptr_t SWAT_FN_BST_REMOVE = 0x40f3b0;             // BST node removal (child transplant)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR3 = 0x40f6d0;        // two-string entry dtor (3 releases)
static const uintptr_t SWAT_FN_VEC8_SUBOBJ_DTOR_H = 0x40f7c0;     // sub-object dtor (vptr 0x65d704)
static const uintptr_t SWAT_FN_VEC8_SUBOBJ_DTOR_I = 0x40f870;     // sub-object dtor (vptr 0x65d6f4)
static const uintptr_t SWAT_FN_TWOSTRING_DTOR2 = 0x40f8d0;        // two-string entry dtor (2 releases)
static const uintptr_t SWAT_FN_BST_INSERT2 = 0x40f920;            // BST insert flavor 2 (names at object+0)
static const uintptr_t SWAT_FN_NESTEDLIST_FIND = 0x40fc70;        // nested-list find by this+4 name
static const uintptr_t SWAT_FN_NESTEDLIST_APPLY = 0x40fd00;       // nested-list apply-on-match
static const uintptr_t SWAT_FN_DUALOBJ_DTOR2 = 0x40fdf0;          // dual-member dtor (vptr 0x65d734)
static const uintptr_t SWAT_FN_FIRST_MATCH_ID = 0x40fe80;         // first entry passing vtbl[0] predicate -> [1]
static const uintptr_t SWAT_FN_NESTEDLIST_FIND2 = 0x40fed0;       // nested-list find by this+0 key
static const uintptr_t SWAT_FN_LIST_HAS_SPACE = 0x40ff60;         // count != capacity predicate (packed return)
static const uintptr_t SWAT_FN_SELECT_BY_ID = 0x40ff80;           // select entry by short id + apply
static const uintptr_t SWAT_FN_CYCLE_SELECTION = 0x40ffd0;        // cycle to next predicate-passing entry + apply
static const uintptr_t SWAT_FN_FILEMGR_FROM_INI = 0x55aeb0;       // build file-manager chain from swat.ini paths
static const uintptr_t SWAT_FN_REGISTER_FILEMGR = 0x5574e0;       // hand file-manager object to framework
static const uintptr_t SWAT_FN_INI_GET_INT = 0x42d8b0;            // ini int getter with default (memory limits)
static const uintptr_t SWAT_FN_STATE_ENTER = 0x4082e0;            // enter initial state (1 normal / 8 nointro-map)
static const uintptr_t SWAT_G_SPLASH_HWND = 0x6c0de8;             // splash dialog HWND global
static const uintptr_t SWAT_FN_RM_MODS_REGISTERED = 0x42abc0; // RMMods::Registered(name) hash lookup (Enhanced)
static const uintptr_t SWAT_FN_CFG_LOOKUP_BUTTON = 0x422a50;  // cfg object: lookup "btn <action>" binding code
static const uintptr_t SWAT_FN_CFG_SET_BUCKET = 0x422a20;   // cfg object: write binding into a bucket
static const uintptr_t SWAT_FN_KEYMAP_APPLY = 0x4401e0;     // keymap apply (re-reads swat.cfg binds)
static const uintptr_t SWAT_FN_KEYMAP_RESET = 0x4400a0;     // reset-to-defaults handler (chord-reset patch site)
static const uintptr_t SWAT_FN_CONSOLE_TOGGLE = 0x4063e0;   // engine console toggle (thiscall on engine)
static const uintptr_t SWAT_FN_CONSOLE_EXECUTE = 0x4218d0;  // console execute (hooked for mission-only guards)
static const uintptr_t SWAT_FN_CONSOLE_CHEAT_CHECK = 0x421c40;
static const uintptr_t SWAT_FN_CONSOLE_PRINT = 0x421e50;
static const uintptr_t SWAT_FN_DECAL_SPAWN = 0x517120;      // ("decal", hitPos, intoDir, "sprite=...")
static const uintptr_t SWAT_FN_CHAR_SECURE = 0x5e5580;      // secure/restrain a character (quick restrain)
static const uintptr_t SWAT_FN_NOTIFY_SECURE = 0x42f7e0;    // notify after secure (quick restrain)
static const uintptr_t SWAT_FN_CAMERA_SET_PROJECTION = 0x579030;
static const uintptr_t SWAT_FN_SRAND = 0x62ac9d;            // engine RNG seeder (-seed)
static const uintptr_t SWAT_FN_SKIN_UPDATE = 0x5744c0;      // skin instance update (ragdoll pose point)
static const uintptr_t SWAT_FN_SKELETON_FK = 0x573bb0;      // skeleton forward kinematics (ragdoll)
static const uintptr_t SWAT_FN_BULLET_HIT_HANDLER = 0x61cbb0;
static const uintptr_t SWAT_FN_SEH_BULLET_HIT = 0x65bb8c;   // SEH handler pushed by that handler's prologue
static const uintptr_t SWAT_FN_SEH_CLIENT_TICK = 0x6593ea;  // SEH handler pushed by WheelDoor::ClientTick prologue
static const uintptr_t SWAT_FN_DX_ERROR_HANDLER = 0x559100; // DirectX error reporter (movie screen)
static const uintptr_t SWAT_FN_VSPRINTF = 0x62bb60;         // game's vsprintf (FatalError formatting; Enhanced _vsprintf_0062BB60)
static const uintptr_t SWAT_FN_SET_MODE = 0x407c30;         // display-mode setter (slot-patched by HookSetMode)
static const uintptr_t SWAT_FN_OPEN_SCENE = 0x428540;       // mission loader: opens "<scene>.scn"
static const uintptr_t SWAT_FN_CFG_SAVE = 0x4420e0;         // config save (chord re-assert hook)
static const uintptr_t SWAT_FN_PROMPT_MSG = 0x536fa0;       // prompt message fn (capture-message hook)
static const uintptr_t SWAT_FN_SET_VIEWPORT = 0x55ac30;     // ViewEngine::SetViewport (Enhanced)
static const uintptr_t SWAT_FN_VIEW_UPDATE_VIEWPORT = 0x406450; // ViewGame::UpdateViewport (Enhanced)
static const uintptr_t SWAT_FN_TEXTURE_CREATE = 0x565f30;   // CTexture::Create (Enhanced)
static const uintptr_t SWAT_FN_TEXTURE_LOAD_FROM_STREAM = 0x5661f0; // CTexture::LoadFromStream (Enhanced)
static const uintptr_t SWAT_FN_TEXTURE_LOAD_TGA = 0x584480; // TGA texture loader region (notes/16bit-color-sites.md)
static const uintptr_t SWAT_FN_TEXTURE_CONVERT = 0x57f910;  // page converter (FUN_0057f910; lightmap32 caves)
static const uintptr_t SWAT_FN_MOVIE_OPEN = 0x57bde0;       // movie screen player (AMMultiMediaStream build)
static const uintptr_t SWAT_FN_FRAME_ROUTINE = 0x566c40;    // frame routine (renderer sync-lock return site)
static const uintptr_t SWAT_FN_DISPLAYMODE_CHECK = 0x55bc80; // 16-bit colour-mode check tail (FUN_0055bc80)
static const uintptr_t SWAT_FN_SPEECH_WRAPPER = 0x603320;   // direct-voice speech wrapper (mute/occlusion hook)

// ---- patch sites: menu resolution immediates (containing fn unnamed) -------
static const uintptr_t SWAT_SITE_MENU_FALLBACK_W_INSTR = 0x403490;  // mov eax,<w>
static const uintptr_t SWAT_SITE_MENU_FALLBACK_W_VAL = 0x403491;
static const uintptr_t SWAT_SITE_MENU_FALLBACK_H_INSTR = 0x403495;  // mov ecx,<h>
static const uintptr_t SWAT_SITE_MENU_FALLBACK_H_VAL = 0x403496;
static const uintptr_t SWAT_SITE_DEBRIEF_RES_H_INSTR = 0x522ecd;    // push <h>
static const uintptr_t SWAT_SITE_DEBRIEF_RES_H_VAL = 0x522ece;
static const uintptr_t SWAT_SITE_DEBRIEF_RES_W_INSTR = 0x522ed2;    // push <w>
static const uintptr_t SWAT_SITE_DEBRIEF_RES_W_VAL = 0x522ed3;
// draw distance far-plane push inside UpdateViewport
static const uintptr_t SWAT_SITE_DRAWDIST_PUSH = SWAT_FN_VIEW_UPDATE_VIEWPORT + 0xa5;
static const uintptr_t SWAT_SITE_DRAWDIST_VAL = SWAT_FN_VIEW_UPDATE_VIEWPORT + 0xa6;
static const uintptr_t SWAT_SITE_DRAWDIST_LEA = SWAT_FN_VIEW_UPDATE_VIEWPORT + 0xaa;
// FOV camera call inside SetViewport
static const uintptr_t SWAT_SITE_FOV_CALL = SWAT_FN_SET_VIEWPORT + 0x77;
static const uintptr_t SWAT_SITE_FOV_REL32 = SWAT_FN_SET_VIEWPORT + 0x78;
// 16-bit check branch inside the display-mode check
static const uintptr_t SWAT_SITE_16BIT_CHECK = SWAT_FN_DISPLAYMODE_CHECK + 0xd5;
// mode-list filter keep-test (in-game resolution unlock)
static const uintptr_t SWAT_SITE_MODE_FILTER = 0x55cff1;
// legacy SetMode vtable slot (HookSetMode rewrites the pointer stored here)
static const uintptr_t SWAT_SITE_SETMODE_SLOT = 0x65d4c8;
// console table immediates inside ConsoleExecute
static const uintptr_t SWAT_SITE_CONSOLE_TABLE_IMM1 = SWAT_FN_CONSOLE_EXECUTE + 0x108;
static const uintptr_t SWAT_SITE_CONSOLE_TABLE_IMM2 = SWAT_FN_CONSOLE_EXECUTE + 0x113;
static const uintptr_t SWAT_SITE_CONSOLE_TABLE_IMM3 = SWAT_FN_CONSOLE_EXECUTE + 0x2c3;
// texture size limit immediates (cmp + error-message push) in Create/LoadFromStream/TGA loader
static const uintptr_t SWAT_SITE_TEX_CREATE_CMP_W = SWAT_FN_TEXTURE_CREATE + 0x50;
static const uintptr_t SWAT_SITE_TEX_CREATE_LIMIT_W = SWAT_FN_TEXTURE_CREATE + 0x52;
static const uintptr_t SWAT_SITE_TEX_CREATE_CMP_H = SWAT_FN_TEXTURE_CREATE + 0x58;
static const uintptr_t SWAT_SITE_TEX_CREATE_LIMIT_H = SWAT_FN_TEXTURE_CREATE + 0x5a;
static const uintptr_t SWAT_SITE_TEX_CREATE_MSG_INSTR = SWAT_FN_TEXTURE_CREATE + 0x66;
static const uintptr_t SWAT_SITE_TEX_CREATE_MSG_VAL = SWAT_FN_TEXTURE_CREATE + 0x67;
static const uintptr_t SWAT_SITE_TEX_LOAD_CMP_W = SWAT_FN_TEXTURE_LOAD_FROM_STREAM + 0x86;
static const uintptr_t SWAT_SITE_TEX_LOAD_LIMIT_W = SWAT_FN_TEXTURE_LOAD_FROM_STREAM + 0x88;
static const uintptr_t SWAT_SITE_TEX_LOAD_CMP_H = SWAT_FN_TEXTURE_LOAD_FROM_STREAM + 0x8e;
static const uintptr_t SWAT_SITE_TEX_LOAD_LIMIT_H = SWAT_FN_TEXTURE_LOAD_FROM_STREAM + 0x90;
static const uintptr_t SWAT_SITE_TEX_LOAD_MSG_INSTR = SWAT_FN_TEXTURE_LOAD_FROM_STREAM + 0x9b;
static const uintptr_t SWAT_SITE_TEX_LOAD_MSG_VAL = SWAT_FN_TEXTURE_LOAD_FROM_STREAM + 0x9c;
static const uintptr_t SWAT_SITE_TEX_TGA_CMP_W = SWAT_FN_TEXTURE_LOAD_TGA + 0x31;
static const uintptr_t SWAT_SITE_TEX_TGA_LIMIT_W = SWAT_FN_TEXTURE_LOAD_TGA + 0x34;
static const uintptr_t SWAT_SITE_TEX_TGA_CMP_H = SWAT_FN_TEXTURE_LOAD_TGA + 0x42;
static const uintptr_t SWAT_SITE_TEX_TGA_LIMIT_H = SWAT_FN_TEXTURE_LOAD_TGA + 0x44;
// lightmap32 converter-loop sites inside TextureConvert (see gamefix.cpp PatchLightmap32)
static const uintptr_t SWAT_SITE_LM32_LOOP_ENTRY = SWAT_FN_TEXTURE_CONVERT + 0x3bf;  // mov ebp,edx (kept intact)
static const uintptr_t SWAT_SITE_LM32_PATCH1 = SWAT_FN_TEXTURE_CONVERT + 0x3c1;      // loop-top movzx (patched)
static const uintptr_t SWAT_SITE_LM32_RESUME = SWAT_FN_TEXTURE_CONVERT + 0x3c6;      // fallback resume point
static const uintptr_t SWAT_SITE_LM32_BACKEDGE = SWAT_FN_TEXTURE_CONVERT + 0x402;    // jne back to loop-top (comment ref)
static const uintptr_t SWAT_SITE_LM32_ROWEND = SWAT_FN_TEXTURE_CONVERT + 0x408;      // dwordloop row-end join
static const uintptr_t SWAT_SITE_LM32_LEA_NOTE = SWAT_FN_TEXTURE_CONVERT + 0x410;    // stride lea (NOT patched; comment ref)
static const uintptr_t SWAT_SITE_LM32_DST_LEA = SWAT_FN_TEXTURE_CONVERT + 0x33e;     // dst lea patched by cave2
static const uintptr_t SWAT_SITE_LM32_JOIN = SWAT_FN_TEXTURE_CONVERT + 0x346;        // cave2 join point
static const uintptr_t SWAT_SITE_LM32_ALT_LOOP = SWAT_FN_TEXTURE_CONVERT + 0x36f;    // alternate loop, engine+0x388 mode (comment ref)
// movie time-format call inside the movie player, and the error-reporter's ret byte
static const uintptr_t SWAT_SITE_MOVIE_TIMEFORMAT_PUSH = SWAT_FN_MOVIE_OPEN + 0x30f;
static const uintptr_t SWAT_SITE_MOVIE_TIMEFORMAT_CALL = SWAT_FN_MOVIE_OPEN + 0x310;
static const uintptr_t SWAT_SITE_DX_ERROR_RET = SWAT_FN_DX_ERROR_HANDLER + 0xdf;
// renderer sync-lock return address inside the frame routine
static const uintptr_t SWAT_SITE_FRAME_SYNCLOCK_RET = SWAT_FN_FRAME_ROUTINE + 0x77;
// HUD draw element call (mov edx,[ecx]; call [edx+0x60] inside the HUD loop)
static const uintptr_t SWAT_SITE_HUD_DRAW_CALL = 0x4999da;
// look-element code addresses referenced by hooks.cpp's cursor bypass (comment refs)
static const uintptr_t SWAT_SITE_LOOK_CHECK = 0x495870;       // look code that checks the 0x17 flag byte
static const uintptr_t SWAT_FN_VIEW_ELEMENT_LOOK = 0x496ff0; // view element: delta-from-centre + warp back
// look-element GetCursorPos call sites and their return addresses (hooks.cpp bypass)
static const uintptr_t SWAT_SITE_LOOK_CURSOR_CALL1 = 0x4958c6;
static const uintptr_t SWAT_SITE_LOOK_CURSOR_RET1 = 0x4958cc;
static const uintptr_t SWAT_SITE_LOOK_CURSOR_CALL2 = 0x497014;
static const uintptr_t SWAT_SITE_LOOK_CURSOR_RET2 = 0x49701a;
static const uintptr_t SWAT_SITE_LOOK_CURSOR_CALL3 = 0x49bc71;
static const uintptr_t SWAT_SITE_LOOK_CURSOR_RET3 = 0x49bc77;
static const uintptr_t SWAT_SITE_NET_FORWARD_CALLER = 0x540b74; // sole caller return addr of NetForward (modcheck stub)
static const uintptr_t SWAT_FN_NET_FORWARD_BODY = 0x541dc0;     // original NetForward body continuation
// Map-picker GetMaps return addresses (Enhanced PickerTable dispatch; the
// picker exposes its extra "Random" slot only to these callers).
static const uintptr_t SWAT_PICKRET_CUSTOM_BASE = 0x530000;     // Custom screen code region bound
static const uintptr_t SWAT_PICKRET_CUSTOM_1 = 0x530907;   // Custom arrows (first read)
static const uintptr_t SWAT_PICKRET_CUSTOM_2 = 0x530a1d;   // Custom title
static const uintptr_t SWAT_PICKRET_CUSTOM_3 = 0x530abf;   // Custom picture
static const uintptr_t SWAT_PICKRET_LAN_1 = 0x520755;
static const uintptr_t SWAT_PICKRET_LAN_2 = 0x520784;
static const uintptr_t SWAT_PICKRET_LAN_3 = 0x52088e;
static const uintptr_t SWAT_PICKRET_LAN_4 = 0x5208bd;
static const uintptr_t SWAT_PICKRET_CREATE_1 = 0x520c65;
static const uintptr_t SWAT_PICKRET_CREATE_2 = 0x520c98;   // create read (game-setup log site)
static const uintptr_t SWAT_PICKRET_CREATE_3 = 0x520e74;
static const uintptr_t SWAT_PICKRET_CREATE_4 = 0x520ea7;   // LAN create arrow read (lan draw site)
static const uintptr_t SWAT_PICKRET_LOBBY_1 = 0x523338;
static const uintptr_t SWAT_PICKRET_LOBBY_2 = 0x52336b;
static const uintptr_t SWAT_PICKRET_LOBBY_3 = 0x5234c0;
static const uintptr_t SWAT_PICKRET_LOBBY_4 = 0x5234f3;
static const uintptr_t SWAT_PICKRET_IMAGE_1 = 0x5237f4;
static const uintptr_t SWAT_PICKRET_IMAGE_2 = 0x523827;
static const uintptr_t SWAT_PICKRET_IMAGE_3 = 0x523a01;
static const uintptr_t SWAT_PICKRET_IMAGE_4 = 0x523a34;
static const uintptr_t SWAT_PICKRET_PREVIEW_1 = 0x523baa;
static const uintptr_t SWAT_PICKRET_PREVIEW_2 = 0x523bdd;
static const uintptr_t SWAT_PICKRET_PREVIEW_3 = 0x524290;
static const uintptr_t SWAT_PICKRET_PREVIEW_4 = 0x5242c1;  // Debrief Ops read (new-random draw site)
static const uintptr_t SWAT_PICKRET_ARROWS_1 = 0x52485e;
static const uintptr_t SWAT_PICKRET_ARROWS_2 = 0x52488d;   // lobby arrow read (lobby draw site)
static const uintptr_t SWAT_PICKRET_ARROWS_3 = 0x524e24;
static const uintptr_t SWAT_PICKRET_ARROWS_4 = 0x524e57;
static const uintptr_t SWAT_PICKRET_FILL_1 = 0x525515;     // GameSetupPrompt::Fill
static const uintptr_t SWAT_PICKRET_FILL_2 = 0x525544;
static const uintptr_t SWAT_PICKRET_INDEX_1 = 0x5232b9;    // initial Index lookup
static const uintptr_t SWAT_PICKRET_INDEX_2 = 0x524dba;    // change Index lookup
static const uintptr_t SWAT_PICKRET_INDEX_3 = 0x524f43;    // preview Index lookup
static const uintptr_t SWAT_PICKRET_SETMISSION_FIND = 0x43a50e; // SetMission description Find

// ---- SWAT3Enhanced symbols (phase 4 port; not yet used by our code) -------------
// From SWAT3Enhancedv1/source/game.json (decompile). Original mangled names kept
// in comments. Hooks are the 28 verified entries (plugin.cpp groups 0-8).
// ---- Enhanced hooks (28) ----
static const uintptr_t SWAT_FN_MODE_PANEL_RELEASE_SIDE = 0x507680;   // Enhanced hook, group 0: ?ReleaseSide@ModePanel@@QAEXH@Z
static const uintptr_t SWAT_FN_MODE_WORLD_REFRESH = 0x4defb0;   // Enhanced hook, group 0: ?Refresh@ModeWorld@@QAEXXZ
static const uintptr_t SWAT_FN_COVER_CHOICE_THINK = 0x4f45b0;   // Enhanced hook, group 0: ?Think@OfcCoverChoice@@QAEXM@Z
static const uintptr_t SWAT_FN_BULLET_TRACE_AND_FIRE = 0x61ac10;   // Enhanced hook, group 1: ?TraceAndFire@M71BulletProj@@QAEXXZ
// SWAT_FN_TEXTURE_CREATE = 0x565f30  (defined above; Enhanced hook group 2: ?Create@CTexture@@QAEXHHH@Z)
// SWAT_FN_TEXTURE_LOAD_FROM_STREAM = 0x5661f0  (defined above; Enhanced hook group 2: ?LoadFromStream@CTexture@@QAEHPAUCStream@@HH@Z)
// SWAT_FN_VIEW_UPDATE_VIEWPORT = 0x406450  (defined above; Enhanced hook group 3: ?UpdateViewport@ViewGame@@QAEXXZ)
static const uintptr_t SWAT_FN_WHEEL_GAME_WHEEL_UP = 0x405d00;   // Enhanced hook, group 4: ?WheelUp@WheelGame@@QAEXPAUtagPOINT@@@Z
static const uintptr_t SWAT_FN_WHEEL_GAME_WHEEL_DOWN = 0x405d70;   // Enhanced hook, group 4: ?WheelDown@WheelGame@@QAEXPAUtagPOINT@@@Z
static const uintptr_t SWAT_FN_WHEEL_SEND_INPUT = 0x42f2a0;   // Enhanced hook, group 4: ?WheelSendInput@@YAXPBUWheelVector@@HMMGEGG@Z
static const uintptr_t SWAT_FN_WHEEL_DOOR_OPEN = 0x5fd300;   // Enhanced hook, group 4: ?Open@WheelDoor@@QAEXH@Z
static const uintptr_t SWAT_FN_WHEEL_DOOR_CLOSE = 0x5fd5d0;   // Enhanced hook, group 4: ?Close@WheelDoor@@QAEXH@Z
static const uintptr_t SWAT_FN_WHEEL_DOOR_TICK = 0x5fcb90;   // Enhanced hook, group 4: ?Tick@WheelDoor@@QAEXM@Z
static const uintptr_t SWAT_FN_WHEEL_DOOR_CLIENT_TICK = 0x5fe150;   // Enhanced hook, group 4: ?ClientTick@WheelDoor@@QAEXM@Z
static const uintptr_t SWAT_FN_WHEEL_PEER_RECEIVE = 0x41f980;   // Enhanced hook, group 4: ?Receive@WheelPeer@@QAEXPAUWheelInput@@H@Z
static const uintptr_t SWAT_FN_RM_OPTIONS_SET_MAP = 0x452a20;   // Enhanced hook, group 5: ?SetMap@RMOptions@@QAEXPBD@Z
static const uintptr_t SWAT_FN_RM_APP_GET_MAPS = 0x407890;   // Enhanced hook, group 5: ?GetMaps@RMApp@@QAEPAURMTable@@XZ
static const uintptr_t SWAT_FN_RM_FIELD_APPLY = 0x53f710;   // Enhanced hook, group 5: ?Apply@RMField@@QAEXXZ
static const uintptr_t SWAT_FN_DIALOG_PLAYER_OPS_UPDATE = 0x6035c0;   // Enhanced hook, group 6: ?Update@M68DialogPlayerOps@@QAEXM@Z
static const uintptr_t SWAT_FN_DIALOG_PLAYER_OPS_ADD_CONVERSATION = 0x6037f0;   // Enhanced hook, group 6: ?AddConversation@M68DialogPlayerOps@@QAEMHEH@Z
static const uintptr_t SWAT_FN_MOD_SOURCES_ENABLED_COUNT = 0x4277b0;   // Enhanced hook, group 7: ?EnabledCount@EnhancedSources@@QAEHXZ
static const uintptr_t SWAT_FN_MOD_SOURCES_ENABLED_AT = 0x4277d0;   // Enhanced hook, group 7: ?EnabledAt@EnhancedSources@@QAEPAUEnhancedMod@@H@Z
static const uintptr_t SWAT_FN_MOD_SOURCES_FIND = 0x42ac60;   // Enhanced hook, group 7: ?Find@EnhancedSources@@QAEPAUEnhancedMod@@PBD@Z
static const uintptr_t SWAT_FN_MOD_SOURCES_WRITE_NAMES = 0x427810;   // Enhanced hook, group 7: ?WriteNames@EnhancedSources@@QAEXPAUEnhancedMessage@@@Z
static const uintptr_t SWAT_FN_NET_ROSTER_FORWARD = 0x548c40;   // Enhanced hook, group 7: ?Forward@EnhancedHost@@QAEXPAXHH@Z
static const uintptr_t SWAT_FN_JOIN_RESULT_APPLY_ONLINE = 0x554810;   // Enhanced hook, group 7: ?ApplyOnline@JoinResultPrompt@@QAEXPAUNetJoinReply@@@Z
static const uintptr_t SWAT_FN_JOIN_RESULT_APPLY_LAN = 0x546210;   // Enhanced hook, group 7: ?ApplyLan@JoinResultPrompt@@QAEXPAUNetJoinReply@@H@Z
static const uintptr_t SWAT_FN_FATAL_ERROR = 0x556e70;   // Enhanced hook, group 8: _FatalError_00556E70
// ---- Enhanced imports/helpers ----
static const uintptr_t SWAT_FN_WHEEL_CLIENT_SEND = 0x41c880;   // ?Send@WheelClient@@QAEXHPBXHHHH@Z
static const uintptr_t SWAT_FN_M71_VEC3_CTOR = 0x4201b0;   // ??0M71Vec3Ctor@@QAE@MMM@Z
static const uintptr_t SWAT_FN_M71_VEC3_CTOR_LENGTH = 0x420b90;   // ?Length@M71Vec3Ctor@@QAEMXZ
static const uintptr_t SWAT_FN_M68_DIALOG_LINE_GET_DURATION = 0x426c10;   // ?GetDuration@M68DialogLine@@QAEMXZ
static const uintptr_t SWAT_FN_GET_LOC_0042_D830 = 0x42d830;   // _GetLoc_0042D830
static const uintptr_t SWAT_FN_RM_FIND_MAP = 0x42d950;   // _RMFindMap
static const uintptr_t SWAT_FN_M68_GET_CONV = 0x42db60;   // _M68_GetConv
static const uintptr_t SWAT_FN_M71_FN_42_E1_A0 = 0x42e1a0;   // _M71_Fn_42E1A0
static const uintptr_t SWAT_FN_M71_IS_PAINTBALL = 0x42e270;   // _M71_IsPaintball
static const uintptr_t SWAT_FN_M71_IS_NET_CLIENT = 0x42e290;   // _M71_IsNetClient
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_CAMPAIGN = SWAT_FN_M71_IS_NET_CLIENT;   // alias of SWAT_FN_M71_IS_NET_CLIENT (Enhanced: _OfcCoverChoiceCampaign)
static const uintptr_t SWAT_FN_MODE_SELECTABLE = 0x42e340;   // _ModeSelectable
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_MULTIPLAYER = SWAT_FN_MODE_SELECTABLE;   // alias of SWAT_FN_MODE_SELECTABLE (Enhanced: _OfcCoverChoiceMultiplayer)
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_RANDOM = 0x42e5a0;   // _OfcCoverChoiceRandom
static const uintptr_t SWAT_FN_M71_NOTIFY_BULLET_FX = 0x42f1e0;   // _M71_NotifyBulletFX
static const uintptr_t SWAT_FN_M71_NOTIFY_CHAR_HIT = 0x42f6e0;   // _M71_NotifyCharHit
static const uintptr_t SWAT_FN_M71_NOTIFY_WORLD_HIT = 0x42f710;   // _M71_NotifyWorldHit
static const uintptr_t SWAT_FN_WHEEL_ITERATOR_NEXT = 0x4307e0;   // ?Next@WheelIterator@@QAEPAUWheelActor@@PBD@Z
static const uintptr_t SWAT_FN_M68_FIND_ACTOR_BY_ID = 0x431060;   // _M68_FindActorById
static const uintptr_t SWAT_FN_M71_HIT_ENTITY_IS_KIND_OF = SWAT_FN_IS_KIND_OF;   // alias of SWAT_FN_IS_KIND_OF (Enhanced: ?IsKindOf@M71HitEntity@@QAEHPAX@Z)
static const uintptr_t SWAT_FN_JOIN_PLAYER_SET_LOCAL = 0x435540;   // ?SetLocal@JoinPlayer@@QAEXH@Z
static const uintptr_t SWAT_FN_JOIN_ROSTER_READ_MISSION = 0x436fc0;   // ?ReadMission@JoinRoster@@QAEXPAXHH@Z
static const uintptr_t SWAT_FN_JOIN_ROSTER_APPLY_MOD_LIST = 0x437510;   // ?ApplyModList@JoinRoster@@QAEXHPAXHH@Z
static const uintptr_t SWAT_FN_JOIN_ROSTER_ACTIVATE_SERVER_MODS = 0x437720;   // ?ActivateServerMods@JoinRoster@@QAEXXZ
static const uintptr_t SWAT_FN_JOIN_ROSTER_FIND = 0x439340;   // ?Find@JoinRoster@@QAEPAUJoinPlayer@@H@Z
static const uintptr_t SWAT_FN_RM_OPTIONS_SELECT = 0x452a50;   // ?Select@RMOptions@@QAEXH@Z
static const uintptr_t SWAT_FN_RM_CREATE = 0x459a30;   // _RMCreate
static const uintptr_t SWAT_FN_RM_TEXT_ASSIGN = SWAT_FN_TEXT_SET;   // alias of SWAT_FN_TEXT_SET (Enhanced: ?Assign@RMText@@QAEXPBD@Z)
static const uintptr_t SWAT_FN_RESOLVE_NET_HOST = 0x462350;   // ?ResolveNetHost@@YAHPBDPAI1@Z
static const uintptr_t SWAT_FN_GET_LOCAL_NET_HOST_NAME = 0x4623b0;   // ?GetLocalNetHostName@@YAHPADH@Z
static const uintptr_t SWAT_FN_M71_TRACE_RAY_EX = 0x46f710;   // _M71_TraceRayEx
static const uintptr_t SWAT_FN_WHEEL_SERVER_TRACE = SWAT_FN_M71_TRACE_RAY_EX;   // alias of SWAT_FN_M71_TRACE_RAY_EX (Enhanced: _WheelServerTrace)
static const uintptr_t SWAT_FN_WHEEL_NET_FIELD_DIRTY = 0x471250;   // ?Dirty@WheelNetField@@QAEXXZ
static const uintptr_t SWAT_FN_MODE_SLOT_UNLINK = SWAT_FN_WHEEL_NET_FIELD_DIRTY;   // alias of SWAT_FN_WHEEL_NET_FIELD_DIRTY (Enhanced: ?Unlink@ModeSlot@@QAEXXZ)
static const uintptr_t SWAT_FN_WHEEL_ITERATOR_INIT = 0x472530;   // ?Init@WheelIterator@@QAEXHH@Z
static const uintptr_t SWAT_FN_WHEEL_HANDLE_FROM_ENTITY = 0x472640;   // ?FromEntity@WheelHandle@@QAEXPAX@Z
static const uintptr_t SWAT_FN_WHEEL_HANDLE_RESOLVE_SERVER = 0x4727b0;   // ?ResolveServer@WheelHandle@@QAEPAXXZ
static const uintptr_t SWAT_FN_WHEEL_SOUND_STOP = 0x476fb0;   // ?Stop@WheelSound@@QAEXXZ
static const uintptr_t SWAT_FN_MODE_LEADER_CAN_HEAR = 0x4bb500;   // ?CanHear@ModeLeader@@QAE_NXZ
static const uintptr_t SWAT_FN_WHEEL_VECTOR_ROTATE_PITCH = 0x4c5f20;   // ?RotatePitch@WheelVector@@QAEXM@Z
static const uintptr_t SWAT_FN_WHEEL_VECTOR_ROTATE_YAW = 0x4c5f60;   // ?RotateYaw@WheelVector@@QAEXM@Z
static const uintptr_t SWAT_FN_MODE_LEADER_LIVE_TEAM1 = 0x4dd3e0;   // ?LiveTeam1@ModeLeader@@QAE_NXZ
static const uintptr_t SWAT_FN_MODE_LEADER_ALLOWED = 0x4df200;   // ?Allowed@ModeLeader@@QAEHXZ
static const uintptr_t SWAT_FN_MODE_WORLD_PICK = 0x4df290;   // ?Pick@ModeWorld@@QAE_NHH@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_WORLD_HAS_TARGET = 0x4e4be0;   // ?HasTarget@OfcCoverChoiceWorld@@QAE_NHHH@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_WORLD_TARGET = 0x4e4c10;   // ?Target@OfcCoverChoiceWorld@@QAEPAUOfcCoverChoiceTarget@@HH@Z
static const uintptr_t SWAT_FN_MODE_WORLD_POS = 0x4e5a20;   // ?ModeWorldPos@@YAPAUModeLeader@@H@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_TIMER_SET = 0x4e9480;   // ?Set@OfcCoverChoiceTimer@@QAEXM@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_CLEAR_COVER = 0x4f4a60;   // ?ClearCover@OfcCoverChoice@@QAEXXZ
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_HOLD_ROOM = 0x4f4b30;   // ?HoldRoom@OfcCoverChoice@@QAEHXZ
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_TAKE_ROOM = 0x4f4cd0;   // ?TakeRoom@OfcCoverChoice@@QAEHXZ
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_FIND_COVER = 0x4f4e20;   // ?FindCover@OfcCoverChoice@@QAEHXZ
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_ACT1 = 0x4f51d0;   // ?Act1@OfcCoverChoice@@QAEXC@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_ACT2 = 0x4f54d0;   // ?Act2@OfcCoverChoice@@QAEXC@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_ACT3 = 0x4f5810;   // ?Act3@OfcCoverChoice@@QAEXC@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_ACT4 = 0x4f5a60;   // ?Act4@OfcCoverChoice@@QAEXC@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_ACT5 = 0x4f7900;   // ?Act5@OfcCoverChoice@@QAEXC@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_ACT6 = 0x4f7df0;   // ?Act6@OfcCoverChoice@@QAEXC@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_IDLE = 0x4f8ff0;   // ?Idle@OfcCoverChoice@@QAEXM@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_MANAGER_SET_FLAG = 0x506d40;   // ?SetFlag@OfcCoverChoiceManager@@QAEXHH@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_MANAGER_SCARED = SWAT_FN_MODE_PANEL_RELEASE_SIDE;   // alias of SWAT_FN_MODE_PANEL_RELEASE_SIDE (Enhanced: ?Scared@OfcCoverChoiceManager@@QAEXH@Z)
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_ELEMENT_HAS_ORDER = 0x512e40;   // ?HasOrder@OfcCoverChoiceElement@@QAE_NH@Z
static const uintptr_t SWAT_FN_RM_RESOLVE = 0x5280a0;   // _RMResolve
static const uintptr_t SWAT_FN_JOIN_RESULT_PROMPT_COMPLETE = 0x54d9c0;   // ?Complete@JoinResultPrompt@@QAEXPBXH@Z
static const uintptr_t SWAT_FN_JOIN_RESULT_PROMPT_FAIL = 0x54daf0;   // ?Fail@JoinResultPrompt@@QAEXPBD@Z
static const uintptr_t SWAT_FN_EM_ALLOC = 0x555a50;   // _EMAlloc
static const uintptr_t SWAT_FN_M68_ALLOC = SWAT_FN_EM_ALLOC;   // alias of SWAT_FN_EM_ALLOC (Enhanced: _M68_Alloc)
static const uintptr_t SWAT_FN_EM_FREE = 0x555aa0;   // _EMFree
static const uintptr_t SWAT_FN_M68_FREE = SWAT_FN_EM_FREE;   // alias of SWAT_FN_EM_FREE (Enhanced: _M68_Free)
static const uintptr_t SWAT_FN_M68_CONV_PTR_ARRAY_OPS_ADD = 0x555d10;   // ?Add@M68ConvPtrArrayOps@@QAEXPAUM68ConvState@@@Z
static const uintptr_t SWAT_FN_M68_CONV_PTR_ARRAY_OPS_REMOVE = 0x555f30;   // ?Remove@M68ConvPtrArrayOps@@QAEXPAUM68ConvState@@@Z
static const uintptr_t SWAT_FN_JOIN_LOG = SWAT_FN_FATAL_ERROR;   // alias of SWAT_FN_FATAL_ERROR (Enhanced: _JoinLog)
static const uintptr_t SWAT_FN_EM_COPY = 0x559200;   // _EMCopy
static const uintptr_t SWAT_FN_VIEW_ENGINE_SET_VIEWPORT = SWAT_FN_SET_VIEWPORT;   // alias of SWAT_FN_SET_VIEWPORT (Enhanced: ?SetViewport@ViewEngine@@QAEXPBUtagRECT@@MMM@Z)
static const uintptr_t SWAT_FN_RM_APP_LOAD_IMAGE_RESOURCE = 0x55f110;   // ?LoadImageResource@RMApp@@QAEIPBDH@Z
static const uintptr_t SWAT_FN_RM_APP_IMAGE_NAME = 0x55f620;   // ?ImageName@RMApp@@QAEXIPADH@Z
static const uintptr_t SWAT_FN_IS_POWER_OF_TWO = 0x563c90;   // ?IsPowerOfTwo@@YAHH@Z
static const uintptr_t SWAT_FN_C_TEXTURE_MAKE_SQUARE = 0x566370;   // ?MakeSquare@CTexture@@QAEXH@Z
static const uintptr_t SWAT_FN_C_TEXTURE_BUILD_MIPMAPS = 0x566480;   // ?BuildMipmaps@CTexture@@QAEXXZ
static const uintptr_t SWAT_FN_CREATE_TEX_BITMAP = 0x5669b0;   // ?CreateTexBitmap@@YAPAUCBitmap@@H@Z
static const uintptr_t SWAT_FN_C_TEXTURE_MARK_LOADED = 0x56b630;   // ?MarkLoaded@CTexture@@QAEXXZ
static const uintptr_t SWAT_FN_WHEEL_ACTOR_INPUT = 0x5e8ac0;   // ?Input@WheelActor@@QAEXUWheelVector@@HMMEEGG@Z
static const uintptr_t SWAT_FN_WHEEL_ACTOR_GET_EYE = 0x5e9de0;   // ?GetEye@WheelActor@@QAEXPAUWheelVector@@@Z
static const uintptr_t SWAT_FN_WHEEL_DOOR_PHYSICS = 0x5ee5f0;   // ?Physics@WheelDoor@@QAEXM@Z
static const uintptr_t SWAT_FN_WHEEL_DOOR_SET_ANGLE = 0x5fcaf0;   // ?SetAngle@WheelDoor@@QAEXM@Z
static const uintptr_t SWAT_FN_WHEEL_DOOR_SET_STATE = 0x5fdd70;   // ?SetState@WheelDoor@@QAEXH@Z
static const uintptr_t SWAT_FN_M68_VOICE_QUEUE_UPDATE = 0x6027a0;   // ?Update@M68VoiceQueue@@QAEXXZ
static const uintptr_t SWAT_FN_M68_VOICE_QUEUE_QUEUE_LINE = 0x602b00;   // ?QueueLine@M68VoiceQueue@@QAEMPAUM68DialogLine@@E@Z
static const uintptr_t SWAT_FN_M68_CONV_STATE_UPDATE_SPEAKER = 0x602c60;   // ?UpdateSpeaker@M68ConvState@@QAEXXZ
static const uintptr_t SWAT_FN_M68_DIALOG_ACTOR_VOICE_GET_VOICE_QUEUE = 0x61ab70;   // ?GetVoiceQueue@M68DialogActorVoice@@QAEPAUM68VoiceQueue@@XZ
static const uintptr_t SWAT_FN_M71_BULLET_PROJ_PENETRATE = 0x61b170;   // ?Penetrate@M71BulletProj@@QAEXPAUM71RayHit@@@Z
static const uintptr_t SWAT_FN_VSPRINTF_0062_BB60 = 0x62bb60;   // _vsprintf_0062BB60
static const uintptr_t SWAT_G_OFC_COVER_CHOICE_INTERVAL = 0x661258;   // ?g_ofcCoverChoiceInterval@@3NB
static const uintptr_t SWAT_G_OFC_COVER_CHOICE_DELAY = 0x661260;   // ?g_ofcCoverChoiceDelay@@3NB
static const uintptr_t SWAT_G_M71_CHAR_CLASS = 0x697a30;   // _g_m71CharClass
static const uintptr_t SWAT_G_M71_KID_CLASS = 0x699614;   // _g_m71KidClass
static const uintptr_t SWAT_G_OFC_COVER_TUNE_C = 0x69ff00;   // ?g_ofcCoverTuneC@@3QBDB
static const uintptr_t SWAT_G_OFC_COVER_TUNE_B = 0x69ff08;   // ?g_ofcCoverTuneB@@3QBDB
static const uintptr_t SWAT_G_OFC_COVER_TUNE_A = 0x69ff18;   // ?g_ofcCoverTuneA@@3QBDB
static const uintptr_t SWAT_G_MODE_DELAY = 0x6a76c0;   // ?g_modeDelay@@3MA
static const uintptr_t SWAT_G_JOIN_LOG = SWAT_G_PENGINE;   // alias of SWAT_G_PENGINE (Enhanced: ?g_joinLog@@3PAHA)
static const uintptr_t SWAT_G_LIMIT_APP = SWAT_G_PENGINE;   // alias of SWAT_G_PENGINE (Enhanced: ?g_limitApp@@3PAUTexApp@@A)
static const uintptr_t SWAT_G_PATCH_ENGINE_HEAD = SWAT_G_PENGINE;   // alias of SWAT_G_PENGINE (Enhanced: ?g_patchEngineHead@@3PAUPatchEngineHead@@A)
static const uintptr_t SWAT_G_VIEW_APP = SWAT_G_PENGINE;   // alias of SWAT_G_PENGINE (Enhanced: ?g_viewApp@@3PAUViewApp@@A)
static const uintptr_t SWAT_G_GAME_TIME_6_B044_C = 0x6b044c;   // _g_gameTime_6B044C
static const uintptr_t SWAT_G_M71_GAME_TIME = SWAT_G_GAME_TIME_6_B044_C;   // alias of SWAT_G_GAME_TIME_6_B044_C (Enhanced: _g_m71GameTime)
static const uintptr_t SWAT_G_JOIN_APP = SWAT_G_ENGINE;   // alias of SWAT_G_ENGINE (Enhanced: ?g_joinApp@@3PAUJoinApp@@A)
static const uintptr_t SWAT_G_OFC_COVER_CHOICE_GAME = SWAT_G_ENGINE;   // alias of SWAT_G_ENGINE (Enhanced: ?g_ofcCoverChoiceGame@@3PAUOfcCoverChoiceGame@@A)
static const uintptr_t SWAT_G_RM_APP = SWAT_G_ENGINE;   // alias of SWAT_G_ENGINE (Enhanced: ?g_rmApp@@3PAURMApp@@A)
static const uintptr_t SWAT_G_WHEEL_GAME = SWAT_G_ENGINE;   // alias of SWAT_G_ENGINE (Enhanced: ?g_wheelGame@@3PAUWheelGame@@A)
static const uintptr_t SWAT_G_OFC_COVER_CHOICE_WORLD = 0x6c9888;   // ?g_ofcCoverChoiceWorld@@3PAUOfcCoverChoiceWorld@@A
static const uintptr_t SWAT_G_OFC_COVER_CHOICE_CELLS = 0x6c988c;   // ?g_ofcCoverChoiceCells@@3PAUOfcCoverChoiceCells@@A
