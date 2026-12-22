// Enhanced manual mode, ported (Enhanced manual_mode.cpp): keep the
// selected team mode (Stealth) authoritative in modes that have a Stealth
// choice; automatic switches to Dynamic (alert event, alert timer, cover
// orders) are blocked while the leader selected Stealth. Struct layouts
// and logic from the Enhanced decompile — see
// notes/re/catalog/enhanced-decomp-findings.md "Team modes".
#include "enhanced.h"
#include <stddef.h>
#include <string.h>
#include <mmsystem.h>   // timeGetTime

typedef unsigned char u8;
typedef signed char s8;
typedef signed int s32;
typedef float f32;

static int s_manualMode = -1;
bool ManualModeEnabled() {
    if (s_manualMode < 0) {
        s_manualMode = IniIntL("Gameplay.ManualMode", "Enabled", 1) != 0;
        Log("manual mode: %s ([Gameplay.ManualMode] Enabled)", s_manualMode ? "on" : "off");
    }
    return s_manualMode != 0;
}

// The stock 0x42e340 predicate checks game kinds 0 and 2, not network status.
static bool ModeSelectable() {
    typedef int(__cdecl * ModeSelFn)();
    return ((ModeSelFn)(uintptr_t)SWAT_FN_MODE_SELECTABLE)() != 0;
}
static float ModeDelay() { return *(const float*)(uintptr_t)SWAT_G_MODE_DELAY; }

enum ModeReason { MODE_EVENT, MODE_COVER, MODE_DELAY };
static DWORD lastReport[2][3];
static unsigned skipped[2][3];
static void Blocked(int side, ModeReason reason) {
    DWORD now = timeGetTime();
    DWORD& last = lastReport[side][reason];
    unsigned& repeats = skipped[side][reason];
    if (last && now - last < 5000) { ++repeats; return; }
    const char* source = reason == MODE_EVENT ? "AI alert" : reason == MODE_COVER ? "cover order" : "alert timer";
    Log("manual mode: team=%d blocked automatic Dynamic source=%s repeats=%u", side, source, repeats);
    last = now ? now : 1;
    repeats = 0;
}

// Used by enhanced_manual_cover.cpp: cover orders must not flip the mode.
bool PatchBlockCoverMode(int side, bool dynamic) {
    if (!ManualModeEnabled() || dynamic || !ModeSelectable()) return false;
    Blocked(side, MODE_COVER);
    return true;
}

struct ModeSlot {
    u8 pad00[4];
    int link;
    u8 pad08[8];
    u8 value;
    u8 pad11[3];
    void Set(u8 mode) {
        if (link) ((void(__thiscall*)(void*))(uintptr_t)SWAT_FN_MODE_SLOT_UNLINK)(this);
        value = mode;
    }
};
struct ModePair { ModeSlot selected, effective; };
struct ModePanel {
    u8 pad00[0x324];
    ModeSlot order[2][3];
    u8 pad39c[0x51c - 0x39c];
    ModePair teams[2];
};
static_assert(offsetof(ModePanel, teams) == 0x51c, "ModePanel.teams offset");
static_assert(sizeof(ModePair) == 0x28, "ModePair size");

// OfcLinkTable::ReleaseSide publishes Dynamic immediately and replaces
// pending Stealth orders. Guard both effects before the HUD can echo the
// change into the leader's selection. Leave the alert itself to the caller.
static void __thiscall ManualReleaseSide(void* selfPtr, int side) {
    ModePanel* self = (ModePanel*)selfPtr;
    if (ManualModeEnabled()) {
        side = side != 0;
        if (!self->teams[side].selected.value && ModeSelectable()) {
            Blocked(side, MODE_EVENT);
            return;
        }
    }
    self->teams[side].effective.Set(1);
    for (int i = 0; i < 3; ++i) {
        ModeSlot& slot = self->order[side][i];
        if (slot.value >= 28 && slot.value <= 31) slot.Set(1);
    }
}

struct ModeActor {
    u8 pad00[0x278];
    u8 alive;
    u8 pad279[0xdf0 - 0x279];
    u8 team;
};
struct ModeLeader {
    u8 pad00[4];
    ModeActor* actor;
};
static bool LeaderLiveTeam1(ModeLeader* l) { typedef int(__thiscall * Fn)(void*); return ((Fn)(uintptr_t)SWAT_FN_MODE_LEADER_LIVE_TEAM1)(l) != 0; }
static bool LeaderCanHear(ModeLeader* l) { typedef int(__thiscall * Fn)(void*); return ((Fn)(uintptr_t)SWAT_FN_MODE_LEADER_CAN_HEAR)(l) != 0; }
static int LeaderAllowed(ModeLeader* l) { typedef int(__thiscall * Fn)(void*); return ((Fn)(uintptr_t)SWAT_FN_MODE_LEADER_ALLOWED)(l); }
static ModeLeader* ModeWorldPos(int side) { typedef void*(__cdecl * Fn)(int); return (ModeLeader*)((Fn)(uintptr_t)SWAT_FN_MODE_WORLD_POS)(side); }

struct ModeWorld {
    u8 pad00[12];
    ModePanel* panel;
    u8 dynamic[2];
    u8 pad12[2];
    f32 alertTime[2];
    u8 pad1c[0x278f4 - 0x1c];
    f32 now;
    u8 pad278f8[2];
    s8 index[2];
};
static_assert(offsetof(ModeWorld, now) == 0x278f4, "ModeWorld.now offset");
static bool ModeWorldPick(ModeWorld* w, int side, int alternate) {
    typedef int(__thiscall * Fn)(void*, int, int);
    return ((Fn)(uintptr_t)SWAT_FN_MODE_WORLD_PICK)(w, side, alternate) != 0;
}

// AiLinkWorld::Refresh. The timer normally reasserts Dynamic on every tick,
// even after a manual return to Stealth. Keep both sides independent.
static void __thiscall ManualRefresh(void* selfPtr) {
    ModeWorld* self = (ModeWorld*)selfPtr;
    const bool manual = ManualModeEnabled();
    const bool selectable = ModeSelectable();
    static int lastState[2] = {-1, -1};
    static ModePanel* previous;
    static f32 previousTime;
    if (previous != self->panel || self->now < previousTime) {
        lastState[0] = lastState[1] = -1;
        previous = self->panel;
    }
    previousTime = self->now;
    for (int side = 0; side < 2; ++side) {
        ModePair& pair = self->panel->teams[side];
        bool selected = pair.selected.value != 0;
        bool effective = selected || !selectable;
        if (!effective && !(ModeDelay() + self->alertTime[side] < self->now)) {
            if (manual) Blocked(side, MODE_DELAY);
            else effective = true;
        }
        self->dynamic[side] = effective ? 1 : 0;
        pair.effective.Set(effective ? 1 : 0);
        int state = (selected ? 1 : 0) | (effective ? 2 : 0) | (selectable ? 4 : 0);
        if (lastState[side] != state) {
            Log("manual mode: team=%d selectable=%d selected=%s effective=%s", side, selectable ? 1 : 0,
                selected ? "Dynamic" : "Stealth", effective ? "Dynamic" : "Stealth");
            lastState[side] = state;
        }
    }
    if (!selectable) return;
    ModeLeader* lead = ModeWorldPos(0);
    if (!(lead->actor && lead->actor->alive && lead->actor->team == 0) &&
        !LeaderLiveTeam1(lead) && !LeaderAllowed(lead)) {
        if (!ModeWorldPick(self, 0, 0)) ModeWorldPick(self, 0, 1);
    }
    if (self->index[1] != -1 && !LeaderCanHear(ModeWorldPos(1)) && !LeaderAllowed(ModeWorldPos(1))) {
        if (!ModeWorldPick(self, 1, 0)) ModeWorldPick(self, 1, 1);
    }
}

void EnhancedInstallManualCover();   // enhanced_manual_cover.cpp

void EnhancedInstallManualMode() {
    if (!ManualModeEnabled()) { Log("manual mode: hooks skipped (Enabled=0)"); return; }
    static const uint8_t expectRelease[5] = {0x8b, 0x44, 0x24, 0x04, 0x53};   // swat_original @0x507680
    static const uint8_t expectRefresh[5] = {0x53, 0x56, 0x8b, 0xf1, 0x57};   // @0x4defb0
    int ok = 0;
    ok += EnhancedHookEntry(SWAT_FN_MODE_PANEL_RELEASE_SIDE, expectRelease, (void*)&ManualReleaseSide) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_MODE_WORLD_REFRESH, expectRefresh, (void*)&ManualRefresh) ? 1 : 0;
    Log("manual mode: %d/2 hooks installed", ok);
    EnhancedInstallManualCover();
}
