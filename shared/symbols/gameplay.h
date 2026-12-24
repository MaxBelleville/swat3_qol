#pragma once
// SWAT 3 address registry - actors, characters, weapons, animation, physics and hit handling.
// Part of the registry included by shared/swat_symbols.h; add new
// findings to the family file they belong to (never inline an address).
#include <stdint.h>

static const uintptr_t SWAT_FN_AMMOVSBODY_TOKEN_PARSE = 0x401120;  // "(pct, pct, LTL|small|large)" -> {f, enum, f}
static const uintptr_t SWAT_FN_AMMOVSMATERIALS_TOKEN_PARSE = 0x401260;  // "(pct, mat, mat)" -> {f, text, text}
static const uintptr_t SWAT_FN_AMMO_DEFS_LOAD = 0x4015a0;  // AmmoDefs section loader
static const uintptr_t SWAT_FN_AMMO_VS_BODY_PARSE = 0x4018b0;  // AmmoVsBody section parser (33 values)
static const uintptr_t SWAT_FN_AMMO_VS_MATERIALS_PARSE = 0x401a60;  // AmmoVsMaterials section parser (12 values)
static const uintptr_t SWAT_FN_AMMODEFS_CLEANUP = 0x401c30;  // destroy 33-entry array + strings
static const uintptr_t SWAT_FN_AMMODEFS_LINE_PARSE = 0x401ca0;  // 9-token AmmoDefs line parser
static const uintptr_t SWAT_FN_ANIMATION_SECTION_LOAD = 0x402610;  // [Animation] section loader (fatal if missing)
static const uintptr_t SWAT_FN_ANIMATION_ENTRY_CTOR = 0x4029c0;  // animation entry ctor (sub-vptr 0x65d3fc)
static const uintptr_t SWAT_FN_ANIMATION_ENTRY_DTOR = 0x402a40;  // animation entry dtor (member releases)
static const uintptr_t SWAT_FN_ANIMATION_LINE_PARSE = 0x402b00;  // sscanf line parse (region/type enums)
static const uintptr_t SWAT_FN_ARMOR_FIND_OR_LOAD = 0x40a280;  // armor table find-or-load from armor.dat
static const uintptr_t SWAT_FN_WEAPON_LINE_PARSE = 0x412480;  // bounded sscanf line parse (tentative)
static const uintptr_t SWAT_FN_ACTOR_PREDICATE = 0x41dd10;  // actor filter (kind gate + per-type tests)
static const uintptr_t SWAT_FN_ACTOR_FIND_BY_NAME_ID = 0x41df20;  // find actor by type-name + id field
static const uintptr_t SWAT_FN_ACTOR_FIND_BY_KIND = 0x41df90;  // find actor by kind byte (+0xaf4)
static const uintptr_t SWAT_FN_ACTOR_MOVE_STEP = 0x41e240;  // actor movement/steering step
static const uintptr_t SWAT_FN_ACTOR_INTEGRATE = 0x41e500;  // actor integrate (type switch)
static const uintptr_t SWAT_FN_ACTOR_CTOR = 0x41ea10;  // actor/world entry ctor (vptr 0x65e2a0)
static const uintptr_t SWAT_FN_ACTOR_DTOR = 0x41eb90;  // actor/world entry dtor
static const uintptr_t SWAT_FN_ACTOR_SWEEP = 0x41fb60;  // per-actor delta sweep -> collision resolve
static const uintptr_t SWAT_FN_COLLISION_RESOLVE = 0x41fcc0;  // collision detection/resolution (recursive)
static const uintptr_t SWAT_FN_SEGMENT_CACHE_FIND = 0x4200f0;  // segment cache lookup (second table view)
static const uintptr_t SWAT_FN_ACTOR_PHYSICS_STEP = 0x420590;  // actor physics step (trace/normalize/scale)
static const uintptr_t SWAT_FN_ACTOR_MOVE_STEP2 = 0x420c50;  // actor move variant (2304 teleport check)
static const uintptr_t SWAT_FN_ITEMS_SECTION_PARSE = 0x42a8b0;  // Items section parser
static const uintptr_t SWAT_FN_SKIN_FWD_461240 = 0x42d530;  // skin table facade -> 0x461240
static const uintptr_t SWAT_FN_SKIN_FWD_443CA0 = 0x42d550;  // skin table facade -> 0x443ca0
static const uintptr_t SWAT_FN_CHAR_FWD_443BE0 = 0x42d570;  // char table facade -> 0x443be0
static const uintptr_t SWAT_FN_EFFECT_FWD_FIND = 0x42d7f0;  // effect table -> BST_FIND_OR_DEFAULT
static const uintptr_t SWAT_FN_EFFECT_FWD_INDEXED = 0x42d810;  // effect table -> INDEXED_GETTER2
static const uintptr_t SWAT_FN_ARMOR_FACADE = 0x42dac0;  // armor table + FIND_OR_LOAD facade
static const uintptr_t SWAT_FN_GUN_FWD_443BE0 = 0x42daf0;  // gun table facade -> 0x443be0
static const uintptr_t SWAT_FN_GUN_FWD_443CA0 = 0x42db10;  // gun table facade -> 0x443ca0
static const uintptr_t SWAT_FN_SEGMENT_HELPER = 0x42f390;  // segment/intersect helper (tentative)
static const uintptr_t SWAT_FN_ACTOR_COLOR_NAME = 0x42fc10;  // color name by actor state
static const uintptr_t SWAT_FN_ACTOR_TOUCH = 0x430130;  // get obj + texture + conditional apply
static const uintptr_t SWAT_FN_PHYSICS_APPLY_WRAP = 0x4302a0;  // velocity-gated physics apply wrapper
static const uintptr_t SWAT_FN_PHYSICS_APPLY = 0x430320;  // velocity/timeout setters apply
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_A = 0x430790;  // iterator find (434780 gate)
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_B = 0x430830;  // iterator find (4347c0 gate)
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_C = 0x430880;  // iterator find (434750 name)
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_D = 0x4308e0;  // iterator find variant D
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_E = 0x430940;  // iterator find (dual predicate)
static const uintptr_t SWAT_FN_ACTOR_ITER_FIND_F = 0x4309b0;  // iterator find variant F
static const uintptr_t SWAT_FN_ACTOR_ITER_TEST = 0x430a40;  // iterator + vtbl+0xa0 test
static const uintptr_t SWAT_FN_ACTOR_FIND_BY_ID_A = 0x430fa0;  // find by 434780 id (4728d0 iter)
static const uintptr_t SWAT_FN_ACTOR_FIND_BY_ID_B = 0x430fe0;  // find by 434780 id (472920 iter)
static const uintptr_t SWAT_FN_ACTOR_FIND_BY_CLASS = 0x431020;  // find by 4347c0 class (472920 iter)
static const uintptr_t SWAT_FN_GUN_SELECT_A = 0x436070;  // gun A select + clamp-apply
static const uintptr_t SWAT_FN_GUN_CLAMP_A1 = 0x436100;  // gun A clamp setter 1 (type-pair fields)
static const uintptr_t SWAT_FN_GUN_CLAMP_A2 = 0x4361b0;  // gun A clamp setter 2
static const uintptr_t SWAT_FN_GUN_SELECT_B = 0x436260;  // gun B select + clamp-apply
static const uintptr_t SWAT_FN_GUN_CLAMP_B1 = 0x4362f0;  // gun B clamp setter 1
static const uintptr_t SWAT_FN_GUN_CLAMP_B2 = 0x4363a0;  // gun B clamp setter 2
static const uintptr_t SWAT_FN_GUN_APPLY_ENTRY = 0x4365b0;  // apply gun stats to entry by MPModel index
static const uintptr_t SWAT_FN_GUN_VALIDITY = 0x43b450;  // gun index validity (2 - field!=0)
static const uintptr_t SWAT_FN_AMMO_FORMAT_PARSE = 0x444e70;  // ammo format parser ("()" -> {-1,0,0})
static const uintptr_t SWAT_FN_GUN_NAME_BY_INDEX = 0x444fe0;  // gun name by index ("<unknown>" fallback)
static const uintptr_t SWAT_FN_GUN_BST_FIND_OR_ERROR = 0x445020;  // gun BST find-or-error (idx out)
static const uintptr_t SWAT_FN_GUN_VALIDITY2 = 0x4450e0;  // gun entry validity (field+0xc==0)
static const uintptr_t SWAT_FN_MEDAL_FORMAT_PARSE = 0x447ff0;  // medal format parser
static const uintptr_t SWAT_FN_ACTOR_ACTIVATE = 0x44a580;  // actor activate + random packet
static const uintptr_t SWAT_FN_OBJECTIVE_CHECK = 0x44d4d0;  // ARREST_NEUTRALIZE objective validation
static const uintptr_t SWAT_FN_ACTOR_COUNT_KIND3 = 0x44d7a0;  // count actors kind==3 w/ flags
static const uintptr_t SWAT_FN_SPAWN_BUILD_A = 0x45b2e0;  // spawn builder A (entries push)
static const uintptr_t SWAT_FN_SPAWN_BUILD_B = 0x45b540;  // spawn builder B
static const uintptr_t SWAT_FN_SPAWN_TABLE_BUILD = 0x45bb50;  // spawn table build (big)
static const uintptr_t SWAT_FN_ACTOR_DESC_CTOR = 0x45be10;  // actor descriptor ctor (0x12c)
static const uintptr_t SWAT_FN_ACTOR_SPAWN_BIG = 0x45c9e0;  // actor spawn big function
static const uintptr_t SWAT_FN_PLAYER_TIMER_LOOP = 0x45fae0;  // per-player timer loop
static const uintptr_t SWAT_FN_PLAYER_FWD_41F2F0 = 0x4607e0;  // player -> 0x41f2f0 forward
static const uintptr_t SWAT_FN_PLAYER_FWD_41F350 = 0x460840;  // player -> 0x41f350 forward
static const uintptr_t SWAT_FN_CRITTER_CREATE = 0x4608f0;  // critter create from classname
static const uintptr_t SWAT_FN_CRITTER_FIND_SURFACE = 0x460b20;  // surface -> actor via 0x55e890
static const uintptr_t SWAT_FN_CRITTER_FIND_ID = 0x460b70;  // critter find by id
static const uintptr_t SWAT_FN_PLAYER_SCORE_GET = 0x460bb0;  // player entry score field +0x88
static const uintptr_t SWAT_FN_ANIM_ENABLE = 0x467540;  // anim enable + duration
static const uintptr_t SWAT_FN_ANIM_FLAG1 = 0x467580;  // flag bit1 set/clear
static const uintptr_t SWAT_FN_ANIM_FLAG2 = 0x4675b0;  // flag bit2 set/clear
static const uintptr_t SWAT_FN_BBOX_INCLUDE = 0x46afd0;  // bbox min/max include
static const uintptr_t SWAT_FN_ACTOR_STATE_RENDER = 0x487940;  // actor-state render dispatch (tentative)
static const uintptr_t SWAT_FN_ANIM_GET = 0x487a90;  // anim getter by type 0x17/0x18
static const uintptr_t SWAT_FN_ACTOR_DRAW = 0x487ae0;  // actor draw (rect+text, tentative)
static const uintptr_t SWAT_FN_ACTOR_TRACE_TEST = 0x4934a0;  // trace from actor+0x1c (mask 0xf10080)
static const uintptr_t SWAT_FN_FX_RESET = 0x49dc10;  // reset (zeros, scales 1.0, -1)
static const uintptr_t SWAT_FN_TOOLKIT_NEXT = 0x4ab0b0;  // toolkit next (wrap)
static const uintptr_t SWAT_FN_TOOLKIT_PREV = 0x4ab0e0;  // toolkit prev (wrap)
static const uintptr_t SWAT_FN_SHOES_NEXT = 0x4ab210;  // shoes next (wrap)
static const uintptr_t SWAT_FN_SHOES_PREV = 0x4ab240;  // shoes prev (wrap)
static const uintptr_t SWAT_FN_EQUIPMENT_ACTION_STATE_DISPATCH_4BA210 = 0x4ba210;  // dispatches equipment/tool states by item id
static const uintptr_t SWAT_FN_CHAR_CLASS_LOOKUP = 0x4c72f0;  // char class lookup (0..8)
static const uintptr_t SWAT_FN_CHAR_BIT_TEST = 0x4c7310;  // bit-test allowed
static const uintptr_t SWAT_FN_CHAR_OFFSET_4CA1E0 = 0x4ca1e0;  // char offset helper
static const uintptr_t SWAT_FN_BOUNDS_CHECK_3SHORT = 0x4ca2e0;  // bounds check 3 shorts
static const uintptr_t SWAT_FN_DECAL_SPAWN = 0x517120;  // ("decal", hitPos, intoDir, "sprite=...")
static const uintptr_t SWAT_FN_MOVE_ITEM_536AB0 = 0x536ab0;  // fn (1213, switch via 0x556070)
static const uintptr_t ATTACH_PARENT_536BC0 = 0x536bc0;  // fn (280, tentative)
static const uintptr_t SWAT_FN_PLANE_SIDE_MASK_562890 = 0x562890;  // fn (466)
static const uintptr_t SWAT_FN_ATTACH_5670F0 = 0x5670f0;  // vcall + store (517)
static const uintptr_t SWAT_FN_DETACH_567140 = 0x567140;  // find + call (200)
static const uintptr_t HIT_TEST_5712D0 = 0x5712d0;  // float* fn (1984)
static const uintptr_t SWAT_FN_SKELETON_FK = 0x573bb0;  // skeleton FK: 100-entry temp matrix stack (0x30 each), parent-chain stack with NO bounds clamp (overflow risk), writes bone+0x18 world matrices
static const uintptr_t SWAT_FN_SKIN_UPDATE = 0x5744c0;  // skin update: FK, per-bone vertex transform (bone index UNCHECKED, stride 0x94), group blend (6-byte influences, normalized by weight sum), surface blit
static const uintptr_t SWAT_FN_ACTOR_SET_EVENT_STATE_5E2D50 = 0x5e2d50;  // event dispatch, state byte, and timer
static const uintptr_t SWAT_FN_CHAR_START_SPAWN = 0x607bd0;  // char_start entity -> Char (resolves Skin/template, called by PROCESS_606D60 after the random variant pick)
static const uintptr_t SWAT_FN_CHAR_START_PICK = 0x606f17;   // after RAND_RANGE in PROCESS_606D60: mov edx,[esp+eax*4+0x54]; mov ecx,[esp+0x1c] (eax = chosen, ebx = max index)
static const uintptr_t SWAT_FN_CHAR_START_PROCESS_FINISH = 0x607001; // PROCESS_606D60 epilogue before stack cleanup; finalize mission-wide spawn counts
static const uintptr_t SWAT_FN_CHAR_SECURE = 0x5e5580;  // secure/restrain a character (quick restrain)
static const uintptr_t EVAC_DONE_5E56B0 = 0x5e56b0;
static const uintptr_t SWAT_FN_BULLET_HIT_HANDLER = 0x61cbb0;
