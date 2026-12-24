#pragma once
// SWAT 3 address registry - vtable bases.
// Part of the registry included by shared/swat_symbols.h; add new
// findings to the family file they belong to (never inline an address).
#include <stdint.h>

static const uintptr_t SWAT_VT_DATATABLE = 0x65d394;  // datatable/collection vtable (slot 0x4c = SWAT_FN_ANIMATION_SECTION_LOAD)
static const uintptr_t SWAT_VT_VEC8_BASE = 0x65d3a4;  // VEC8 base vtable (derived = base+0x10)
static const uintptr_t SWAT_VT_VEC8 = 0x65d3b4;  // vector-of-8-byte-elements class vtable
static const uintptr_t SWAT_VT_ENGINE = 0x65d444;  // engine/app object vtable (ctor 0x403dd0)
static const uintptr_t SWAT_VT_ENGINE_PRIMARY = 0x65d468;  // engine primary vtable (slot 0x4c = SWAT_FN_ENGINE_FRAME_UPDATE)
static const uintptr_t SWAT_VT_GROWBUF = 0x65d4ec;  // growable-buffer class vtable (ctor 0x409a90)
static const uintptr_t SWAT_VT_406E10_BASE = 0x65d51c;  // base vtable set by ctor 0x406e10
static const uintptr_t SWAT_VT_WORLD_OBJECT = 0x65e140;  // world/network object vtable (slot 0x4c = SWAT_FN_WORLD_BLOB_ATTACH)
static const uintptr_t SWAT_VT_CONSOLE_OBJECT = 0x65e3d0;  // hub subscriber: console object (installed by CONSOLE_CTOR; always present)
static const uintptr_t SWAT_VT_CONSOLE = 0x65e410;  // console object vtable (slot 0x4c = PROCESS_HUGE_425AC0)
static const uintptr_t SWAT_VT_BIGLIST = 0x65e454;  // nested multi-list class vtable (ctor chain; movie/loading teardown)
static const uintptr_t SWAT_VT_SUBSYS_D_OBJECT = 0x65eb24;  // hub subscriber: subsystem-D object (installed by SUBSYS_D_CTOR; intermittent)
static const uintptr_t SWAT_VT_406E10_FINAL = 0x65ecdc;  // final vtable installed by 0x44ebc0 in that ctor chain
static const uintptr_t SWAT_VT_SERVER = 0x65ee1c;  // hub subscriber: server object (slot 0x4C = SERVER_FRAME+0x260)
static const uintptr_t SWAT_VT_BLOB_MID = 0x65eecc;  // intermediate vptr set first by blob ctor 0x462110
static const uintptr_t SWAT_VT_TEXT_OBJECT = 0x65f4e0;  // hub subscriber: text object (installed by TEXT_OBJ_CTOR; always present)
static const uintptr_t SWAT_VT_TEXT_ENTRY = 0x65fa38;  // text/timed-entry vtable (slot 0x4c = SWAT_FN_BIG_47CD30)
static const uintptr_t SWAT_VT_ACTOR_HUD = 0x65fd10;  // actor/HUD vtable (slot 0x4c = SWAT_FN_ACTOR_STATE_RENDER)
static const uintptr_t SWAT_VT_MENU_ELEMENT = 0x65ff9c;  // game's own command-menu HUD element
static const uintptr_t SWAT_VT_INPUT_UI = 0x65ffbc;  // input/UI vtable (slot 0x4c = SWAT_FN_KEY_SWITCH)
static const uintptr_t SWAT_VT_UI_OBJECT_660D60 = 0x660d60;  // hub subscriber: CTOR_660D60 class (used in BIG_497390; mission phase)
static const uintptr_t SWAT_VT_CONTROL_MENU = 0x6614c4;  // hub subscriber: control menu object (slot 0x4C = CONTROL_MENU_TICK_4B50D0)
static const uintptr_t SWAT_VT_RM_FIELD_IMAGE = 0x663aec;  // briefing image field vtable (RMField::Apply)
static const uintptr_t SWAT_VT_EPROMPT = 0x663b04;  // prompt element (name at +0x68)
static const uintptr_t SWAT_VT_MENU_BUTTON = 0x6612ec;  // built-in menu button (main menu items, mission pause/"Are you sure?"; rect x/y/w/h at +0x28, name +0x8c, sound +0xa0)
static const uintptr_t SWAT_VT_PROMPT_BUTTON = 0x663b9c;  // promptctrl button widget
static const uintptr_t SWAT_VT_SEMAPHORE = 0x6639a0;  // promptctrl semaphore (small arrow-style) button
static const uintptr_t SWAT_VT_DROP_ITEM = 0x664024;  // opened drop-down list item
static const uintptr_t SWAT_VT_TEXT_WIDGET = 0x663ce0;  // promptctrl text widget
static const uintptr_t SWAT_VT_SPRITE_WIDGET = 0x663a44;  // promptctrl sprite widget (name at +0x8c)
static const uintptr_t SWAT_VT_PULLDOWN_WIDGET = 0x663f7c;  // promptctrl pulldown; list state +0x100/+0x110, head rect +0x60
static const uintptr_t SWAT_VT_RM_FIELD_TEXT = 0x663d88;  // briefing text field vtable
static const uintptr_t SWAT_VT_KEYMAP_PROMPT = 0x664420;  // Keyboard Mapping capture prompt
static const uintptr_t SWAT_VT_54C_OBJECT = 0x664a40;  // hub subscriber: 0x54C-cluster object (ctor CTOR_65D6CC_54BFA0, anchor 0x664AA8; always present)
static const uintptr_t SWAT_VT_TEXTURE_SURFACE = 0x665868;  // texture/surface manager vtable (ensure-prologue family owner; dtor 0x565e00)
static const uintptr_t SWAT_VT_FLASHLIGHT_LIGHT = 0x6659fc;  // player flashlight light object (152 bytes)
static const uintptr_t SWAT_VT_RENDERER_HW = 0x665b40;  // hardware renderer vtable (16 slots read)
static const uintptr_t SWAT_VT_RENDERER_BASE = 0x665b5c;  // shared base vtable set during renderer destruction
static const uintptr_t SWAT_VT_RENDERER_SW = 0x665b78;  // software renderer vtable (7 slots)
static const uintptr_t SWAT_VT_WON_BACKEND_LIST = 0x666608;  // list backend vtable (param3=0, 0x48 bytes)
static const uintptr_t SWAT_VT_WON_CLIENT = 0x666638;  // WON.net client object vtable (engine+0x800)
static const uintptr_t SWAT_VT_WON_CLIENT_SUB = 0x666648;  // embedded secondary vptr at client+0xc0
static const uintptr_t SWAT_VT_WHEEL_DOOR = 0x668914;  // regular door vtable (incremental doors check)
static const uintptr_t SWAT_VT_STREAM_RESOURCE_BASE = 0x65e924;  // stream-resource base (name +4, state +0x26, refcount +0x28, filemgr +0x2c; dtors restore this vptr)
static const uintptr_t SWAT_VT_SOUNDRES = 0x665be4;  // sound resource (kind "soundres"): +0 dtor 57c760, +4 header load 57c800, +8 close 568250, +0xc is-open 447140, +0x18 kind 57d410, +0x1c query 57d200
static const uintptr_t SWAT_VT_MOVIE_RESOURCE = 0x665bc4;  // movie resource sibling (kind "movie" 57c720, DirectShow open 57bde0)
static const uintptr_t SWAT_VT_CMP_DECODE_STREAM = 0x665c08;  // CMP decoding stream wrapper (0x50 bytes; slot +0x14 = decode-read 59a5a0, attach via 59a570)
static const uintptr_t SWAT_VT_MEMORY_STREAM = 0x65d7d8;  // 0x20-byte stream adapter over raw/memory data (WAV path and decoded buffers)
static const uintptr_t SWAT_VT_SKELETON_RESOURCE = 0x665a80;  // skeleton holder (0xa0 bytes, SWAT_FN_SKELETON_RESOURCE_CTOR): bones array +0x50 (0x94 stride), bone count +0x54, skeletons +0x94 (0x82 stride)
