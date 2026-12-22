// Enhanced manual mode, cover-order half, ported (Enhanced
// manual_mode_cover.cpp): OfcCoverChoice::Think reimplemented so cover
// orders cannot write the manual mode directly (bypassing the alert
// timer). Struct layouts/Fn addresses from the Enhanced decompile —
// see notes/re/catalog/enhanced-decomp-findings.md "Team modes".
#include "enhanced.h"
#include <stddef.h>
#include <string.h>

typedef unsigned char u8;
typedef signed char s8;
typedef signed short s16;
typedef signed int s32;
typedef float f32;
typedef double f64;

bool PatchBlockCoverMode(int side, bool dynamic);   // enhanced_manual_mode.cpp
bool ManualModeEnabled();
bool QolYieldCoverOverride(void* self, const void* actor);   // qol.cpp (team yield cover override)

struct OfcCoverChoiceActor {
    u8 m_pad000[0xAF4];
    u8 m_voice;
    u8 m_padAF5[0xB1C - 0xAF5];
    u8 m_team;
    u8 m_padB1D[0xD6C - 0xB1D];
    u8 m_friendly;
    s32 TeamIndex() const { return m_team >= 5 ? 1 : 0; }
};
struct OfcCoverChoiceTarget {
    u8 m_pad000[0x50];
    s16 m_cell;
    u8 m_pad052[0x484 - 0x52];
    u8 m_inactive;
};
struct OfcCoverChoiceElement {
    u8 m_pad00[0x14];
    s32 m_order;
    u8 m_pad18[5];
    s8 m_count;
    u8 m_pad1E[0x138 - 0x1E];
};
static_assert(sizeof(OfcCoverChoiceElement) == 0x138, "cover element size");
struct OfcCoverChoiceManager {
    u8 m_pad000[0x52C];
    u8 m_blueFlag;
    u8 m_pad52D[0x554 - 0x52D];
    u8 m_redFlag;
    bool Flag(s32 team) const { return team == 0 ? m_blueFlag != 0 : m_redFlag != 0; }
};
struct OfcCoverChoiceWorld {
    u8 m_pad00[0x0C];
    OfcCoverChoiceManager* m_manager;
    u8 m_fired[2];
    u8 m_pad12[2];
    f32 m_firedAt[2];
    u8 m_pad1C[4];
    OfcCoverChoiceElement m_elements[6];
    u8 m_pad770[0x278F4 - 0x20 - 6 * 0x138];
    f32 m_now;
};
struct OfcCoverChoiceMission {
    u8 m_pad000[0xC8];
    s32 m_enabled[2];
    s32 Enabled(s32 team) const { return team == 0 ? m_enabled[0] : m_enabled[1]; }
};
struct OfcCoverChoiceGame {
    u8 m_pad000[0x4DC];
    OfcCoverChoiceMission* m_mission;
};
struct OfcCoverChoiceRoom {
    u8 m_pad000[0x114];
    u8 m_calm;
    u8 m_pad115[0x128 - 0x115];
    u8 m_alert;
};
struct OfcCoverChoiceCell {
    u8 m_pad00[0x30];
    OfcCoverChoiceRoom* m_firstRoom;
    u8 m_pad34[0x3A0 - 0x34];
};
struct OfcCoverChoiceCells { OfcCoverChoiceCell* m_cells; };
struct OfcCoverChoiceTimer {
    u8 m_pad00[0x16];
    s16 m_count;
};

#define COVER_WORLD (*(OfcCoverChoiceWorld**)(uintptr_t)SWAT_G_OFC_COVER_CHOICE_WORLD)
#define COVER_GAME (*(OfcCoverChoiceGame**)(uintptr_t)SWAT_G_OFC_COVER_CHOICE_GAME)
#define COVER_CELLS (*(OfcCoverChoiceCells**)(uintptr_t)SWAT_G_OFC_COVER_CHOICE_CELLS)
#define COVER_INTERVAL (*(const double*)(uintptr_t)SWAT_G_OFC_COVER_CHOICE_INTERVAL)
#define COVER_DELAY (*(const double*)(uintptr_t)SWAT_G_OFC_COVER_CHOICE_DELAY)

// Game calls used by Think (thiscall unless noted).
static bool __cdecl CoverMultiplayer() {   // 0x42e340, same predicate as ModeSelectable
    typedef int(__cdecl * Fn)(); return ((Fn)(uintptr_t)SWAT_FN_MODE_SELECTABLE)() != 0;
}
static bool __cdecl CoverCampaign() {      // 0x42e290
    typedef int(__cdecl * Fn)(); return ((Fn)(uintptr_t)SWAT_FN_M71_IS_NET_CLIENT)() != 0;
}
static bool CoverHasTarget(OfcCoverChoiceWorld* w, s32 team, s32 kind, s32 alternate) {
    typedef int(__thiscall * Fn)(void*, int, int, int);
    return ((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_WORLD_HAS_TARGET)(w, team, kind, alternate) != 0;
}
static OfcCoverChoiceTarget* CoverTarget(OfcCoverChoiceWorld* w, s32 team, s32 kind) {
    typedef void*(__thiscall * Fn)(void*, int, int);
    return (OfcCoverChoiceTarget*)((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_WORLD_TARGET)(w, team, kind);
}
static bool ElementHasOrder(OfcCoverChoiceElement* e, s32 order) {
    typedef int(__thiscall * Fn)(void*, int);
    return ((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_ELEMENT_HAS_ORDER)(e, order) != 0;
}
static void ManagerSetFlag(OfcCoverChoiceManager* m, s32 flag, s32 team) {
    typedef void(__thiscall * Fn)(void*, int, int);
    ((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_MANAGER_SET_FLAG)(m, flag, team);
}
static void ManagerScared(OfcCoverChoiceManager* m, s32 team) {
    typedef void(__thiscall * Fn)(void*, int);
    ((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_MANAGER_SCARED)(m, team);
}
static void TimerSet(OfcCoverChoiceTimer* t, f32 duration) {
    typedef void(__thiscall * Fn)(void*, float);
    ((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_TIMER_SET)(t, duration);
}
static double CoverRandom(const char* a, const char* b, const char* c, s32 voice, s32 d, s32 e, s32 team, int friendly) {
    typedef double(__cdecl * Fn)(const char*, const char*, const char*, int, int, int, int, int);
    return ((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_RANDOM)(a, b, c, voice, d, e, team, friendly);
}

struct OfcCoverChoice {
    u8 m_pad000[4];
    OfcCoverChoiceActor* m_actor;
    u8 m_pad008[0x3EC - 8];
    OfcCoverChoiceTimer m_timer;
    u8 m_pad404[0x598 - 0x404];
    s32 m_action;
    u8 m_pad59C[0x678 - 0x59C];
    OfcCoverChoiceTarget* m_first;
    OfcCoverChoiceTarget* m_second;
    f32 m_lastThink;
};
static_assert(offsetof(OfcCoverChoice, m_timer) == 0x3ec, "choice timer offset");
static_assert(offsetof(OfcCoverChoice, m_action) == 0x598, "choice action offset");
static_assert(offsetof(OfcCoverChoice, m_first) == 0x678, "choice target offset");

static void __thiscall ChoiceIdle(void* self, float now) { typedef void(__thiscall * Fn)(void*, float); ((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_IDLE)(self, now); }
static s32 __thiscall ChoiceTakeRoom(void* self) { typedef int(__thiscall * Fn)(void*); return ((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_TAKE_ROOM)(self); }
static s32 __thiscall ChoiceHoldRoom(void* self) { typedef int(__thiscall * Fn)(void*); return ((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_HOLD_ROOM)(self); }
static s32 __thiscall ChoiceFindCover(void* self) { typedef int(__thiscall * Fn)(void*); return ((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_FIND_COVER)(self); }
static void __thiscall ChoiceClearCover(void* self) { typedef void(__thiscall * Fn)(void*); ((Fn)(uintptr_t)SWAT_FN_OFC_COVER_CHOICE_CLEAR_COVER)(self); }
static void __thiscall ChoiceAct(void* self, s8 element, int which) {
    static const uintptr_t acts[6] = {SWAT_FN_OFC_COVER_CHOICE_ACT1, SWAT_FN_OFC_COVER_CHOICE_ACT2, SWAT_FN_OFC_COVER_CHOICE_ACT3,
                                      SWAT_FN_OFC_COVER_CHOICE_ACT4, SWAT_FN_OFC_COVER_CHOICE_ACT5, SWAT_FN_OFC_COVER_CHOICE_ACT6};
    typedef void(__thiscall * Fn)(void*, int);
    ((Fn)(uintptr_t)acts[which - 1])(self, element);
}

// Only a newly acquired target needs the room check. Both paths check inactivity.
static bool SelectTarget(OfcCoverChoice* self, OfcCoverChoiceTarget** targetSlot, s32 kind) {
    OfcCoverChoiceTarget*& target = *targetSlot;
    if (!target) {
        OfcCoverChoiceActor* actor = self->m_actor;
        if (!CoverHasTarget(COVER_WORLD, actor->m_team >= 5 ? 1 : 0, kind, 1)) return false;
        actor = self->m_actor;
        OfcCoverChoiceTarget* found = CoverTarget(COVER_WORLD, actor->m_team >= 5 ? 1 : 0, kind);
        actor = self->m_actor;
        target = found;
        s16 cell = found->m_cell;
        if (cell == -1) cell = 0;
        OfcCoverChoiceRoom** entry = &COVER_CELLS->m_cells[cell].m_firstRoom;
        if (actor->m_friendly == 1) {
            if (!(*entry)->m_calm) { target = 0; return false; }
        } else if (!(*entry)->m_alert) { target = 0; return false; }
    }
    if (target->m_inactive) { target = 0; return false; }
    return true;
}

int g_manualThinkCalls, g_manualThinkIdle;

static void __thiscall ManualCoverThink(void* selfPtr, float now) {
    OfcCoverChoice* self = (OfcCoverChoice*)selfPtr;
    g_manualThinkCalls++;
    s8 element = 2;
    if (self->m_actor->m_team >= 5) element = 5;
    OfcCoverChoiceElement* teamElement = &COVER_WORLD->m_elements[element];
    if (teamElement->m_count <= 0) goto idle;
    if (!ElementHasOrder(teamElement, 8)) {
idle:
        g_manualThinkIdle++;
        if (QolYieldCoverOverride(self, self->m_actor)) return;   // team yield in progress: cover-move to the yield point instead of Idle
        ChoiceIdle(self, now);
        return;
    }
    if (self->m_lastThink + COVER_INTERVAL > now && COVER_WORLD->m_elements[element].m_order != 0) return;
    self->m_lastThink = now;
    s32 team = self->m_actor->m_team >= 5 ? 1 : 0;
    OfcCoverChoiceWorld* world = COVER_WORLD;
    if (!CoverMultiplayer() || world->m_fired[team] ||
        (COVER_GAME->m_mission->Enabled(self->m_actor->m_team >= 5 ? 1 : 0) &&
         !CoverHasTarget(world, self->m_actor->TeamIndex(), 2, 1) && !CoverCampaign())) {
        team = self->m_actor->m_team >= 5 ? 1 : 0;
        world = COVER_WORLD;
        if ((CoverMultiplayer() && !world->m_fired[team]) || world->m_manager->Flag(self->m_actor->m_team >= 5 ? 1 : 0))
            goto choose;
    }
    {
        if (PatchBlockCoverMode(team, world->m_manager->Flag(team)))
            goto choose;
        ManagerSetFlag(world->m_manager, 1, self->m_actor->m_team >= 5 ? 1 : 0);
        world = COVER_WORLD;
        team = self->m_actor->m_team >= 5 ? 1 : 0;
        if (world->m_manager) ManagerScared(world->m_manager, team);
        world->m_firedAt[team] = world->m_now;
        world->m_fired[team] = 1;
        s32 tuneTeam = 2;
        if (self->m_actor->m_team >= 5) tuneTeam = 7;
        f64 duration = CoverRandom((const char*)(uintptr_t)SWAT_G_OFC_COVER_TUNE_A,
                                    (const char*)(uintptr_t)SWAT_G_OFC_COVER_TUNE_B,
                                    (const char*)(uintptr_t)SWAT_G_OFC_COVER_TUNE_C,
                                    self->m_actor->m_voice, 0, 0, tuneTeam,
                                    self->m_actor->m_friendly == 1 ? 1 : 0) + COVER_DELAY;
        OfcCoverChoiceTimer& timer = self->m_timer;
        TimerSet(&timer, (f32)duration);
        timer.m_count = 0;
    }
choose:;
    s32 action;
    if (SelectTarget(self, &self->m_second, 2)) action = 6;
    else if (SelectTarget(self, &self->m_first, 1)) action = 5;
    else if (ChoiceTakeRoom(self)) action = 3;
    else if (ChoiceHoldRoom(self)) action = 2;
    else if (ChoiceFindCover(self)) action = 4;
    else { ChoiceClearCover(self); action = 1; }
    ChoiceAct(self, element, action);
    self->m_action = action;
}

void EnhancedInstallManualCover() {
    static const uint8_t expect[5] = {0x51, 0x53, 0x56, 0x8b, 0xf1};   // swat_original @0x4f45b0
    if (EnhancedHookEntry(SWAT_FN_COVER_CHOICE_THINK, expect, (void*)&ManualCoverThink))
        Log("manual mode: cover-choice Think guarded");
}
