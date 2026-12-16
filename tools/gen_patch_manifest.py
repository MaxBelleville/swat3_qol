#!/usr/bin/env python3
"""Regenerate tools/patch_manifest.json from a reference swat.exe.

The manifest lists every byte-checked patch site in the ASI and renderer
(address, length, expected bytes taken from the reference exe). Run
tools/verify_hooks.py against game exes to check them (original + Last
Resort variants share all checked prologue/site bytes; they differ only
in immediates we patch rather than check).

Usage: python3 tools/gen_patch_manifest.py <path-to-swat_original.exe>
"""
import json, pathlib, re, struct, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HEADER = ROOT / "shared" / "swat_symbols.h"
OUT = ROOT / "tools" / "patch_manifest.json"

# (display name, symbol-or-address in swat_symbols.h, byte length to capture)
SITES = [
    # phase-4 entry hooks (15... 25)
    ("diagnostics.fatal_error", "SWAT_FN_FATAL_ERROR", 5),
    ("manualmode.release_side", "SWAT_FN_MODE_PANEL_RELEASE_SIDE", 5),
    ("manualmode.refresh", "SWAT_FN_MODE_WORLD_REFRESH", 5),
    ("manualmode.cover_think", "SWAT_FN_COVER_CHOICE_THINK", 5),
    ("radio.update", "SWAT_FN_DIALOG_PLAYER_OPS_UPDATE", 5),
    ("radio.add_conversation", "SWAT_FN_DIALOG_PLAYER_OPS_ADD_CONVERSATION", 5),
    ("shoot.trace_and_fire", "SWAT_FN_BULLET_TRACE_AND_FIRE", 5),
    ("random.set_map", "SWAT_FN_RM_OPTIONS_SET_MAP", 5),
    ("random.get_maps", "SWAT_FN_RM_APP_GET_MAPS", 5),
    ("random.field_apply", "SWAT_FN_RM_FIELD_APPLY", 5),
    ("doors.wheel_up", "SWAT_FN_WHEEL_GAME_WHEEL_UP", 5),
    ("doors.wheel_down", "SWAT_FN_WHEEL_GAME_WHEEL_DOWN", 5),
    ("doors.send_input", "SWAT_FN_WHEEL_SEND_INPUT", 5),
    ("doors.open", "SWAT_FN_WHEEL_DOOR_OPEN", 5),
    ("doors.close", "SWAT_FN_WHEEL_DOOR_CLOSE", 5),
    ("doors.tick", "SWAT_FN_WHEEL_DOOR_TICK", 5),
    ("doors.client_tick", "SWAT_FN_WHEEL_DOOR_CLIENT_TICK", 5),
    ("doors.receive", "SWAT_FN_WHEEL_PEER_RECEIVE", 5),
    ("modcheck.enabled_count", "SWAT_FN_MOD_SOURCES_ENABLED_COUNT", 5),
    ("modcheck.enabled_at", "SWAT_FN_MOD_SOURCES_ENABLED_AT", 5),
    ("modcheck.find", "SWAT_FN_MOD_SOURCES_FIND", 5),
    ("modcheck.write_names", "SWAT_FN_MOD_SOURCES_WRITE_NAMES", 5),
    ("modcheck.forward", "SWAT_FN_NET_ROSTER_FORWARD", 5),
    ("modcheck.apply_online", "SWAT_FN_JOIN_RESULT_APPLY_ONLINE", 5),
    ("modcheck.apply_lan", "SWAT_FN_JOIN_RESULT_APPLY_LAN", 5),
    # gamefix sites
    ("gamefix.menu_fallback_w", "SWAT_SITE_MENU_FALLBACK_W_INSTR", 1),
    ("gamefix.menu_fallback_h", "SWAT_SITE_MENU_FALLBACK_H_INSTR", 1),
    ("gamefix.debrief_h", "SWAT_SITE_DEBRIEF_RES_H_INSTR", 1),
    ("gamefix.debrief_w", "SWAT_SITE_DEBRIEF_RES_W_INSTR", 1),
    ("gamefix.drawdistance_push", "SWAT_SITE_DRAWDIST_PUSH", 1),
    ("gamefix.drawdistance_lea", "SWAT_SITE_DRAWDIST_LEA", 1),
    ("gamefix.mode_filter", "SWAT_SITE_MODE_FILTER", 8),
    ("gamefix.fov_call", "SWAT_SITE_FOV_CALL", 5),
    ("gamefix.16bit_check", "SWAT_SITE_16BIT_CHECK", 5),
    ("gamefix.keybind_prologue", "SWAT_FN_TEXT_SET", 5),
    ("gamefix.cfg_save_prologue", "SWAT_FN_CFG_SAVE", 5),
    ("gamefix.prompt_msg_prologue", "SWAT_FN_PROMPT_MSG", 5),
    ("gamefix.keymap_reset", "SWAT_FN_KEYMAP_RESET", 6),
    ("gamefix.bucket_guard", "SWAT_FN_CFG_SET_BUCKET", 9),
    ("hit.handler_entry", "SWAT_FN_BULLET_HIT_HANDLER", 7),
    ("hit.decal_spawn_check", "SWAT_FN_DECAL_SPAWN", 4),
    ("gamefix.scene_name", "SWAT_FN_OPEN_SCENE", 6),
    ("gamefix.lm32_entry", "SWAT_SITE_LM32_PATCH1", 5),
    ("gamefix.lm32_dst_lea", "SWAT_SITE_LM32_DST_LEA", 8),
    ("gamefix.setmode_slot", "SWAT_SITE_SETMODE_SLOT", 4),
    ("gamefix.tex_create_cmp_w", "SWAT_SITE_TEX_CREATE_CMP_W", 2),
    ("gamefix.tex_create_cmp_h", "SWAT_SITE_TEX_CREATE_CMP_H", 2),
    ("gamefix.tex_create_msg", "SWAT_SITE_TEX_CREATE_MSG_INSTR", 1),
    ("gamefix.tex_load_cmp_w", "SWAT_SITE_TEX_LOAD_CMP_W", 2),
    ("gamefix.tex_load_cmp_h", "SWAT_SITE_TEX_LOAD_CMP_H", 2),
    ("gamefix.tex_load_msg", "SWAT_SITE_TEX_LOAD_MSG_INSTR", 1),
    ("gamefix.tex_tga_cmp_w", "SWAT_SITE_TEX_TGA_CMP_W", 3),
    ("gamefix.tex_tga_cmp_h", "SWAT_SITE_TEX_TGA_CMP_H", 2),
    # qol sites
    ("qol.hud_call", "SWAT_SITE_HUD_DRAW_CALL", 5),
    ("qol.speech_wrapper", "SWAT_FN_SPEECH_WRAPPER", 6),
    ("qol.world_trace", "SWAT_FN_WORLD_TRACE", 6),
    # console hooks
    ("console.execute_entry", "SWAT_FN_CONSOLE_EXECUTE", 5),
    ("console.cheat_entry", "SWAT_FN_CONSOLE_CHEAT_CHECK", 6),
    # ragdoll checks
    ("ragdoll.skin", "SWAT_FN_SKIN_UPDATE", 8),
    ("ragdoll.is_kind_of", "SWAT_FN_IS_KIND_OF", 4),
    ("ragdoll.skeleton_fk", "SWAT_FN_SKELETON_FK", 8),
    # quick restrain checks
    ("quickcuff.secure", "SWAT_FN_CHAR_SECURE", 4),
    ("quickcuff.notify", "SWAT_FN_NOTIFY_SECURE", 6),
    # renderer movie patch
    ("movie.timeformat_push", "SWAT_SITE_MOVIE_TIMEFORMAT_PUSH", 1),
    ("movie.timeformat_call", "SWAT_SITE_MOVIE_TIMEFORMAT_CALL", 5),
    ("movie.dx_error_ret", "SWAT_SITE_DX_ERROR_RET", 1),
]

def load_symbols():
    text = HEADER.read_text()
    vals = {}
    for m in re.finditer(r"static const uintptr_t (\w+) = ([^;]+);", text):
        name, expr = m.group(1), m.group(2).strip()
        vals[name] = expr
    def resolve(name, seen=()):
        if name in seen:
            raise ValueError(f"symbol cycle: {name}")
        expr = vals[name]
        m = re.fullmatch(r"(0x[0-9a-fA-F]+)", expr)
        if m:
            return int(expr, 16)
        m = re.fullmatch(r"(\w+)(?:\s*\+\s*(0x[0-9a-fA-F]+|\d+))?", expr)
        if m:
            base = resolve(m.group(1), seen + (name,))
            return base + (int(m.group(2), 0) if m.group(2) else 0)
        raise ValueError(f"cannot resolve {name} = {expr!r}")
    return {n: resolve(n) for n in vals}

def va_to_off(b, va):
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    nsec = struct.unpack_from("<H", b, pe + 6)[0]
    opt = struct.unpack_from("<H", b, pe + 20)[0]
    base = struct.unpack_from("<I", b, pe + 24 + 28)[0]
    for i in range(nsec):
        o = pe + 24 + opt + i * 40
        vs, va0, rs, rp = struct.unpack_from("<IIII", b, o + 8)
        if va0 <= va - base < va0 + rs:
            return rp + (va - base - va0)
    raise ValueError(f"VA {va:#x} not in any section")

def main():
    exe = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else
                       r"C:\Games\Steam\steamapps\common\SWAT 3 Tactical Game of the Year Edition\swat_original.exe")
    data = exe.read_bytes()
    syms = load_symbols()
    entries = []
    for name, sym, length in SITES:
        addr = syms[sym]
        off = va_to_off(data, addr)
        entries.append({"name": name, "symbol": sym, "address": hex(addr),
                        "length": length, "expect": data[off:off + length].hex()})
    OUT.write_text(json.dumps({"source_exe": exe.name, "sites": entries}, indent=1) + "\n")
    print(f"wrote {OUT} ({len(entries)} sites from {exe.name})")

if __name__ == "__main__":
    main()
