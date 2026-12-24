// SWAT 3 ragdoll (in SwatLastResortASI.asi since phase 3; formerly dsound.dll): shared declarations.
#pragma once
#ifdef RAG_HARNESS
#include "../../ragdoll/tests/shim.h"   // stand-in for Windows, for the offline physics test
#else
#include "common.h"   // windows.h + Readable + Log + g_dir (renderer/src, shared with the ASI build)
#endif

#define RAGDOLL_VERSION "0.6.5"

struct RagConfig {
    int enabled = 1;
    float delay = 0.3f;          // seconds of death animation before physics
    float gravity = 1.0f;
    float friction = 0.6f;
    int includeDowned = 0;
    float bulletPush = 1.0f;
    int alreadyLying = 0;
    float stumble = 1.0f;        // dying stumble: how long the body fights to stay up (x 1.2 s), 0 = off
    int finalLimits = 1;         // re-check joint limits after the safety pull-back (Step tail)
    int interBody = 1;           // bodies collide with each other (point spheres + segments)
    // rework stages (native-bone integration), each A/B-able in game
    int extraBones = 1;         // unmapped non-finger bones (clavicles, ponytails) as attached points
    int sampledLimits = 1;      // widen joint limits where the game's animation exceeded them
    int twistClamp = 1;         // clamp the axial twist of the drawn bones
    int rigidJoints = 0;       // v2 solver: rigid bone bodies with swing/twist joint limits
    int settleCapture = 1;     // capture the settled final death pose instead of a fixed-delay mid-fall pose
    float captureVelocity = 0.5f;   // share of the animation's velocity kept at capture (settle=0 path; 1 = old behaviour)
    float hybridDelay = 1.2f;   // settle=2: seconds of death animation before the mid-fall handover (the "halfway" point)
    int traceMask = 0x21009a;   // world-trace contents mask for ragdoll collision (hex in the ini; the bullet mask by default)
    int capsuleCollide = 1;    // trace bone segments (point -> parent point) too, so a limb cannot pass through geometry between its joints
    int angularDamp = 0;       // percent per pass of shape-match rotation to keep (0 = off; like Bullet's angular damping)
};
extern RagConfig g_rc;
extern char g_dir[MAX_PATH];

void Log(const char* fmt, ...);
#ifndef RAG_HARNESS
// (Readable itself comes from common.h in the ASI build, shim.h in the harness.)
#endif
uintptr_t TestAddr(const char* env, uintptr_t def);   // ragdoll's 2-arg overload (common.h has the 1-arg one)

// game routines (addresses checked at start-up)
extern uintptr_t g_fnIsClass, g_fnFk, g_fnTrace;

// called from the hooks; returns 0 when the original body must be skipped
// (it would dereference a null skeleton during teardown)
extern "C" int __cdecl RagOnSkin(uint8_t* skin);
#ifndef RAG_HARNESS
extern uintptr_t g_ragCaller;   // ragdoll.cpp: return address of the current SKIN_UPDATE call
#endif
extern "C" void __cdecl RagOnHit(const float* bullet, const uint32_t* args);

#ifndef RAG_HARNESS
// ASI glue (ragdoll.cpp): config + skin hook install at InitializeASI;
// the bullet-hit hook is installed by gamefix.cpp's merged installer
// (or by RagdollInstallHitDetour when blood-wall is off).
void RagdollInit();
bool RagdollHitEnabled();          // active && bulletPush > 0
bool RagdollInstallHitDetour();    // standalone 7-byte detour (ragdoll-only path)
bool InMissionSession();           // hooks.cpp (session gate for RagOnHit)
#endif
