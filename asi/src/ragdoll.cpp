// Ragdoll glue (formerly the dsound.dll stand-in's main.cpp, minus the
// DirectSound pass-through): reads swat3ragdoll.ini, verifies the exe
// code it hooks, and installs the skin-update detour. The bullet-hit
// hook is installed by gamefix.cpp's merged PatchHitHooks (it shares
// the entry with the blood-wall-splatter cave); RagdollInstallHitDetour
// is the standalone fallback used when blood-wall is off.
#include "symbols.h"
#include "rag.h"
#include <stdio.h>

RagConfig g_rc;
uintptr_t g_fnIsClass = SWAT_FN_IS_KIND_OF, g_fnFk = SWAT_FN_SKELETON_FK, g_fnTrace = SWAT_FN_WORLD_TRACE;
static bool g_ragActive;
static uintptr_t g_hitAddr = SWAT_FN_BULLET_HIT_HANDLER;

uintptr_t TestAddr(const char* env, uintptr_t def) {
    char buf[32];
    if (GetEnvironmentVariableA(env, buf, sizeof(buf))) { uintptr_t v = strtoul(buf, nullptr, 16); if (v) return v; }
    return def;
}

// ---- hooks --------------------------------------------------------------------------------
extern "C" void* g_skinBack;   // copy of the replaced instructions + jump back
extern "C" void* g_hitBack;
void* g_skinBack;
void* g_hitBack;
uintptr_t g_ragCaller;   // return address of the current SKIN_UPDATE call (diagnostics)
extern "C" void RagSkinStub();
extern "C" void RagHitStub();
asm(".text\n"
    ".globl _RagSkinStub\n"
    "_RagSkinStub:\n"            // ecx = skin instance
    "  mov 0(%esp), %eax\n"
    "  mov %eax, _g_ragCaller\n"
    "  push %ecx\n"
    "  push %ecx\n"
    "  call _RagOnSkin\n"
    "  add $4, %esp\n"
    "  pop %ecx\n"
    "  test %eax, %eax\n"
    "  jz 1f\n"
    "  jmp *_g_skinBack\n"
    "1: ret $4\n"               // SKIN_UPDATE is `ret 4`: skip the body, pop its argument
    ".globl _RagHitStub\n"
    "_RagHitStub:\n"             // ecx = bullet record, stack: character, flag, wound x, y, z
    "  push %ecx\n"
    "  lea 8(%esp), %eax\n"
    "  push %eax\n"
    "  push %ecx\n"
    "  call _RagOnHit\n"
    "  add $8, %esp\n"
    "  pop %ecx\n"
    "  jmp *_g_hitBack\n");

// Put a jump to `stub` over the first n bytes at `at` (whole instructions), keeping a copy of
// them followed by a jump back.
static bool Detour(uintptr_t at, int n, void* stub, void** back) {
    uint8_t* tramp = (uint8_t*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return false;
    memcpy(tramp, (void*)at, n);
    tramp[n] = 0xe9;
    *(int32_t*)(tramp + n + 1) = (int32_t)(at + n - ((uintptr_t)tramp + n + 5));
    DWORD old;
    if (!VirtualProtect((void*)at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    *back = tramp;
    uint8_t* p = (uint8_t*)at;
    // Payload first, opcode last (atomic single-byte write; see gamefix Patch).
    *(int32_t*)(p + 1) = (int32_t)((uintptr_t)stub - (at + 5));
    for (int i = 5; i < n; i++) p[i] = 0x90;
    __asm__ volatile("" ::: "memory");
    p[0] = 0xe9;
    VirtualProtect((void*)at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)at, n);
    return true;
}

static float IniFloat(const char* ini, const char* key, const char* def, float lo, float hi) {
    char buf[32];
    GetPrivateProfileStringA("Ragdoll", key, def, buf, sizeof(buf), ini);
    float v = (float)atof(buf);
    return v < lo ? lo : v > hi ? hi : v;
}

static bool Matches(uintptr_t at, const char* bytes, int n) { return Readable((void*)at, n) && !memcmp((void*)at, bytes, n); }

void RagdollInit() {
    char path[MAX_PATH];
    _snprintf(path, MAX_PATH, "%sswat3ragdoll.ini", g_dir); path[MAX_PATH - 1] = 0;
    g_rc.enabled = GetPrivateProfileIntA("Ragdoll", "Enabled", 1, path);
    g_rc.delay = IniFloat(path, "Delay", "0.15", 0, 10);
    g_rc.gravity = IniFloat(path, "Gravity", "1.0", 0, 3);
    g_rc.friction = IniFloat(path, "Friction", "0.6", 0, 1);
    g_rc.includeDowned = GetPrivateProfileIntA("Ragdoll", "IncludeDowned", 0, path);
    g_rc.bulletPush = IniFloat(path, "BulletPush", "1.0", 0, 10);
    g_rc.alreadyLying = GetPrivateProfileIntA("Ragdoll", "AlreadyLying", 0, path);
    g_rc.stumble = IniFloat(path, "Stumble", "1.0", 0, 3);
    g_rc.finalLimits = GetPrivateProfileIntA("Ragdoll", "FinalLimits", 1, path);
    g_rc.interBody = GetPrivateProfileIntA("Ragdoll", "InterBody", 1, path);
    g_rc.extraBones = GetPrivateProfileIntA("Ragdoll", "ExtraBones", 1, path);
    g_rc.sampledLimits = GetPrivateProfileIntA("Ragdoll", "SampledLimits", 1, path);
    g_rc.twistClamp = GetPrivateProfileIntA("Ragdoll", "TwistClamp", 1, path);
    g_rc.rigidJoints = GetPrivateProfileIntA("Ragdoll", "RigidJoints", 0, path);
    g_rc.settleCapture = GetPrivateProfileIntA("Ragdoll", "SettleCapture", 1, path);
    g_rc.captureVelocity = IniFloat(path, "CaptureVelocity", "0.5", 0, 1);
    g_rc.hybridDelay = IniFloat(path, "HybridDelay", "1.2", 0, 10);
    { char tb[32]; GetPrivateProfileStringA("Ragdoll", "TraceMask", "21009a", tb, sizeof(tb), path); g_rc.traceMask = (int)strtoul(tb, nullptr, 16); }
    g_rc.capsuleCollide = GetPrivateProfileIntA("Ragdoll", "CapsuleCollision", 1, path);
    g_rc.angularDamp = GetPrivateProfileIntA("Ragdoll", "AngularDamping", 0, path);
    if (g_rc.angularDamp < 0) g_rc.angularDamp = 0; if (g_rc.angularDamp > 90) g_rc.angularDamp = 90;
    Log("ragdoll: %s (ASI build)", RAGDOLL_VERSION);
    if (!g_rc.enabled) { Log("ragdoll: disabled in swat3ragdoll.ini"); return; }

    g_fnIsClass = TestAddr("RAG_TEST_ISCLASS", g_fnIsClass);
    g_fnFk = TestAddr("RAG_TEST_FK", g_fnFk);
    g_fnTrace = TestAddr("RAG_TEST_TRACE", g_fnTrace);
    uintptr_t skin = TestAddr("RAG_TEST_SKINFN", SWAT_FN_SKIN_UPDATE);
    g_hitAddr = TestAddr("RAG_TEST_HITFN", SWAT_FN_BULLET_HIT_HANDLER);
    // Leftover dsound.dll from before phase 3? Its detour is still on the
    // skin entry - stay inactive (it keeps doing ragdoll) and say so.
    if (Readable((void*)skin, 1) && *(uint8_t*)skin == 0xe9) {
        Log("ragdoll: the OLD dsound.dll ragdoll is still installed (skin entry already hooked) - delete dsound.dll from the game folder; ASI ragdoll stays inactive");
        return;
    }
    bool known = Matches(skin, "\x83\xec\x34\x56\x8b\x74\x24\x3c", 8) &&
                 (g_fnIsClass != SWAT_FN_IS_KIND_OF || Matches(g_fnIsClass, "\x8b\x01\x56\x57", 4)) &&
                 (g_fnFk != SWAT_FN_SKELETON_FK || Matches(g_fnFk, "\x64\xa1\x00\x00\x00\x00\x6a\xff", 8)) &&
                 (g_fnTrace != SWAT_FN_WORLD_TRACE || Matches(g_fnTrace, "\x81\xec\x88\x00\x00\x00", 6));
    if (!known) { Log("ragdoll: this is not a SWAT 3 exe this build knows (code at %p differs) - ragdoll inactive", (void*)skin); return; }
    if (!Detour(skin, 8, (void*)RagSkinStub, &g_skinBack)) { Log("ragdoll: could not hook the skin update"); return; }
    g_ragActive = true;
    Log("ragdoll: hook installed: delay %.2f s, gravity %.2f, friction %.2f, stumble %.1f%s", g_rc.delay, g_rc.gravity, g_rc.friction, g_rc.stumble,
        g_rc.includeDowned ? ", downed characters too" : "");
    Log("ragdoll: stages extraBones=%d sampledLimits=%d twistClamp=%d finalLimits=%d interBody=%d rigidJoints=%d settleCapture=%d captureVelocity=%.2f", g_rc.extraBones, g_rc.sampledLimits, g_rc.twistClamp, g_rc.finalLimits, g_rc.interBody, g_rc.rigidJoints, g_rc.settleCapture, g_rc.captureVelocity);
    if (g_rc.bulletPush <= 0) Log("ragdoll: bullet push off (BulletPush=0) - bodies will not react to being shot");
    // (the bullet-hit hook itself is installed by PatchHitHooks in gamefix.cpp)
}

bool RagdollHitEnabled() { return g_ragActive && g_rc.bulletPush > 0; }

bool RagdollInstallHitDetour() {
    if (!RagdollHitEnabled()) return false;
    if (!Matches(g_hitAddr, "\x6a\xff\x68", 3)) { Log("ragdoll: bullet hit code at %p not recognised - no bullet push", (void*)g_hitAddr); return false; }
    if (!Detour(g_hitAddr, 7, (void*)RagHitStub, &g_hitBack)) { Log("ragdoll: could not hook the bullet hit handler"); return false; }
    Log("ragdoll: bullet push on");
    return true;
}
