// Shared pieces of the QoL features: settings, the two patches into swat.exe (HUD hook and speech
// mute), key names, and text / pictures drawn over the game's picture.
#include "symbols.h"
#include "qol.h"
#include "hooks.h"
#include "enhanced.h"
#include <stdio.h>
#include <math.h>

QolConfig g_qol;
const QolRendererApi* g_qolApi = nullptr;   // set by plugin.cpp at InitializeASI
static bool g_qolInstalled;                 // QolInstall ran (window seen)

// ---- keys ---------------------------------------------------------------------------------
static const struct { const char* name; int code; } kKeys[] = {
    {"LMOUSE", 1}, {"RMOUSE", 2}, {"MMOUSE", 4}, {"XMOUSE", 5}, {"YMOUSE", 6},
    {"TAB", VK_TAB}, {"SPACE", VK_SPACE}, {"ENTER", VK_RETURN}, {"RETURN", VK_RETURN}, {"BACKSPACE", VK_BACK},
    {"SHIFT", VK_SHIFT}, {"CTRL", VK_CONTROL}, {"CONTROL", VK_CONTROL}, {"ALT", VK_MENU}, {"CAPSLOCK", VK_CAPITAL},
    {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE}, {"HOME", VK_HOME}, {"END", VK_END}, {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT},
    {"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT},
    {"NUMPAD0", VK_NUMPAD0}, {"NUMPAD1", VK_NUMPAD1}, {"NUMPAD2", VK_NUMPAD2}, {"NUMPAD3", VK_NUMPAD3}, {"NUMPAD4", VK_NUMPAD4},
    {"NUMPAD5", VK_NUMPAD5}, {"NUMPAD6", VK_NUMPAD6}, {"NUMPAD7", VK_NUMPAD7}, {"NUMPAD8", VK_NUMPAD8}, {"NUMPAD9", VK_NUMPAD9},
    {"`", VK_OEM_3}, {"TILDE", VK_OEM_3}, {"-", VK_OEM_MINUS}, {"=", VK_OEM_PLUS}, {"[", VK_OEM_4}, {"]", VK_OEM_6},
    {";", VK_OEM_1}, {"'", VK_OEM_7}, {",", VK_OEM_COMMA}, {".", VK_OEM_PERIOD}, {"/", VK_OEM_2}, {"\\", VK_OEM_5},
};

int ParseKey(const char* s) {
    while (*s == ' ') s++;
    if (!*s || !_stricmp(s, "NONE") || !strcmp(s, "0")) return 0;
    for (auto& k : kKeys) if (!_stricmp(s, k.name)) return k.code;
    if (!s[1] && ((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z'))) return toupper((unsigned char)s[0]);
    if ((s[0] == 'F' || s[0] == 'f') && s[1] >= '1' && s[1] <= '9') { int n = atoi(s + 1); if (n >= 1 && n <= 12) return VK_F1 + n - 1; }
    if (s[0] >= '0' && s[0] <= '9') {
        if (!s[1]) return s[0];                                  // a digit key
        char* e; long v = strtol(s, &e, 10);
        if (!*e && v > 0 && v < 256) return (int)v;              // a key code like in swat.cfg
    }
    LogOnce(_strdup(s), "key name '%s' not recognised - ignored", s);
    return 0;
}

const char* KeyName(int code, char* buf, int n) {
    buf[0] = 0;
    switch (code) {
    case 0: lstrcpynA(buf, "NONE", n); return buf;
    case 1: lstrcpynA(buf, "LMB", n); return buf;
    case 2: lstrcpynA(buf, "RMB", n); return buf;
    case 4: lstrcpynA(buf, "MMB", n); return buf;
    case 5: lstrcpynA(buf, "Mouse 4", n); return buf;
    case 6: lstrcpynA(buf, "Mouse 5", n); return buf;
    }
    if (code >= VK_F1 && code <= VK_F12) { _snprintf(buf, n, "F%d", code - VK_F1 + 1); buf[n - 1] = 0; return buf; }
    UINT sc = MapVirtualKeyA(code, 0);
    if (sc && GetKeyNameTextA(sc << 16, buf, n)) return buf;
    buf[0] = (code >= '0' && code < '0' + 0x2b) ? (char)code : '?'; buf[1] = 0;
    return buf;
}

int KeyOfMessage(UINT m, WPARAM wp, LPARAM lp, bool* repeat) {
    *repeat = false;
    switch (m) {
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: return 1;
    case WM_LBUTTONUP: return -1;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: return 2;
    case WM_RBUTTONUP: return -2;
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: return 4;
    case WM_MBUTTONUP: return -4;
    case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK: return HIWORD(wp) == 1 ? 5 : 6;
    case WM_XBUTTONUP: return HIWORD(wp) == 1 ? -5 : -6;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: *repeat = (lp & 0x40000000) != 0; return (int)wp;
    case WM_KEYUP: case WM_SYSKEYUP: return -(int)wp;
    }
    return 0;
}

// ---- game objects -------------------------------------------------------------------------
uint8_t* QolEngine() {
    static uint8_t* test = TestAddr("SWAT3D9_TEST_ENGINE");
    if (test) return test;
    return Readable((void*)SWAT_G_ENGINE, 4) ? *(uint8_t**)SWAT_G_ENGINE : nullptr;
}
uint8_t* QolRenderer() {
    static uint8_t* g = TestAddr("SWAT3D9_TEST_GLOBALS");
    uint8_t* base = g ? g : (uint8_t*)SWAT_G_ENGINE_HEAD_DATA;
    return Readable(base + 0xc, 4) ? *(uint8_t**)(base + 0xc) : nullptr;
}

// ---- patches into swat.exe ----------------------------------------------------------------
static bool WriteCode(uintptr_t at, const void* bytes, size_t n) {
    DWORD old;
    if (!VirtualProtect((void*)at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    if (n >= 5 && ((const uint8_t*)bytes)[0] == 0xe9) {   // payload first, opcode last (atomic; see gamefix Patch)
        memcpy((void*)(at + 1), (const uint8_t*)bytes + 1, n - 1);
        __asm__ volatile("" ::: "memory");
        *(uint8_t*)at = 0xe9;
    } else {
        memcpy((void*)at, bytes, n);
    }
    VirtualProtect((void*)at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)at, n);
    return true;
}

static bool g_hudFrame;
static DWORD g_hudTick;
bool HudSeenRecently() { return g_hudTick && GetTickCount() - g_hudTick < 500; }

// Player flashlight, fed to the backend once per frame at BeginScene (before the
// world is drawn, so no lag). Chain (runtime-verified): nearest officer (session
// Char) +0xfa0 -> owner Char; its embedded subobject at +0x8f8 (the weapon rig)
// has the light wrapper array at +0x78; wrapper+0x10 is the light object
// (152 bytes, vtable SWAT_VT_FLASHLIGHT_LIGHT: pos +0x10, colour +0x28, flags +0x0c, range +0x5c).
static bool g_flLogged;
void QolFlashlightFrame() {
    if (!g_cfg.flashlightFix) { if (g_qolApi) g_qolApi->setFlashlight(nullptr, nullptr, 0, 0, 0, nullptr, nullptr); return; }
    if (!InMissionSession()) return;   // BeginScene-only semantics (see QolTeamYieldFrame)
    bool on = false;
    float pos[3] = {}, col[3] = {1, 1, 1}, range = 0, inner = 0, camPos[3] = {}, basis[9] = {};
    tags::Projection proj;
    const Vec<tags::CharView>* cs = tags::Chars(&proj);
    const tags::CharView* best = nullptr;
    if (cs)
        for (auto& v : *cs)
            if (v.c && v.kind == 1 && (!best || v.dist < best->dist)) best = &v;
    uint8_t* r = QolRenderer();
    if (best && best->dist < 200 && r && Readable(r, 0x80)) {
        float kx = *(float*)(r + 0x4c), ky = *(float*)(r + 0x50), cx = *(float*)(r + 0x44), cy = *(float*)(r + 0x48);
        if (kx > 10 && kx < 1e5f && ky > 10 && ky < 1e5f && cx > 0 && cx < 1e5f && cy > 0 && cy < 1e5f)
            (g_qolApi ? g_qolApi->setProjection(kx, ky, cx, cy) : (void)0);
        uint8_t* mm = *(uint8_t**)(r + 0x7c);
        uint8_t* sc = best->c;
        uint8_t* oc = Readable(sc + 0xfa0, 4) ? *(uint8_t**)(sc + 0xfa0) : nullptr;
        if (mm && Readable(mm, 0x5c) && oc && Readable(oc, 4) && *(uint32_t*)oc == *(uint32_t*)sc) {
            uint8_t* sub = oc + 0x8f8;
            uint8_t* arr = Readable(sub + 0x78, 4) ? *(uint8_t**)(sub + 0x78) : nullptr;
            if (arr && Readable(arr, 0x28)) {
                for (int i = 0; i < 2 && !on; i++) {
                    uint8_t* lt = *(uint8_t**)(arr + i * 0x14 + 0x10);
                    if (!lt || !Readable(lt, 0x98) || *(uint32_t*)lt != SWAT_VT_FLASHLIGHT_LIGHT) continue;
                    if (!(*(uint32_t*)(lt + 0x0c) & 1)) continue;
                    float rg = *(float*)(lt + 0x5c);
                    if (!(rg > 0 && rg < 10000)) continue;
                    memcpy(pos, lt + 0x10, sizeof(pos));
                    memcpy(col, lt + 0x28, sizeof(col));
                    range = rg;
                    // inner ("startrange", +0x58) radius of full strength in the game's
                    // evaluator (FUN_005712d0); the weapon setter never sets it, so it is
                    // 0 for the player flashlight (runtime-verified), but read it anyway.
                    inner = *(float*)(lt + 0x58);
                    if (!(inner >= 0 && inner < 10000)) inner = 0;
                    on = true;
                }
            }
            if (on) {
                // World -> camera as the game (and nametags) use it: cam = A*p + t with
                // A rows (M0,M3,M6) / (M1,M4,M7) / (M2,M5,M8), t = (M9,M10,M11). A is NOT a
                // pure rotation - its rows are scaled camera axes (lengths ~0.458/1/0.577
                // at 1920x1080, runtime-logged) - so the transpose is not the inverse.
                // Invert A properly: a screen vertex gives cam components
                // ((sx-cx)/kx, (cy-sy)/ky, 1) * (1/rhw), and world = A^-1 * cam - A^-1 * t.
                // basis[k] = column k of A^-1, camPos = -A^-1 * t (the backend evaluates
                // world = camPos + basis0*vx + basis1*vy + basis2*w with cam components).
                const float* M = (const float*)(mm + 0x2c);
                float a00 = M[0], a01 = M[3], a02 = M[6];
                float a10 = M[1], a11 = M[4], a12 = M[7];
                float a20 = M[2], a21 = M[5], a22 = M[8];
                float det = a00 * (a11 * a22 - a12 * a21) - a01 * (a10 * a22 - a12 * a20) + a02 * (a10 * a21 - a11 * a20);
                if (det > 1e-12f || det < -1e-12f) {
                    float inv = 1.0f / det;
                    float i00 = (a11 * a22 - a12 * a21) * inv, i01 = (a02 * a21 - a01 * a22) * inv, i02 = (a01 * a12 - a02 * a11) * inv;
                    float i10 = (a12 * a20 - a10 * a22) * inv, i11 = (a00 * a22 - a02 * a20) * inv, i12 = (a02 * a10 - a00 * a12) * inv;
                    float i20 = (a10 * a21 - a11 * a20) * inv, i21 = (a01 * a20 - a00 * a21) * inv, i22 = (a00 * a11 - a01 * a10) * inv;
                    float iv[3][3] = {{i00, i01, i02}, {i10, i11, i12}, {i20, i21, i22}};
                    float t[3] = {M[9], M[10], M[11]};
                    for (int j = 0; j < 3; j++) {
                        basis[j] = iv[j][0]; basis[3 + j] = iv[j][1]; basis[6 + j] = iv[j][2];
                        camPos[j] = -(iv[j][0] * t[0] + iv[j][1] * t[1] + iv[j][2] * t[2]);
                    }
                } else on = false;   // no usable camera matrix this frame
            }
        }
    }
    if (g_qolApi) g_qolApi->setFlashlight(pos, col, range, inner, on ? 1 : 0, camPos, basis);
    if (on && !g_flLogged) { g_flLogged = true; Log("flashlight fix: on (per-pixel player flashlight)"); }
}

// Team yield: officers in the player's path step sideways out of the way (hallways).
// Direct position nudges (pos at Char+0x1c/0x20/0x24): the engine collision-resolves them
// next frame, so small per-frame steps slide them along instead of teleporting. Only XZ.
void QolTeamYieldFrame() {
    if (!g_qol.teamYield) return;
    if (!InMissionSession()) return;   // was BeginScene-only in the ddraw era; at the menu the entity lists are still being built - scanning/writing them corrupts startup (intermittent heap-exec crashes, found in phase-4 bisect)
    const Vec<tags::CharView>* cs = tags::Chars(nullptr);
    if (!cs || cs->empty()) return;
    const tags::CharView* me = nullptr; float best = 1e9f;
    for (auto& v : *cs) if (v.kind == 1 && v.dist < best) { best = v.dist; me = &v; }
    if (!me || best > 150 || !Readable(me->c, 0x28)) return;
    float px = *(float*)(me->c + 0x1c), pz = *(float*)(me->c + 0x24);
    static float lx = 0, lz = 0; static DWORD ltick = 0; static bool have = false;
    DWORD now = GetTickCount();
    float dt = have ? (now - ltick) / 1000.f : 0.016f;
    ltick = now;
    if (dt <= 0 || dt > 0.05f) dt = 0.016f;
    float mx = px - lx, mz = pz - lz;
    lx = px; lz = pz;
    float mlen = sqrtf(mx * mx + mz * mz);
    bool moving = have && mlen >= 1e-4f && mlen / dt >= 8.f;
    if (mlen >= 1e-4f) { mx /= mlen; mz /= mlen; }
    have = true;
    float step = 42.f * dt;
    if (step > 2.5f) step = 2.5f;
    if (moving) for (auto& v : *cs) {
        if (v.kind != 1 || v.c == me->c || !v.active || !Readable(v.c, 0x28)) continue;
        float ox = *(float*)(v.c + 0x1c), oz = *(float*)(v.c + 0x24);
        float dx = ox - px, dz = oz - pz;
        float d2 = dx * dx + dz * dz;
        if (d2 > 56.f * 56.f || d2 < 1.f) continue;
        float along = dx * mx + dz * mz;
        if (along < 0) continue;   // behind the player: leave them be
        float sx = dx - mx * along, sz = dz - mz * along;
        float sl = sqrtf(sx * sx + sz * sz);
        float pushx, pushz;
        if (sl > 2.f) { pushx = sx / sl; pushz = sz / sl; }
        else {   // dead ahead: sidestep toward the officer's own side
            float side = mz * dx - mx * dz;
            float s = side >= 0 ? 1.f : -1.f;
            pushx = -mz * s; pushz = mx * s;
        }
        *(float*)(v.c + 0x1c) += pushx * step;
        *(float*)(v.c + 0x24) += pushz * step;
    }
    if (g_qol.teamYieldDoorways) {   // clear officers out of doorways the player is approaching
        const Vec<tags::DoorPoint>* doors = tags::Doors();
        if (doors) for (auto& d : *doors) {
            float pdx = px - d.x, pdz = pz - d.z;
            if (pdx * pdx + pdz * pdz > 130.f * 130.f) continue;
            for (auto& v : *cs) {
                if (v.kind != 1 || v.c == me->c || !v.active || !Readable(v.c, 0x28)) continue;
                float ox = *(float*)(v.c + 0x1c), oz = *(float*)(v.c + 0x24);
                float dx = ox - d.x, dz = oz - d.z;
                float d2 = dx * dx + dz * dz;
                if (d2 > 30.f * 30.f) continue;   // not in the doorway opening
                float pushx, pushz;
                if (d2 >= 16.f) { float ol = sqrtf(d2); pushx = dx / ol; pushz = dz / ol; }   // radially out of the doorway
                else if (moving) {   // centred: sidestep like the dead-ahead path case
                    float side = mz * (ox - px) - mx * (oz - pz);
                    float s = side >= 0 ? 1.f : -1.f;
                    pushx = -mz * s; pushz = mx * s;
                } else {   // centred + player stationary: push away from the player
                    float ax = ox - px, az = oz - pz, al = sqrtf(ax * ax + az * az);
                    if (al < 1.f) continue;
                    pushx = ax / al; pushz = az / al;
                }
                *(float*)(v.c + 0x1c) += pushx * step;
                *(float*)(v.c + 0x24) += pushz * step;
            }
        }
    }
    if (!g_qol.teamYieldNpcs) return;
    // NPC-vs-NPC yield: a moving officer's path (and approached doorways) clear out of
    // near-stationary officers (holding, waiting at a door) the same way the player's
    // does. Bystanders must be slow (< 20 u/s) so columns/followers never shove a moving
    // leader, and the player is never a bystander. One push per bystander per frame.
    {
        struct PrevPos { uint8_t* c; float x, z; };
        static PrevPos prev[32]; static int nPrev = 0; static DWORD prevTick = 0;
        float dtRaw = nPrev ? (now - prevTick) / 1000.f : 0.f;
        bool fresh = dtRaw > 0.001f && dtRaw <= 0.05f;
        uint8_t* offC[32]; float offX[32], offZ[32], offVx[32], offVz[32], offSp[32];
        int nOff = 0;
        for (auto& v : *cs) {
            if (v.kind != 1 || !v.active || !Readable(v.c, 0x28) || nOff >= 32) continue;
            float ox = *(float*)(v.c + 0x1c), oz = *(float*)(v.c + 0x24);
            float vx = 0, vz = 0;
            if (fresh) for (int i = 0; i < nPrev; i++) if (prev[i].c == v.c) {
                vx = (ox - prev[i].x) / dtRaw; vz = (oz - prev[i].z) / dtRaw;
                break;
            }
            float sp = sqrtf(vx * vx + vz * vz);
            if (sp > 400.f) { vx = vz = sp = 0; }   // teleport/load spike: not motion
            offC[nOff] = v.c; offX[nOff] = ox; offZ[nOff] = oz;
            offVx[nOff] = vx; offVz[nOff] = vz; offSp[nOff] = sp;
            nOff++;
        }
        nPrev = 0;
        for (int i = 0; i < nOff; i++) { prev[nPrev].c = offC[i]; prev[nPrev].x = offX[i]; prev[nPrev].z = offZ[i]; nPrev++; }
        prevTick = now;
        bool pushedOff[32] = {};
        auto npcPush = [&](int bi, float pushx, float pushz) {
            *(float*)(offC[bi] + 0x1c) += pushx * step;
            *(float*)(offC[bi] + 0x24) += pushz * step;
            pushedOff[bi] = true;
        };
        // path clearing: movers with real velocity, bystanders ahead of them
        for (int mi = 0; mi < nOff; mi++) {
            if (offC[mi] == me->c || offSp[mi] < 8.f) continue;
            float mdx = offVx[mi] / offSp[mi], mdz = offVz[mi] / offSp[mi];
            float mpx = offX[mi], mpz = offZ[mi];
            for (int bi = 0; bi < nOff; bi++) {
                if (bi == mi || offC[bi] == me->c || pushedOff[bi] || offSp[bi] >= 20.f) continue;
                float dx = offX[bi] - mpx, dz = offZ[bi] - mpz;
                float d2 = dx * dx + dz * dz;
                if (d2 > 56.f * 56.f || d2 < 1.f) continue;
                float along = dx * mdx + dz * mdz;
                if (along < 0) continue;   // behind the mover: leave them be
                float sx = dx - mdx * along, sz = dz - mdz * along;
                float sl = sqrtf(sx * sx + sz * sz);
                float pushx, pushz;
                if (sl > 2.f) { pushx = sx / sl; pushz = sz / sl; }
                else {   // dead ahead: sidestep toward the bystander's own side
                    float side = mdz * dx - mdx * dz;
                    float s = side >= 0 ? 1.f : -1.f;
                    pushx = -mdz * s; pushz = mdx * s;
                }
                npcPush(bi, pushx, pushz);
            }
        }
        // doorway clearing: officers approaching a doorway clear the bystanders in it
        if (g_qol.teamYieldDoorways) {
            const Vec<tags::DoorPoint>* doors = tags::Doors();
            if (doors) for (auto& d : *doors) {
                for (int mi = 0; mi < nOff; mi++) {
                    if (offC[mi] == me->c || offSp[mi] < 8.f) continue;
                    float tdx = d.x - offX[mi], tdz = d.z - offZ[mi];
                    float tdl = sqrtf(tdx * tdx + tdz * tdz);
                    if (tdl > 130.f || tdl < 1.f) continue;
                    float mdx = offVx[mi] / offSp[mi], mdz = offVz[mi] / offSp[mi];
                    if ((tdx * mdx + tdz * mdz) / tdl < 0.2f) continue;   // not heading for this door
                    for (int bi = 0; bi < nOff; bi++) {
                        if (bi == mi || offC[bi] == me->c || pushedOff[bi] || offSp[bi] >= 20.f) continue;
                        float dx = offX[bi] - d.x, dz = offZ[bi] - d.z;
                        float d2 = dx * dx + dz * dz;
                        if (d2 > 30.f * 30.f) continue;   // not in the doorway opening
                        float pushx, pushz;
                        if (d2 >= 16.f) { float ol = sqrtf(d2); pushx = dx / ol; pushz = dz / ol; }   // radially out
                        else {   // centred: sidestep like the dead-ahead path case
                            float side = mdz * (offX[bi] - offX[mi]) - mdx * (offZ[bi] - offZ[mi]);
                            float s = side >= 0 ? 1.f : -1.f;
                            pushx = -mdz * s; pushz = mdx * s;
                        }
                        npcPush(bi, pushx, pushz);
                    }
                }
            }
        }
    }
}

// Replaces "mov edx,[ecx]; call [edx+0x60]" in the game's HUD loop (ecx = HUD element)
static void __fastcall HudDrawElement(void* elem) {
    // the 3D world of this frame is finished: ambient occlusion goes on before the HUD
    // the 3D world of this frame is finished: ambient occlusion goes on before the HUD
    if (g_cfg.ambientOcclusion) {
        uint8_t* r = QolRenderer();
        if (r && Readable(r, 0x54)) {
            float kx = *(float*)(r + 0x4c), ky = *(float*)(r + 0x50), cx = *(float*)(r + 0x44), cy = *(float*)(r + 0x48);
            if (kx > 10 && kx < 1e5f && ky > 10 && ky < 1e5f && cx > 0 && cx < 1e5f && cy > 0 && cy < 1e5f) (g_qolApi ? g_qolApi->setProjection(kx, ky, cx, cy) : (void)0);
        }
        if (g_qolApi) g_qolApi->applyAO();
    }
    if (elem && Readable(elem, 0x40)) {
        void* root = *(void**)((uint8_t*)elem + 0x3c);
        if (root && Readable(root, 0x3c)) HooksNoteHudRoot(root);
    }
    ctx::OnHudElement(elem);
    typedef void(__thiscall * DrawFn)(void*);
    ((DrawFn)(*(void***)elem)[0x60 / 4])(elem);
    if (ctx::IsMenuElement(elem)) { g_hudFrame = true; g_hudTick = GetTickCount(); }
}

static void InstallHudPatch() {
    uint8_t* t = TestAddr("SWAT3D9_TEST_HUDSITE");
    uintptr_t at = t ? (uintptr_t)t : SWAT_SITE_HUD_DRAW_CALL;
    if (!Readable((void*)at, 5) || memcmp((void*)at, "\x8b\x11\xff\x52\x60", 5)) {
        Log("HUD hook: this swat.exe build is not recognised - command menu, nametags and quick restrain unavailable");
        return;
    }
    uint8_t call[5] = {0xe8};
    int32_t rel = (int32_t)((uintptr_t)&HudDrawElement - (at + 5));
    memcpy(call + 1, &rel, 4);
    if (WriteCode(at, call, 5)) Log("HUD hook installed");
}

// Speech: while the command menu hops between menu levels the officers would announce every
// level ("Element", "Report"...). The game's speech routine is skipped for a moment.
static volatile DWORD g_muteUntil;
void SpeechMute(int ms) { g_muteUntil = ms > 0 ? GetTickCount() + ms : 0; }
extern "C" int __cdecl QolSpeechMuted() { DWORD u = g_muteUntil; return u && (int)(u - GetTickCount()) > 0; }

// World trace (FUN_0046f8b0, same fn/verify as quickcuff LOS): result[4] = hit distance (1e8 = clear).
static bool TraceBlocked(const float* from, const float* to, void* ignore) {
    static uintptr_t fn = 0;
    static bool tried = false;
    if (!tried) {
        tried = true;
        uint8_t* t = TestAddr("SWAT3D9_TEST_TRACE");
        if (t) fn = (uintptr_t)t;
        else if (Readable((void*)SWAT_FN_WORLD_TRACE, 6) && !memcmp((void*)SWAT_FN_WORLD_TRACE, "\x81\xec\x88\x00\x00\x00", 6)) fn = SWAT_FN_WORLD_TRACE;
    }
    if (!fn) return false;
    float res[16] = {};
    res[4] = 1e8f;
    typedef void(__cdecl * TraceFn)(float*, float*, float*, void*, int, int);
    ((TraceFn)fn)(res, (float*)from, (float*)to, ignore, 0x10088, 0);
    float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
    float want = sqrtf(dx * dx + dy * dy + dz * dz);
    bool blocked = res[4] < want - 12.f;
    LogV(2, "speech trace: res4=%.1f want=%.1f blocked=%d", res[4], want, blocked ? 1 : 0);
    return blocked;
}

// Speech occlusion factor for the SWAT_FN_SPEECH_WRAPPER wrapper: 0 when muted (existing menu-chatter
// mute), else [Audio] OcclusionPercent when a direct voice is walled off from the player,
// else 1. The talker is a scanned Char: arg0 is the talker's name - its Char sits at
// namePtr-0xb44 (the game's Char name field), or matches a scanned entity name. Team/radio
// lines (static talker strings like RED_TEAM) match no Char and are never occluded -
// radio bypasses walls by design.
extern "C" float __cdecl QoLSpeechFactor(void* thiz, uint32_t* a) {
    (void)thiz;
    if (!g_cfg.gameFixes || !g_cfg.gameplay) return 1.f;
    if (QolSpeechMuted()) return 0.f;
    static int occOn = IniIntL("Gameplay.Speech", "Occlusion", 1, "Audio");
    static int occPct = IniIntL("Gameplay.Speech", "OcclusionPercent", 35, "Audio");
    if (!occOn || !a) return 1.f;
    if (!HudSeenRecently()) { LogV(2, "speech factor: HUD stale - treating as not in mission"); return 1.f; }   // session data may be in flux while loading
    const char* namePtr = (const char*)(uintptr_t)a[0];
    if (!namePtr || (uintptr_t)namePtr < 0x100000 || !Readable(namePtr, 1)) return 1.f;
    const Vec<tags::CharView>* cs0 = tags::Chars(nullptr);
    if (!cs0) return 1.f;
    const tags::CharView* me = nullptr; float best = 1e9f;
    for (auto& v : *cs0) if (v.kind == 1 && v.dist < best) { best = v.dist; me = &v; }
    if (!me || best > 150 || !Readable(me->c, 0x28)) { LogV(2, "speech factor: no player char (nearest officer dist %.0f)", best); return 1.f; }
    const tags::CharView* talker = nullptr;
    uint8_t* cand = (uint8_t*)(uintptr_t)namePtr - 0xb44;
    for (auto& v : *cs0) if ((uint8_t*)v.c == cand) { talker = &v; break; }
    if (!talker) {
        char talk[40]; int i = 0;
        while (i < 39 && Readable(namePtr + i, 1)) { char ch = namePtr[i]; if (ch < 0x20 || ch >= 0x7f) break; talk[i++] = ch; }
        talk[i] = 0;
        if (i >= 2) for (auto& v : *cs0) if (v.name[0] && !strcmp(v.name, talk)) {
            talker = &v;
            static char seen[8][40]; static int nseen;   // log each talker once (name match is the norm)
            bool logged = false;
            for (int k = 0; k < nseen; k++) if (!strcmp(seen[k], talk)) logged = true;
            if (!logged) { strncpy(seen[nseen & 7], talk, 39); nseen++; LogV(2, "speech occlusion: talker '%s' matched by entity name (not +0xb44)", talk); }
            break;
        }
        if (!talker) LogV(2, "speech factor: talker '%s' is not a scanned char (radio line?)", talk);
    }
    if (!talker || talker->c == me->c || !Readable(talker->c, 0x28)) return 1.f;
    float from[3] = { *(float*)(me->c + 0x1c), *(float*)(me->c + 0x20) + me->eye, *(float*)(me->c + 0x24) };
    float to[3] = { *(float*)(talker->c + 0x1c), *(float*)(talker->c + 0x20) + talker->eye * 0.6f, *(float*)(talker->c + 0x24) };
    float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
    float d2 = dx * dx + dy * dy + dz * dz;
    if (d2 < 24.f * 24.f) { LogV(2, "speech factor: talker '%s' too close (%.0f) - no trace", talker->name, sqrtf(d2 < 0 ? 0 : d2)); return 1.f; }
    if (!(d2 < 5000.f * 5000.f)) { LogV(2, "speech factor: talker '%s' insane distance - no trace", talker->name); return 1.f; }   // NaN/inf/huge
    bool blocked = TraceBlocked(from, to, me->c);
    LogV(2, "speech occlusion: talker '%s' dist %.0f blocked=%d", talker->name, sqrtf(d2), blocked ? 1 : 0);
    if (!blocked) return 1.f;
    float f = occPct / 100.f;
    if (f != 1.f) LogV(1, "speech occlusion: direct voice scaled x%.2f (%s)", f, talker->name);
    return f;
}

// Occluded-call state for the trampoline stub below. Kept in QoL globals (not on the
// stack - the game body's callees stack below its frame and would overwrite stack
// slots): one slot per nesting depth, claimed by QoLSpeechPrep, released by the
// continuation. Single-threaded game, speech cannot nest absurdly; depth >= 16
// degrades to the normal path.
extern "C" float g_spFactor[16] = {};
extern "C" void* g_spCaller[16] = {};
extern "C" int g_spDepth = 0;

// Decide the path for one speech call and, when occluded, claim a depth slot.
extern "C" float __cdecl QoLSpeechPrep(void* thiz, uint32_t* a, void* callerRet) {
    float f = QoLSpeechFactor(thiz, a);
    if (f == 0.f || f == 1.f) return f;
    int d = g_spDepth;
    if (d >= 16) return 1.f;
    g_spFactor[d] = f;
    g_spCaller[d] = callerRet;
    g_spDepth = d + 1;
    LogV(2, "speech prep: occluded factor %.2f depth=%d", f, d + 1);
    return f;
}

// Stub behind the SWAT_FN_SPEECH_WRAPPER hook (trampoline design; entry esp=S, [S]=caller return,
// args at S+4.., ecx=this). Paths:
//  - muted (factor 0.0): return 0 gain without calling the game (old menu-chatter mute).
//  - normal (factor 1.0): jump into the game body at +6 exactly as the pre-occlusion hook did.
//  - occluded: swap [S] to the continuation and jump to the body entry; on its ret the
//    continuation multiplies ST0 (the gain) by the factor in place and jumps to the real
//    caller. The body runs with stock entry conditions and any x87 state it leaves is
//    passed through untouched, unlike calling through a thunk. (A thunk build crashed
//    after repeated occluded lines - fault in unknown module - hence this design.)
extern "C" void QolSpeechStub();
asm(".text\n"
    ".globl _QolSpeechStub\n"
    "_QolSpeechStub:\n"
    "  push %ecx\n"                    // save this at [S-4]
    "  push 4(%esp)\n"                 // arg3: caller return ([S]) (esp=S-8 here)
    "  lea 12(%esp), %eax\n"           // &a0 = S+4 (esp=S-12 here)
    "  push %eax\n"                    // arg2: args
    "  push 8(%esp)\n"                 // arg1: saved this (esp=S-16 here)
    "  call _QoLSpeechPrep\n"
    "  add $12, %esp\n"                // esp=S-4
    "  sub $4, %esp\n"                 // esp=S-8: factor temp slot on top
    "  fstps (%esp)\n"
    "  mov (%esp), %eax\n"
    "  test %eax, %eax\n"              // 0.0f?
    "  jz QoLSpeechMute\n"
    "  cmp $0x3f800000, %eax\n"        // 1.0f?
    "  je QoLSpeechNormal\n"
    "  movl $QoLSpeechCont, 8(%esp)\n" // [S] = continuation (esp=S-8 here)
    "  mov 4(%esp), %ecx\n"            // this
    "  add $8, %esp\n"                 // esp=S: patch return slot, emulate prologue, enter body at +6
    "  sub $0xa8, %esp\n"
    "  mov $0x603326, %eax\n"          // NOT 0x603320: that is the hook (would re-enter the stub)
    "  jmp *%eax\n"
    "QoLSpeechMute:\n"
    "  fldz\n"
    "  add $8, %esp\n"
    "  ret $0x24\n"
    "QoLSpeechNormal:\n"
    "  mov 4(%esp), %ecx\n"            // this
    "  add $8, %esp\n"                 // esp=S: jump into the game body (old trick)
    "  sub $0xa8, %esp\n"
    "  push $0x603326\n"
    "  ret\n"
    "QoLSpeechCont:\n"                 // esp=S+40 here, ST0 = game gain
    "  mov _g_spDepth, %ecx\n"
    "  dec %ecx\n"
    "  mov %ecx, _g_spDepth\n"
    "  lea _g_spFactor, %eax\n"
    "  fmuls (%eax,%ecx,4)\n"
    "  lea _g_spCaller, %eax\n"
    "  mov (%eax,%ecx,4), %ecx\n"
    "  jmp *%ecx\n");

static void InstallSpeechMute() {
    const uintptr_t at = SWAT_FN_SPEECH_WRAPPER;
    if (TestAddr("SWAT3D9_TEST_SPEECH") || !Readable((void*)at, 6) || memcmp((void*)at, "\x81\xec\xa8\x00\x00\x00", 6)) {
        Log("speech mute/occlusion: this swat.exe build is not recognised - menu navigation stays audible");
        return;
    }
    uint8_t jmp[6] = {0xe9, 0, 0, 0, 0, 0x90};
    int32_t rel = (int32_t)((uintptr_t)&QolSpeechStub - (at + 5));
    memcpy(jmp + 1, &rel, 4);
    if (WriteCode(at, jmp, 6)) Log("speech mute/occlusion installed");
}

// ---- overlay text and pictures ------------------------------------------------------------
void VirtToOut(double vx, double vy, int* ox, int* oy) {
    double scale = 1, offX = 0, offY = 0;
    if (g_qolApi) g_qolApi->getMapping(&scale, &offX, &offY);
    if (!scale) scale = 1;
    *ox = (int)floor(offX + vx * scale + 0.5);
    *oy = (int)floor(offY + vy * scale + 0.5);
}

struct Sprite { char text[64]; COLORREF color; int h; void* tex; int w, th; DWORD used; };
static Sprite g_sprites[64];

static HFONT FontFor(int h) {
    static struct { int h; HFONT f; } cache[8];
    static int next;
    for (auto& c : cache) if (c.f && c.h == h) return c.f;
    auto& c = cache[next++ & 7];
    if (c.f) DeleteObject(c.f);
    c.h = h;
    c.f = CreateFontA(-h, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Tahoma");
    return c.f;
}

// White text on black into a DIB: returns the coverage (0..255) per pixel
static bool RenderMask(HDC dc, uint32_t* bits, int w, int h, const char* s, int o, bool outline) {
    memset(bits, 0, (size_t)w * h * 4);
    GdiFlush();
    SetTextColor(dc, 0xffffff);
    int n = (int)strlen(s);
    if (outline) {
        for (int dy = -o; dy <= o; dy++) for (int dx = -o; dx <= o; dx++) if (dx || dy) TextOutA(dc, o + dx, o + dy, s, n);
    } else TextOutA(dc, o, o, s, n);
    GdiFlush();
    return true;
}

static Sprite* MakeSprite(const char* text, COLORREF color, int h) {
    DWORD now = GetTickCount();
    Sprite* slot = nullptr;
    for (auto& s : g_sprites)
        if (s.tex && s.color == color && s.h == h && !strcmp(s.text, text)) { s.used = now; return &s; }
    for (auto& s : g_sprites) if (!s.tex) { slot = &s; break; }
    if (!slot) {                                   // reuse the least recently used one
        slot = &g_sprites[0];
        for (auto& s : g_sprites) if (now - s.used > now - slot->used) slot = &s;
        if (g_qolApi) g_qolApi->texDestroy(slot->tex); slot->tex = nullptr;
    }
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ oldF = SelectObject(dc, FontFor(h));
    SetBkMode(dc, TRANSPARENT);
    SIZE sz; GetTextExtentPoint32A(dc, text, (int)strlen(text), &sz);
    int o = h >= 24 ? 2 : 1;
    int w = sz.cx + 2 * o + 2, th = sz.cy + 2 * o;
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -th;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    uint32_t* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
    Sprite* result = nullptr;
    if (bmp && bits) {
        HGDIOBJ oldB = SelectObject(dc, bmp);
        Vec<uint8_t> outline; outline.resize(w * th);
        RenderMask(dc, bits, w, th, text, o, true);
        for (int i = 0; i < w * th; i++) outline[i] = (uint8_t)(bits[i] & 255);
        RenderMask(dc, bits, w, th, text, o, false);
        Vec<uint32_t> px; px.resize(w * th);
        uint32_t cr = GetRValue(color), cg = GetGValue(color), cb = GetBValue(color);
        for (int i = 0; i < w * th; i++) {
            uint32_t a = bits[i] & 255;                      // text coverage
            uint32_t ao = outline[i] * 220 / 255;            // dark outline, slightly see-through
            uint32_t alpha = a + ao * (255 - a) / 255;
            px[i] = (alpha << 24) | ((cr * a / 255) << 16) | ((cg * a / 255) << 8) | (cb * a / 255);
        }
        SelectObject(dc, oldB);
        void* t = g_qolApi ? g_qolApi->texCreate(w, th, 0) : nullptr;
        if (t) {
            g_qolApi->texUpload(t, px.p, w * 4);
            lstrcpynA(slot->text, text, sizeof(slot->text));
            slot->color = color; slot->h = h; slot->tex = t; slot->w = w; slot->th = th; slot->used = now;
            result = slot;
        }
        DeleteObject(bmp);
    }
    SelectObject(dc, oldF);
    DeleteDC(dc);
    return result;
}

void OverlayText(const char* text, COLORREF color, int h, int x, int y, int align) {
    if (!text || !*text || !g_qolApi) return;
    Sprite* s = MakeSprite(text, color, h);
    if (!s) return;
    int x0 = x - s->w / 2, y0 = align == 0 ? y - s->th : y - s->th / 2;
    g_qolApi->overlayAdd(s->tex, x0, y0, s->w, s->th);
}

void OverlayImage(const uint32_t* px, int w, int h, int x, int y) {
    if (!g_qolApi) return;
    static void* tex; static int tw, th;
    if (!tex || tw != w || th != h) {
        if (tex) g_qolApi->texDestroy(tex);
        tex = g_qolApi->texCreate(w, h, 0); tw = w; th = h;
        if (!px) return;                              // nothing to fill it with yet
    }
    if (px && tex) g_qolApi->texUpload(tex, px, w * 4);
    if (tex) g_qolApi->overlayAdd(tex, x, y, w, h);
}

void OverlayImageTo(const uint32_t* px, int tw2, int th2, int dx, int dy, int dw, int dh, bool upload) {
    if (!g_qolApi) return;
    static void* tex; static int cw, ch;
    if (!tex || cw != tw2 || ch != th2) {
        if (tex) g_qolApi->texDestroy(tex);
        tex = g_qolApi->texCreate(tw2, th2, 0); cw = tw2; ch = th2;
        if (!px) return;
    }
    if (px && tex && upload) g_qolApi->texUpload(tex, px, tw2 * 4);
    if (tex) g_qolApi->overlayAdd(tex, dx, dy, dw, dh);   // destination size: the backend stretches
}

// ---- per frame ----------------------------------------------------------------------------
static void OnPresent() {
    bool hud = g_hudFrame;
    g_hudFrame = false;
    {   // projection in renderer pixels - needed before the opaque/translucent split of the next frame
        uint8_t* r = QolRenderer();
        if (r && Readable(r, 0x54)) {
            float kx = *(float*)(r + 0x4c), ky = *(float*)(r + 0x50), cx = *(float*)(r + 0x44), cy = *(float*)(r + 0x48);
            if (kx > 10 && kx < 1e5f && ky > 10 && ky < 1e5f && cx > 0 && cx < 1e5f && cy > 0 && cy < 1e5f) (g_qolApi ? g_qolApi->setProjection(kx, ky, cx, cy) : (void)0);
        }
    }
    if (g_qolApi) g_qolApi->overlayClear();
    tags::NewFrame();
    if (hud && g_cfg.overlays) tags::Draw();
    if (g_cfg.overlays) { ctx::FrameEnd(hud); nativeui::Frame(); cells::Frame(); }
    if (hud && g_cfg.gameplay) qc::Update();
}

// [Arguments] execs + runtime switches. Formerly in the renderer's
// PresentFrame/BeginScene (frontend.cpp); now driven from the present
// callback (one frame later than BeginScene for the flashlight/yield
// feeds below — imperceptible, and the engine collision-resolves nudges
// next frame anyway).
static void QolArgsFrame() {
    uint8_t* eng = QolEngine();
    if (g_cfg.argConsole && eng && Readable(eng, 0x790) && !*(uint32_t*)(eng + 0x78c)) {
        *(uint32_t*)(eng + 0x78c) = 1;   // -console: engine console enabled from startup
        LogOnce("argconsole", "arguments: -console enabled");
    }
    static bool argsDone = false;
    if (!argsDone && g_cfg.gameFixes && eng && Readable(eng, 0x4dc)) {
        argsDone = true;
        if (g_cfg.argSeedSet) {   // -seed: reseed the engine RNG (its srand wrapper); the native switch seeds at ctor end instead
            typedef void(__cdecl * SrandFn)(unsigned);
            ((SrandFn)SWAT_FN_SRAND)(g_cfg.argSeed);
            LogOnce("argseed", "arguments: RNG seeded with %u", g_cfg.argSeed);
        }
        if (g_cfg.argScript[0]) { char cmd[160]; _snprintf(cmd, sizeof(cmd), "run %s", g_cfg.argScript); ConsoleExecCmd(cmd); }
        if (g_cfg.argMap[0]) { char cmd[96]; _snprintf(cmd, sizeof(cmd), "single %s", g_cfg.argMap); ConsoleExecCmd(cmd); }
        if (g_cfg.argHost[0]) { char cmd[96]; _snprintf(cmd, sizeof(cmd), "start host %s", g_cfg.argHost); ConsoleExecCmd(cmd); }
    }
    static bool wasInMis = false;
    bool inMis = InMissionSession();
    if (inMis && !wasInMis && g_cfg.gameFixes) {
        if (g_cfg.argNoAI && eng && Readable(eng, 0x794)) *(int*)(eng + 0x790) = 1;          // -noai (like qol_noai)
        if (g_cfg.argDeathmatch && eng && Readable(eng, 0x798)) *(int*)(eng + 0x794) = 1;   // -deathmatch
        if (g_cfg.argModem > 0 && eng && Readable(eng, 0x7a4)) *(int*)(eng + 0x7a0) = g_cfg.argModem;   // -modem (like qol_modem)
        if (g_cfg.argWonUnreliable && Readable((void*)SWAT_G_WON_UNRELIABLE, 4)) *(int*)SWAT_G_WON_UNRELIABLE = 1;     // -wonunreliable (like qol_wonunreliable)
        if (g_cfg.argPtFile[0]) { char cmd[160]; _snprintf(cmd, sizeof(cmd), "ptfile %s", g_cfg.argPtFile); ConsoleExecCmd(cmd); }
        if (g_cfg.argBlMaps) ConsoleExecCmd("blmaps");
        if (g_cfg.argPaintball) ConsoleExecCmd("paintball");
        if (g_cfg.argHandsUp) ConsoleExecCmd("handsup");
    }
    wasInMis = inMis;
}

void HooksPollKeybinds();   // hooks.cpp

// Registered with the renderer by plugin.cpp (replaces the frontend's
// per-frame calls + be::SetPresentCallback registration in QolInstall).
void QolPresentFrame() {
    static bool s_enhancedDeferred;
    if (!s_enhancedDeferred) { s_enhancedDeferred = true; EnhancedInstallDeferred(); }
    if (g_qolInstalled) OnPresent();
    QolArgsFrame();
    // Flashlight/team-yield/keybind poll run from QolBeginSceneFrame instead:
    // at the menu (no BeginScene) the entity/keymap lists are still being
    // built, and touching them from present corrupts startup intermittently.
}

// Per-3D-scene work (renderer BeginScene callback, API v5): restores the
// ddraw-era timing for these three (they ran from the frontend's
// BeginScene before the ASI split; present-time runs at the menu crash).
void QolBeginSceneFrame() {
    QolFlashlightFrame();
    QolTeamYieldFrame();
    HooksPollKeybinds();
}

static bool FreezeCursor() { return ctx::Active(); }
static void MouseDelta(int dx, int dy) { ctx::OnMouseDelta(dx, dy); }
static bool OnMessage(HWND h, UINT m, WPARAM wp, LPARAM lp, LRESULT* r) {
    *r = 0;
    if (g_cfg.overlays && ctx::OnMessage(h, m, wp, lp)) return true;
    if (g_cfg.gameplay && qc::OnMessage(h, m, wp, lp)) return true;
    return false;
}

static int KeySetting(const char* key, const char* def) {
    char buf[64]; IniStrL("Overlays.CommandMenu", key, def, buf, sizeof(buf), "Controls");
    return ParseKey(buf);
}

void QolInstall() {
    static bool done;
    if (done) return;
    done = true;
    if (!g_cfg.gameFixes) { Log("QoL overlay/features disabled ([Game] Enabled=0) - no nametags, menus, speech or yield hooks installed"); return; }
    QolConfig& q = g_qol;
    q.menuKey = KeySetting("ContextMenuKey", "RMOUSE");
    q.cycleKey = KeySetting("TeamCycleKey", "XMOUSE");
    q.elementKey = KeySetting("TeamElementKey", "NONE");
    q.redKey = KeySetting("TeamRedKey", "NONE");
    q.blueKey = KeySetting("TeamBlueKey", "NONE");
    q.openAtTeam = IniIntL("Overlays.CommandMenu", "OpenAtSelectedTeam", 1, "Controls");
    q.contextReports = IniIntL("Overlays.CommandMenu", "ContextReports", 1, "Controls");
    q.dynamicStack = IniIntL("Overlays.CommandMenu", "DynamicStack", 1, "Controls");
    q.menuSize = IniIntL("Overlays.CommandMenu", "MenuSize", 70, "Controls");
    if (q.menuSize < 40) q.menuSize = 40; if (q.menuSize > 200) q.menuSize = 200;
    q.tagsOn = IniIntL("Overlays.Nametags", "Show", 1, "Nametags");
    q.tagsMaxDist = IniIntL("Overlays.Nametags", "MaxDistance", 1500, "Nametags");
    q.tagsTextSize = IniIntL("Overlays.Nametags", "TextSize", 0, "Nametags");
    q.tagsStates = IniIntL("Overlays.Nametags", "States", 1, "Nametags");
    q.tagsNonOfficers = IniIntL("Overlays.Nametags", "NonOfficers", 0, "Nametags");
    q.qcOn = IniIntL("Gameplay.QuickRestrain", "Enabled", 1, "QuickRestrain");
    q.teamYield = IniIntL("Gameplay.TeamYield", "Enabled", 0, "TeamYield");
    q.teamYieldDoorways = IniIntL("Gameplay.TeamYield", "Doorways", 1, "TeamYield");
    q.teamYieldNpcs = IniIntL("Gameplay.TeamYield", "Npcs", 1, "TeamYield");
    q.qcReach = IniIntL("Gameplay.QuickRestrain", "Reach", 80, "QuickRestrain");
    if (!g_cfg.overlays) q.tagsOn = 0;                                  // category gates (runtime settings above stay as configured)
    if (!g_cfg.gameplay) { q.qcOn = 0; q.teamYield = 0; }
    if (g_cfg.overlays || g_cfg.gameplay) InstallHudPatch();
    if (g_cfg.gameplay) InstallSpeechMute();
    if (g_cfg.overlays) ctx::Init();
    if (g_cfg.gameplay) qc::Init();
    Log("nametags: %s (max distance %d, text size %d)", q.tagsOn ? "on" : "off", q.tagsMaxDist, q.tagsTextSize);
    HookCallbacks cb;
    cb.freezeCursor = FreezeCursor;
    cb.mouseDelta = MouseDelta;
    cb.onMessage = OnMessage;
    HooksSetCallbacks(cb);
    g_qolInstalled = true;   // present callback is registered by plugin.cpp (QolPresentFrame)
}
