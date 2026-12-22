// Enhanced multiplayer same-build check, ported (Enhanced
// enhanced_mod.cpp): a network-only mod marker. When RequireSameBuild=1,
// join requests get a compatibility tag (FNV checksum over the exe + this
// ASI file) and hosts/clients reject peers without a matching tag. No ZIP,
// registry changes or replacement of real mods. The three MSVC naked
// gateways (host Forward, join-result Applies) are GAS stubs here.
// See notes/re/catalog/enhanced-decomp-findings.md "Multiplayer join protocol".
#include "enhanced.h"
#include <stddef.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned int u32;
typedef signed int s32;

struct EnhancedMod {
    int enabled;
    const char* name;
    u8 pad08[16];
    u32 checksum;
};
static EnhancedMod marker = {1, "SwatLastResortASI", {}, 0};
static int s_required = -1;

// Hash the file once, before any network traffic. Read the file rather than
// runtime data, which includes per-process addresses and mutable settings.
static bool HashModule(HMODULE module, u32* result) {
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(module, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    static u8 bytes[16384];
    u32 hash = *result;
    BOOL ok;
    while ((ok = ReadFile(f, bytes, sizeof(bytes), &n, nullptr)) && n)
        for (DWORD i = 0; i < n; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    CloseHandle(f);
    if (!ok) return false;
    *result = hash;
    return true;
}
static HMODULE g_asiModule;
static bool ReadBuild(u32* result) {
    u32 hash = 2166136261u;
    if (!HashModule(nullptr, &hash)) return false;
    if (!HashModule(g_asiModule, &hash)) return false;
    *result = hash ? hash : 1;
    return true;
}
static bool ModCheckRequired() {
    if (s_required >= 0) return s_required != 0;
    s_required = IniIntL("Multiplayer", "RequireSameBuild", 1) != 0;
    if (s_required && !ReadBuild(&marker.checksum))
        Log("modcheck: cannot read build files, refusing multiplayer joins");
    Log("modcheck: RequireSameBuild=%d mod=%s checksum=%x ([Multiplayer])", s_required, marker.name, marker.checksum);
    return s_required != 0;
}

struct EnhancedMessage {
    u8 pad00[16];
    u8* data;
    int length, capacity, growth;
    void Append(const void* src, int n) {
        typedef void*(__cdecl * AllocFn)(uint32_t);
        typedef void(__cdecl * FreeFn)(void*);
        if (length + n > capacity) {
            capacity = length + n + growth;
            u8* next = (u8*)((AllocFn)(uintptr_t)SWAT_FN_EM_ALLOC)(capacity);
            if (data) {
                memcpy(next, data, length);
                ((FreeFn)(uintptr_t)SWAT_FN_EM_FREE)(data);
            }
            data = next;
        }
        memcpy(data + length, src, n);
        length += n;
    }
};

struct EnhancedSources {
    u8 pad00[0x20];
    EnhancedMod** names;
    int nameCount;
    u8 pad28[16];
    EnhancedMod** mods;
    int count;
};

// These three enumerations feed the LAN browser, WON and join reply.
static int __thiscall ModEnabledCount(void* selfPtr) {
    EnhancedSources* self = (EnhancedSources*)selfPtr;
    int total = ModCheckRequired() ? 1 : 0;
    for (int i = 0; i < self->count; ++i) if (self->mods[i]->enabled) ++total;
    return total;
}
static EnhancedMod* __thiscall ModEnabledAt(void* selfPtr, int ordinal) {
    EnhancedSources* self = (EnhancedSources*)selfPtr;
    for (int i = 0; i < self->count; ++i) if (self->mods[i]->enabled && ordinal-- == 0) return self->mods[i];
    return ModCheckRequired() && ordinal == 0 ? &marker : nullptr;
}
static EnhancedMod* __thiscall ModFind(void* selfPtr, const char* name) {
    EnhancedSources* self = (EnhancedSources*)selfPtr;
    if (ModCheckRequired() && !_stricmp(name, marker.name)) return &marker;
    for (int i = 0; i < self->count; ++i)
        if (!_stricmp(self->mods[i]->name ? self->mods[i]->name : "", name)) return self->mods[i];
    return nullptr;
}

struct BuildTag { u32 protocol, checksum; };
static const u32 kProtocol = 0x31524c53u;   // 'SLR1'

// Both join paths append 32-byte names to the 80-byte request. Keep the
// stock count and names intact, then append a separate compatibility tag.
static void __thiscall ModWriteNames(void* selfPtr, EnhancedMessage* out) {
    EnhancedSources* self = (EnhancedSources*)selfPtr;
    typedef void(__cdecl * CopyFn)(char*, const char*, int);
    for (int i = 0; i < self->nameCount; ++i) {
        char name[32] = {0};
        ((CopyFn)(uintptr_t)SWAT_FN_EM_COPY)(name, self->names[i]->name ? self->names[i]->name : "", 32);
        out->Append(name, sizeof(name));
    }
    if (ModCheckRequired()) {
        BuildTag tag = {kProtocol, marker.checksum};
        out->Append(&tag, sizeof(tag));
        Log("modcheck: request names=%d bytes=%d checksum=%x", self->nameCount, out->length, tag.checksum);
    }
}

extern "C" int __cdecl ModCheckBuild(const u8* data, u32 size) {
    if (!ModCheckRequired()) return 1;
    BuildTag tag = {0, 0};
    if (data && size >= 80 + sizeof(tag)) {
        u32 count;
        memcpy(&count, data + 76, 4);
        u32 bytes = size - 80 - (u32)sizeof(tag);
        if (bytes % 32 == 0 && count == bytes / 32)
            memcpy(&tag, data + 80 + bytes, sizeof(tag));
    }
    int ok = tag.protocol == kProtocol && marker.checksum && tag.checksum == marker.checksum;
    Log("modcheck: host %s request bytes=%u peer=%x local=%x",
        ok ? "accepted" : "rejected", size, tag.checksum, marker.checksum);
    return ok;
}

// NetFourthRosterPrompt::Forward. The dispatcher checks the 80-byte minimum
// at 540B54. Length is at ESP+34 there, then three pushes and a call.
// Reject before the original handler allocates a slot or changes the roster.
extern "C" void ModForwardStub();
asm(".text\n"
    ".globl _ModForwardStub\n"
    "_ModForwardStub:\n"
    "  cmpl $0x540b74, (%esp)\n"
    "  jne 1f\n"
    "  movl 0x44(%esp), %eax\n"
    "  pushl %ecx\n"
    "  pushl %eax\n"
    "  pushl 0x0c(%esp)\n"
    "  call _ModCheckBuild\n"
    "  addl $8, %esp\n"
    "  popl %ecx\n"
    "  testl %eax, %eax\n"
    "  je 1f\n"
    "  movl $0x541dc0, %eax\n"
    "  jmp *%eax\n"
    "1: ret $0xc\n");

// The marker is always last in the host reply. Validate it before loading
// the roster and omit it from activation so the game never mounts a fake ZIP.
struct WireMod { char name[32]; u32 checksum; };
static int RealModCount(int count, const char* bytes, u32 packetBytes) {
    if (!ModCheckRequired()) return count;
    if (count > 0 && packetBytes >= 0x42e &&
        (u32)count <= (packetBytes - 0x42e) / sizeof(WireMod)) {
        WireMod last;
        memcpy(&last, bytes + (count - 1) * sizeof(last), sizeof(last));
        if (!memcmp(last.name, marker.name, sizeof("SwatLastResortASI")) &&
            marker.checksum && last.checksum == marker.checksum) {
            Log("modcheck: client accepted checksum=%x real mods=%d", last.checksum, count - 1);
            return count - 1;
        }
    }
    Log("modcheck: client rejected missing or mismatched %s mods=%d", marker.name, count);
    return -1;
}

struct JoinPlayer {
    char pad00[0x18];
    unsigned address, publicAddress;
    void SetLocal(int v) { typedef void(__thiscall * Fn)(void*, int); ((Fn)(uintptr_t)SWAT_FN_JOIN_PLAYER_SET_LOCAL)(this, v); }
};
struct JoinRoster {
    char pad00[0x84];
    int hosting, joined;
    void ReadMission(void* mission, int a, int b) { typedef void(__thiscall * Fn)(void*, void*, int, int); ((Fn)(uintptr_t)SWAT_FN_JOIN_ROSTER_READ_MISSION)(this, mission, a, b); }
    void ApplyModList(int count, void* data, int a, int b) { typedef void(__thiscall * Fn)(void*, int, void*, int, int); ((Fn)(uintptr_t)SWAT_FN_JOIN_ROSTER_APPLY_MOD_LIST)(this, count, data, a, b); }
    void ActivateServerMods() { typedef void(__thiscall * Fn)(void*); ((Fn)(uintptr_t)SWAT_FN_JOIN_ROSTER_ACTIVATE_SERVER_MODS)(this); }
    JoinPlayer* Find(int id) { typedef void*(__thiscall * Fn)(void*, int); return (JoinPlayer*)((Fn)(uintptr_t)SWAT_FN_JOIN_ROSTER_FIND)(this, id); }
};
struct JoinApp { char pad00[0x4dc]; JoinRoster* roster; };
static JoinApp* JoinAppPtr() { return *(JoinApp**)(uintptr_t)SWAT_G_ENGINE; }
static const char* GetLoc(const char* key) {
    typedef const char*(__cdecl * Fn)(const char*, int);
    return ((Fn)(uintptr_t)SWAT_FN_GET_LOC_0042_D830)(key, 0);
}
// The game's join log IS the FatalError fn (SWAT_FN_FATAL_ERROR); our
// diagnostics replacement logs and forwards it like the original.
static void JoinLog(const char* fmt, ...) {
    typedef void(__cdecl * Fn)(int, const char*, ...);
    int* logObj = *(int**)(uintptr_t)SWAT_G_JOIN_LOG;
    // (variadic forward via a tiny local: the only call site passes a plain string)
    ((Fn)(uintptr_t)SWAT_FN_FATAL_ERROR)(logObj ? *logObj : 0, fmt);
}

#pragma pack(push, 1)
struct NetJoinReply {
    int playerId, status;
    char mission[0x422];
    int modCount;
    char modData[1];
};
#pragma pack(pop)

struct JoinControl { char pad00[0x24]; int active; };
struct JoinResultPrompt {
    char pad00[0x90];
    JoinControl* control;
    char pad94[8];
    int pending, address;
    void Complete(const void* result, int size) { typedef void(__thiscall * Fn)(void*, const void*, int); ((Fn)(uintptr_t)SWAT_FN_JOIN_RESULT_PROMPT_COMPLETE)(this, result, size); }
    void Fail(const char* msg) { typedef void(__thiscall * Fn)(void*, const char*); ((Fn)(uintptr_t)SWAT_FN_JOIN_RESULT_PROMPT_FAIL)(this, msg); }
};

static void __fastcall OnlineResult(JoinResultPrompt* prompt, u32 size, NetJoinReply* packet) {
    switch (packet->status) {
    case 0: {
        int real = RealModCount(packet->modCount, packet->modData, size);
        if (real < 0) { prompt->Fail(GetLoc("IncorrectVersion")); return; }
        JoinAppPtr()->roster->ReadMission(packet->mission, -1, -1);
        JoinAppPtr()->roster->ApplyModList(real, packet->modData, 1, 1);
        JoinAppPtr()->roster->hosting = 0;
        JoinAppPtr()->roster->joined = 1;
        JoinAppPtr()->roster->ActivateServerMods();
        JoinPlayer* player = JoinAppPtr()->roster->Find(packet->playerId);
        if (player) player->SetLocal(1);
        int result[2] = {prompt->pending, prompt->address};
        prompt->pending = 0;
        prompt->address = 0;
        prompt->control->active = 0;
        prompt->Complete(result, sizeof(result));
        break;
    }
    case 1: prompt->Fail(GetLoc("GameFull")); break;
    case 2: prompt->Fail(GetLoc("IncorrectVersion")); break;
    case 3: prompt->Fail(GetLoc("IncorrectPassword")); break;
    }
}

static void __fastcall LanResult(JoinResultPrompt* prompt, u32 size, NetJoinReply* packet, int from) {
    if (!prompt->pending) return;
    switch (packet->status) {
    case 0: {
        if (from != prompt->address) return;
        int real = RealModCount(packet->modCount, packet->modData, size);
        if (real < 0) { prompt->Fail(GetLoc("IncorrectVersion")); return; }
        JoinAppPtr()->roster->ReadMission(packet->mission, from, from);
        JoinAppPtr()->roster->ApplyModList(real, packet->modData, 1, 1);
        JoinAppPtr()->roster->hosting = 0;
        JoinAppPtr()->roster->joined = 1;
        JoinAppPtr()->roster->ActivateServerMods();
        JoinPlayer* player = JoinAppPtr()->roster->Find(packet->playerId);
        if (player) {
            player->SetLocal(1);
            char host[256];
            typedef int(__cdecl * HostNameFn)(char*, int);
            typedef int(__cdecl * ResolveFn)(const char*, unsigned*, unsigned*);
            if (!((HostNameFn)(uintptr_t)SWAT_FN_GET_LOCAL_NET_HOST_NAME)(host, sizeof(host)))
                JoinLog("Cannot get computer name");
            unsigned ip, other;
            ((ResolveFn)(uintptr_t)SWAT_FN_RESOLVE_NET_HOST)(host, &ip, &other);
            player->address = ip;
            player->publicAddress = ip;
        }
        prompt->Complete(0, 0);
        break;
    }
    case 1: prompt->Fail(GetLoc("GameFull")); break;
    case 2: prompt->Fail(GetLoc("IncorrectVersion")); break;
    case 3: prompt->Fail(GetLoc("IncorrectPassword")); break;
    }
}

// Preserve the packet length from the sole caller of each result handler
// so the marker read stays within the received payload. ECX is the prompt.
extern "C" void* g_onlineResultPtr = (void*)&OnlineResult;
extern "C" void* g_lanResultPtr = (void*)&LanResult;
extern "C" void ModApplyOnlineStub();
extern "C" void ModApplyLanStub();
asm(".text\n"
    ".globl _ModApplyOnlineStub\n"
    "_ModApplyOnlineStub:\n"
    "  movl 0x1f4(%esp), %edx\n"
    "  jmp *_g_onlineResultPtr\n"
    ".globl _ModApplyLanStub\n"
    "_ModApplyLanStub:\n"
    "  movl %ebp, %edx\n"
    "  jmp *_g_lanResultPtr\n");

void EnhancedInstallModCheck() {
    g_asiModule = GetModuleHandleA("SwatLastResortASI.asi");
    if (!ModCheckRequired()) { Log("modcheck: hooks skipped (RequireSameBuild=0)"); return; }
    static const uint8_t expectCount[5] = {0x8b, 0x51, 0x3c, 0x33, 0xc0};    // @0x4277b0
    static const uint8_t expectAt[5] = {0x8b, 0x51, 0x3c, 0x53, 0x33};       // @0x4277d0
    static const uint8_t expectFind[5] = {0x53, 0x56, 0x57, 0x8b, 0xf9};     // @0x42ac60
    static const uint8_t expectNames[5] = {0x83, 0xec, 0x28, 0x8b, 0x41};    // @0x427810
    static const uint8_t expectForward[5] = {0x8b, 0x44, 0x24, 0x0c, 0x8b};  // @0x548c40
    static const uint8_t expectOnline[5] = {0x83, 0xec, 0x08, 0x56, 0x8b};   // @0x554810
    static const uint8_t expectLan[5] = {0x81, 0xec, 0x08, 0x01, 0x00};      // @0x546210
    int ok = 0;
    ok += EnhancedHookEntry(SWAT_FN_MOD_SOURCES_ENABLED_COUNT, expectCount, (void*)&ModEnabledCount) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_MOD_SOURCES_ENABLED_AT, expectAt, (void*)&ModEnabledAt) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_MOD_SOURCES_FIND, expectFind, (void*)&ModFind) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_MOD_SOURCES_WRITE_NAMES, expectNames, (void*)&ModWriteNames) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_NET_ROSTER_FORWARD, expectForward, (void*)&ModForwardStub) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_JOIN_RESULT_APPLY_ONLINE, expectOnline, (void*)&ModApplyOnlineStub) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_JOIN_RESULT_APPLY_LAN, expectLan, (void*)&ModApplyLanStub) ? 1 : 0;
    Log("modcheck: %d/7 hooks installed (ship the identical SwatLastResortASI.asi to every PC)", ok);
}
