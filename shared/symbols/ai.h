#pragma once
// SWAT 3 address registry - officer/suspect AI, commands, cover choice and squad logic.
// Part of the registry included by shared/swat_symbols.h; add new
// findings to the family file they belong to (never inline an address).
#include <stdint.h>

static const uintptr_t SWAT_FN_OFFICER_FWD = 0x42d9c0;  // officer table facade -> 0x44fea0
static const uintptr_t SWAT_FN_CMD_PARSE = 0x42f800;  // string command parser (tentative)
static const uintptr_t SWAT_FN_TEAM_COUNT_RECOMPUTE = 0x43a380;  // recount valid slots + net refresh
static const uintptr_t SWAT_FN_MPOFC_LOAD = 0x4425d0;  // mpofc.dat profile loader
static const uintptr_t SWAT_FN_MPOFC_APPLY_DEFAULTS = 0x442cb0;  // profile defaults (DfltNickName gen)
static const uintptr_t SWAT_FN_OFFICER_ITEM_PARSE_BIG = 0x4459e0;  // officer item line parser (tentative)
static const uintptr_t SWAT_FN_OFFICER_ITEM_PARSE = 0x447e60;  // officer item format parser
static const uintptr_t SWAT_FN_ELEM_FIND_ID = 0x455770;  // element table find by id (+8)
static const uintptr_t SWAT_FN_ELEM_FIND_NAME = 0x4557b0;  // element table find by name
static const uintptr_t SWAT_FN_ELEM_FIELD_PACK = 0x455800;  // element record byte pack + validity
static const uintptr_t SWAT_FN_ELEM_AGG_DEFAULT = 0x455d80;  // aggregate with default element
static const uintptr_t SWAT_FN_ELEM_LOOKUP = 0x456fc0;  // name/type element lookup (session-gated)
static const uintptr_t SWAT_FN_ELEM_SCAN_MATCH = 0x457190;  // scan list match w/ fallback
static const uintptr_t SWAT_FN_LEADERSHIP_INIT = 0x4576d0;  // leadership stats init (ini)
static const uintptr_t SWAT_FN_LEADERSHIP_UPDATE = 0x457730;  // leadership lazy recompute + ftol
static const uintptr_t SWAT_FN_CMD_PICKSERVER = 0x47c1d0;  // opens "run wonpickserver_con"
static const uintptr_t SWAT_FN_CMD_DOWNLOAD = 0x47c430;  // opens "run wondownload_con"
static const uintptr_t SWAT_FN_CMD_LOGIN_STATUS = 0x47c860;  // opens "run wonloginstatus_con"
static const uintptr_t SWAT_FN_CMD_CHGPASS_STATUS = 0x47c8e0;  // opens "run wonchgpassstatus_con"
static const uintptr_t SWAT_FN_CMD_CHAT_STATUS_A = 0x4810d0;  // run wonchatstatus_con A
static const uintptr_t SWAT_FN_CMD_CHAT_STATUS_B = 0x481170;  // run wonchatstatus_con B
static const uintptr_t SWAT_FN_CMD_CHAT_STATUS_C = 0x4811e0;  // run wonchatstatus_con C
static const uintptr_t SWAT_FN_CMD_JOIN_GAME_STATUS = 0x4827c0;  // run wonjoingamestatus_con
static const uintptr_t SWAT_FN_CMD_CREATE_GAME_STATUS = 0x482830;  // run woncreategamestatus_con
static const uintptr_t SWAT_FN_TEAM_LABEL = 0x48c380;  // team/name label by index
static const uintptr_t SWAT_FN_UIELEM_DTOR_A = 0x490ea0;  // UI element dtor (vptr 0x660440)
static const uintptr_t SWAT_FN_UIELEM_DTOR_B = 0x491b60;  // UI element dtor (vptr 0x660440) B
static const uintptr_t SWAT_FN_UIELEM_DTOR_C = 0x491d50;  // UI element dtor (vptr 0x660440) C
static const uintptr_t SWAT_FN_UIELEM_DTOR_D = 0x491ff0;  // UI element dtor (vptr 0x660440) D
static const uintptr_t SWAT_FN_UIELEM_DTOR_E = 0x4922f0;  // UI element dtor (vptr 0x660440) E
static const uintptr_t SWAT_FN_KILLCMD_DISPATCH = 0x49d190;  // KillCmd ini string dispatch
static const uintptr_t SWAT_FN_CMD_INC = 0x4b1150;  // command handler ("Inc…", 4560 units)
static const uintptr_t SWAT_FN_CMD_INC_TACTICAL = 0x4b1560;  // command handler ("IncTactical")
static const uintptr_t SWAT_FN_CMD_4B2880 = 0x4b2880;  // command handler (DAT_006a4804)
static const uintptr_t SWAT_FN_CMD_MENU_HANDLE_SHOW_OPTIONS_4B4360 = 0x4b4360;  // handles Show and Options control names
static const uintptr_t SWAT_FN_CMD_REFRESH_PRIMARY_LOADOUT_ITEM_4B4510 = 0x4b4510;  // refreshes menu item after IncPrimary/DecPrimary
static const uintptr_t SWAT_FN_CMD_REFRESH_TACTICAL_LOADOUT_ITEM_4B4630 = 0x4b4630;  // refreshes menu item after IncTactical/DecTactical
static const uintptr_t SWAT_FN_ELEMENT_GET_FIELD = 0x4bb1e0;  // get element field (via 0x624620)
static const uintptr_t SWAT_FN_ELEMENT_RESET = 0x4bb220;  // reset element state
static const uintptr_t SWAT_FN_ELEMENT_SELECT_NEAREST = 0x4bb260;  // select nearest element indices
static const uintptr_t SWAT_FN_ELEMENT_APPLY_ACTION = 0x4bb390;  // apply action (505110/4ea830)
static const uintptr_t SWAT_FN_ELEMENT_VALIDATE_INDICES = 0x4bb410;  // validate selected indices
static const uintptr_t SWAT_FN_ELEMENT_MODE_CHECK = 0x4bb540;  // is in element mode (+0x278/+0xdf0==5)
static const uintptr_t OFC_COVER_UPDATE_4BB570 = 0x4bb570;  // OfcCoverChoice per-frame: deploy-item tick + action phase switch (+0x558); no position/path writes
static const uintptr_t OFC_COVER_ROUTE_UPDATE_4BB8A0 = 0x4bb8a0;  // element update: route/cover setup; use-target branch (4BF4D0/4BF210) when vcall+8()==0
static const uintptr_t SWAT_FN_ELEMENT_CMD_4BBF00 = 0x4bbf00;  // Taking_Cover cmd: +0x558<6 gate; cover route search, or use-target start when vcall+0x48==0; sets +0x558=2
static const uintptr_t SWAT_FN_ELEMENT_QUERY_4BC870 = 0x4bc870;  // element query (1347, tentative)
static const uintptr_t SWAT_FN_ELEMENT_CMD_4BC9C0 = 0x4bc9c0;  // element command (4040, tentative)
static const uintptr_t SWAT_FN_CMD_STORE_PARAMS = 0x4bccd0;  // store command params (+0x558..)
static const uintptr_t SWAT_FN_ELEMENT_CMD_4BCD10 = 0x4bcd10;  // element command (6394, tentative)
static const uintptr_t SWAT_FN_ELEMENT_CMD_4BD310 = 0x4bd310;  // element command (3502, tentative)
static const uintptr_t OFC_USE_FLASHBANG_4BD670 = 0x4bd670;  // flashbang use setup: +0x558=9, target +0x560, 4BAC50("flashbang",2)
static const uintptr_t OFC_USE_CSGAS_4BD7C0 = 0x4bd7c0;  // CS gas use setup: +0x558=0xA, 4BAC50("csgas",5)
static const uintptr_t OFC_USE_SEMTEX_4BD940 = 0x4bd940;  // semtex use setup: +0x558=7, target from record+0x1C
static const uintptr_t OFC_USE_SEMTEX_ALT_4BDB20 = 0x4bdb20;  // semtex alternate setup: +0x558=7, 4BAC50("semtex",3)
static const uintptr_t OFC_USE_CHEMLITE_4BDC10 = 0x4bdc10;  // chemlite use setup: +0x558=8, 4BAC50("chemlite",1)
static const uintptr_t OFC_USE_OPTIWAND_4BDCE0 = 0x4bdce0;  // optiwand use setup: +0x558=0xC, 4BAC50("optiwand",8)
static const uintptr_t OFC_USE_TOOLKIT_4BDDB0 = 0x4bddb0;  // toolkit use setup: +0x558=0xD, 4BAC50("toolkit",7)
static const uintptr_t OFC_USE_HANDCUFFS_4BDE50 = 0x4bde50;  // handcuffs/restraint use setup: +0x558=0xB, two actor handles via 624680
static const uintptr_t SWAT_FN_ELEMENT_ANGLE_CALC = 0x4be0a0;  // angle/distance calc (float10)
static const uintptr_t SWAT_FN_ELEMENT_DECIDE_4BE170 = 0x4be170;  // element decision (5120, tentative)
static const uintptr_t SWAT_FN_ELEMENT_DECIDE_4BE550 = 0x4be550;  // element decision (1451, tentative)
static const uintptr_t SWAT_FN_ELEMENT_TICK_4BEA30 = 0x4bea30;  // element tick: use-action driver (4BF9E0/4BF4D0/4BF210) + cover point branch
static const uintptr_t SWAT_FN_AI_CMD_4BF140 = 0x4bf140;  // AI command helper (936, tentative)
static const uintptr_t OFC_USE_TARGET_COMMIT_4BF210 = 0x4bf210;  // commit use target: +0x558=6, target +0x560, type +0x518=0xD, move order via 4EAEC0
static const uintptr_t OFC_USE_TARGET_SELECT_4BF4D0 = 0x4bf4d0;  // select nearest "gun" object around this+0xC; filters type/flags; writes triple + entity
static const uintptr_t OFC_COVER_CROWD_CHECK_4BF910 = 0x4bf910;  // vtable +0x48: 1 unless room count exceeded and +0x4A6 >= [0x6A7774]
static const uintptr_t SWAT_FN_AI_CMD_4BF7A0 = 0x4bf7a0;  // AI command fn (1760, tentative)
static const uintptr_t OFC_USE_RECONCILE_4BF9E0 = 0x4bf9e0;  // reconcile actor use/equipment handles with cover item fields; 1 = action continues
static const uintptr_t SWAT_FN_AI_CMD_4BFE90 = 0x4bfe90;  // AI command fn (1736, tentative)
static const uintptr_t SWAT_FN_AI_CMD_4BFFF0 = 0x4bfff0;  // AI command fn (1354, tentative)
static const uintptr_t SWAT_FN_AI_CMD_4C00F0 = 0x4c00f0;  // AI command fn (914, tentative)
static const uintptr_t SWAT_FN_AI_CMD_DISTANCE_GATE = 0x4c01a0;  // distance/type gate (406)
static const uintptr_t SWAT_FN_AI_CMD_4C0200 = 0x4c0200;  // AI command fn (2251, tentative)
static const uintptr_t SWAT_FN_AI_CMD_4C0920 = 0x4c0920;  // AI command fn (1286, tentative)
static const uintptr_t SWAT_FN_AI_RESET_4C0A50 = 0x4c0a50;  // reset (471250/472670)
static const uintptr_t SWAT_FN_AI_UPDATE_COMMAND_MODE_4C0D50 = 0x4c0d50;  // AI command fn (3794, tentative)
static const uintptr_t SWAT_FN_AI_SET_PENDING_ACTION = 0x4c1020;  // set pending action (+0x46e/+0x474)
static const uintptr_t SWAT_FN_AI_NORMALIZE_IDX_TRIPLE = 0x4c10c0;  // normalize 3-int 9999999 triple
static const uintptr_t SWAT_FN_AI_SELECT_WEIGHTED_STATE_4C1150 = 0x4c1150;  // AI command fn (7760, tentative)
static const uintptr_t SWAT_FN_AI_PENDING_TIMER_CHECK = 0x4c1830;  // pending-action timer check
static const uintptr_t SWAT_FN_AI_SELECT_4C1880 = 0x4c1880;  // selector (1235, tentative)
static const uintptr_t SWAT_FN_AI_SELECT_4C1990 = 0x4c1990;  // selector (1472, tentative)
static const uintptr_t SWAT_FN_AI_SELECT_4C1AF0 = 0x4c1af0;  // selector (979, tentative)
static const uintptr_t SWAT_FN_AI_SELECT_4C1BC0 = 0x4c1bc0;  // selector (998, tentative)
static const uintptr_t SWAT_FN_AI_SELECT_4C1C80 = 0x4c1c80;  // selector (1156, tentative)
static const uintptr_t SWAT_FN_AI_CMD_4C1D90 = 0x4c1d90;  // AI command fn (5856, tentative)
static const uintptr_t SWAT_FN_AI_UPDATE_FLEE_STATE_4C2260 = 0x4c2260;  // AI command fn (3708, tentative)
static const uintptr_t SWAT_FN_AI_CMD_4C2530 = 0x4c2530;  // AI command fn (5771, tentative)
static const uintptr_t SWAT_FN_AI_UPDATE_WAITING_STATE_4C2AF0 = 0x4c2af0;  // AI command fn (2732, tentative)
static const uintptr_t SWAT_FN_AI_CMD_4C2D80 = 0x4c2d80;  // AI command fn (1501, tentative)
static const uintptr_t SWAT_FN_AI_UPDATE_COVER_STATE_4C2EC0 = 0x4c2ec0;  // AI command fn (5266, tentative)
static const uintptr_t SWAT_FN_AI_CMD_4C3320 = 0x4c3320;  // AI command fn (3547, tentative)
static const uintptr_t SWAT_FN_AI_CMD_4C35E0 = 0x4c35e0;  // AI command fn (3791, tentative)
static const uintptr_t SWAT_FN_AI_CMD_4C5400 = 0x4c5400;  // AI command fn (1690, tentative)
static const uintptr_t SWAT_FN_AI_CMD_4C55C0 = 0x4c55c0;  // big AI command fn (10136, tentative)
static const uintptr_t OFC_STORE_PATH_ORIGIN_4DA120 = 0x4da120;  // vtable +0x38: stores origin triple at +0x524/+0x528/+0x52C
static const uintptr_t AI_FRAME_DRIVER_4DC860 = 0x4dc860;  // per-frame AI driver (callback, no direct callers): delta gate [0x65D430], enable flag mgr+0x27918, toggles [0x6C9894] refresh passes and [0x6C989A] primary/secondary tick each call; per-pass ms budgets
static const uintptr_t SWAT_FN_OFFICER_FLAG_CHECK = 0x4dd410;  // flag check (0x6c9888+0x278fa+idx)
static const uintptr_t SWAT_FN_OFFICER_FN_4DDB50 = 0x4ddb50;  // officer member fn (4727, tentative)
static const uintptr_t SWAT_FN_OFFICER_FN_4DDF40 = 0x4ddf40;  // officer member fn (4813, tentative)
static const uintptr_t SWAT_FN_OFFICER_FN_4DE340 = 0x4de340;  // officer member fn (1830, tentative)
static const uintptr_t SWAT_FN_OFFICER_QUERY_4DE4B0 = 0x4de4b0;  // query loop (1208, tentative)
static const uintptr_t SWAT_FN_OFFICER_FN_4DE5B0 = 0x4de5b0;  // officer member fn (1292, tentative)
static const uintptr_t SWAT_FN_OFFICER_FN_4DE770 = 0x4de770;  // officer member fn (5297, tentative)
static const uintptr_t SWAT_FN_OFFICER_FN_4DEB60 = 0x4deb60;  // officer member fn (2762, tentative)
static const uintptr_t SWAT_FN_OFFICER_FN_4DEE00 = 0x4dee00;  // officer member fn (1798, tentative)
static const uintptr_t SWAT_FN_OFC_CMD_RESTRAIN = 0x4e0820;  // find officer + RESTRAIN command
static const uintptr_t SWAT_FN_OFC_FN_4E1390 = 0x4e1390;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E1500 = 0x4e1500;  // officer handler (2031, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E16E0 = 0x4e16e0;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E1840 = 0x4e1840;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E19D0 = 0x4e19d0;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E1B20 = 0x4e1b20;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E1CA0 = 0x4e1ca0;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E1DF0 = 0x4e1df0;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E1F40 = 0x4e1f40;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E20C0 = 0x4e20c0;  // officer handler (5 params, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E2410 = 0x4e2410;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E26B0 = 0x4e26b0;  // officer handler (float param, near-identical pair)
static const uintptr_t SWAT_FN_OFC_FN_4E2950 = 0x4e2950;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E2C30 = 0x4e2c30;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E2E40 = 0x4e2e40;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_FN_4E3000 = 0x4e3000;  // officer handler (float param, tentative)
static const uintptr_t SWAT_FN_OFC_ACTION_A = 0x4e3940;  // officer action ([2]==3)
static const uintptr_t SWAT_FN_OFC_ACTION_B = 0x4e3970;  // officer action (near-identical)
static const uintptr_t SWAT_FN_OFC_ACTION_C = 0x4e39a0;  // officer action (near-identical)
static const uintptr_t SWAT_FN_OFC_ACTION_4E39D0 = 0x4e39d0;  // officer action (3 params)
static const uintptr_t SWAT_FN_OFC_SLOT_PTR_A = 0x4e5a60;  // officer slot ptr (+0x77c fallback)
static const uintptr_t SWAT_FN_OFC_SLOT_PTR_B = 0x4e5aa0;  // officer slot ptr (+0x7ac fallback)
static const uintptr_t SWAT_FN_OFC_SLOT_GET = 0x4e5ae0;  // officer slot get (+0x7c0 fallback)
static const uintptr_t SWAT_FN_OFC_SLOT_SET = 0x4e5b20;  // officer slot set
static const uintptr_t SWAT_FN_REFRESH_OFFICER_CANDIDATE_CACHES_4E8600 = 0x4e8600;  // big fn (10506, tentative)
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_THINK_4F45B0 = 0x4f45b0;  // OfcCoverChoice::Think; selects and dispatches order handlers, stores case at +0x598
static const uintptr_t SWAT_FN_DISPATCH_OFFICER_ORDERS_4F45B0 = 0x4f45b0;  // ?Think@OfcCoverChoice@@QAEXM@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_ACT1_FALL_IN_4F51D0 = 0x4f51d0;  // OfcCoverChoice::Act1; builds/schedules a FALL_IN Element action
static const uintptr_t SWAT_FN_HANDLE_FALL_IN_ORDER_4F51D0 = 0x4f51d0;  // ?Act1@OfcCoverChoice@@QAEXC@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_ACT2_SEARCH_4F54D0 = 0x4f54d0;  // OfcCoverChoice::Act2; builds SEARCH or SEARCH_CONT Element action
static const uintptr_t SWAT_FN_HANDLE_SEARCH_ORDER_4F54D0 = 0x4f54d0;  // ?Act2@OfcCoverChoice@@QAEXC@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_ACT3_DISABLE_4F5810 = 0x4f5810;  // OfcCoverChoice::Act3; builds DISABLE action and resets pending order state
static const uintptr_t SWAT_FN_HANDLE_DISABLE_ORDER_4F5810 = 0x4f5810;  // ?Act3@OfcCoverChoice@@QAEXC@Z
static const uintptr_t SWAT_FN_OFC_COVER_CHOICE_ACT4_CLEAR_STACK_4F5A60 = 0x4f5a60;  // OfcCoverChoice::Act4; handles clear/breach-clear variants and stack actions
static const uintptr_t SWAT_FN_BUILD_STACK_ORDER_VARIANT_4F6B60 = 0x4f6b60;  // fn (12936, tentative)
static const uintptr_t SWAT_FN_CMD_NAME_SWITCH = 0x4fe160;  // switch on [0x165], sprintf names
static const uintptr_t SWAT_FN_CMD_SET_50D300 = 0x50d300;  // 0x512ed0(0xc, param)
static const uintptr_t SWAT_FN_CMD_SET_50D900 = 0x50d900;  // 0x512ed0(0x10, param_3)
static const uintptr_t SWAT_FN_CMD_SET_50D950 = 0x50d950;  // 0x512ed0(6, param_3)
static const uintptr_t REPORT_OFFICER_ACTION_TEXT_5161E0 = 0x5161e0;  // maps action state +0x14 (28-case switch, table 0x516398) to HUD text and logs the team action
static const uintptr_t SWAT_FN_GUARDED_OFFICER_COMMAND_UPDATE_516410 = 0x516410;  // validates officer index 0–5 then calls 0x513010
static const uintptr_t SWAT_FN_GUARDED_OFFICER_STATE_UPDATE_516450 = 0x516450;  // validates officer index 0–5 then calls 0x513570
static const uintptr_t SWAT_FN_OFC_LOOP_516480 = 0x516480;  // per-officer loop
static const uintptr_t SWAT_FN_OFC_CHECK_5165E0 = 0x5165e0;  // check array +0x34 + i*0x138
static const uintptr_t SWAT_FN_OFC_LOOP_516660 = 0x516660;  // per-officer loop
static const uintptr_t SWAT_FN_OFC_SET_FLAG_154 = 0x5167d0;  // sets +0x154 + i*0x138
static const uintptr_t CMD_HIDE_5E4A70 = 0x5e4a70;
static const uintptr_t CMD_6031F0 = 0x6031f0;
static const uintptr_t SWAT_FN_OFC_LOOKUP_A = 0x624620;  // find officer by param (called from 0x4bb1e0)
static const uintptr_t SWAT_FN_OFC_LOOKUP_B = 0x624650;  // find current officer
