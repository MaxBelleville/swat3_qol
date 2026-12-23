// Enhanced shoot distance, ported (Enhanced shoot_distance.cpp): the
// M71 bullet trace's first unobstructed contact may land out to
// ShootDistance units instead of the stock ~3600 cutoff (the trace
// itself spans 7200). Only the first segment is extended; AI perception
// is unchanged. Full TraceAndFire reimplementation from the Enhanced
// decompile — see notes/re/catalog/enhanced-decomp-findings.md "Ballistics".
#include "enhanced.h"
#include "qol.h"   // tags::Chars (viewpoint char identification for muzzle smoke)
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

typedef unsigned char u8;
typedef unsigned int u32;
typedef signed char s8;
typedef signed short s16;
typedef signed int s32;
typedef float f32;

static int s_distanceLimit = -1;
static void ShootDistanceSettings() {
    if (s_distanceLimit >= 0) return;
    int requested = IniIntL("Misc", "ShootDistance", 6000);
    if (requested && (requested < 3600 || requested > 6000)) {
        Log("shoot distance: invalid value=%d, using stock", requested);
        requested = 0;
    }
    s_distanceLimit = requested ? requested : 3600;
    Log("shoot distance: clear path=%d units extended=%d ([Misc] ShootDistance)", s_distanceLimit, s_distanceLimit > 3600 ? 1 : 0);
}

static bool AllowExtendedContact(f32 squared) {
    if (s_distanceLimit <= 3600 || squared <= 3600.0f * 3600.0f) return false;
    bool allowed = squared <= (f32)(s_distanceLimit * s_distanceLimit);
    static int records[2];
    int& count = records[allowed ? 1 : 0];
    if (count < 5) {
        ++count;
        Log("shoot distance: %s first contact distance=%d limit=%d sample=%d/5",
            allowed ? "accepted" : "rejected", (int)sqrt((double)squared), s_distanceLimit, count);
    }
    return allowed;
}

struct M71Vec3 {
    f32 x, y, z;
    M71Vec3() {}
    M71Vec3& operator=(const M71Vec3& o) { x = o.x; y = o.y; z = o.z; return *this; }
    void RotateY(f32 angle) {
        f32 first = x;
        f32 last = z;
        f32 s = (f32)sin((double)angle);
        f32 c = (f32)cos((double)angle);
        x = last * s + first * c;
        z = last * c - first * s;
    }
};
static M71Vec3 VecMul(const M71Vec3& v, f32 s) { M71Vec3 r; r.x = v.x * s; r.y = v.y * s; r.z = v.z * s; return r; }

struct M71HitEntity {
    u8 pad00[0x1c];             // vtable + pad (Enhanced layout)
    M71Vec3 m_pos;              // +0x1c
    u8 pad28[0x6dc];
    f32 m_704;
    u8 pad708[0xa54 - 0x708];
    s16 health;
    u8 padA56[0xaf4 - 0xa56];
    u8 m_AF4;
    u8 padAF5[0x13];
    u8 m_B08;
    u8 padB09[0x27];
    u8 m_B30;
    u8 padB31[0xba4 - 0xb31];
    f32 m_BA4;
    u8 padBA8[0xd6c - 0xba8];
    u8 m_D6C;
    u8 padD6D[0xfb4 - 0xd6d];
    f32 m_FB4;
};
static_assert(offsetof(M71HitEntity, m_pos) == 0x1c, "pos offset");
static_assert(offsetof(M71HitEntity, health) == 0xa54, "health offset");
static_assert(offsetof(M71HitEntity, m_AF4) == 0xaf4, "AF4 offset");
static_assert(offsetof(M71HitEntity, m_B08) == 0xb08, "B08 offset");
static_assert(offsetof(M71HitEntity, m_D6C) == 0xd6c, "D6C offset");

static float& M71GameTime() { return *(float*)(uintptr_t)SWAT_G_M71_GAME_TIME; }
static bool M71IsNetClient() { typedef int(__cdecl * Fn)(); return ((Fn)(uintptr_t)SWAT_FN_M71_IS_NET_CLIENT)() != 0; }
static s32 M71IsPaintball() { typedef int(__cdecl * Fn)(); return ((Fn)(uintptr_t)SWAT_FN_M71_IS_PAINTBALL)(); }
static s32 M71Fn42E1A0() { typedef int(__cdecl * Fn)(); return ((Fn)(uintptr_t)SWAT_FN_M71_FN_42_E1_A0)(); }
static bool HitInClientGracePeriod(const M71HitEntity* e) {
    return M71IsNetClient() && (e->m_BA4 + e->m_FB4 > M71GameTime());
}
static bool HitIsKindOf(M71HitEntity* e, const void* cls) {
    typedef int(__thiscall * Fn)(void*, const void*);
    return ((Fn)(uintptr_t)SWAT_FN_IS_KIND_OF)(e, cls) != 0;
}
static bool HitIsGroupOne(const M71HitEntity* e) { return e->m_D6C == 1; }
static void HitOnBulletHit(M71HitEntity* e, void* hit, void* proj) {
    // Guard: during startup/attract-mode scene loads the trace can return a
    // half-built entity whose vtable slot +0x7c is still null - calling it
    // jumps to address 0 (observed intermittent crash at menu startup).
    // Stock code has no such guard (it never fires that early in stock
    // timing); skipping the FX callback for a not-ready entity is safe.
    if (!e || !Readable(e, 4)) return;
    void** vt = *(void***)e;
    if (!vt || !Readable(vt + 0x7c / 4, 4) || !vt[0x7c / 4]) return;
    typedef void(__thiscall * Fn)(void*, void*, void*);   // vtable +0x7c
    ((Fn)vt[0x7c / 4])(e, hit, proj);
}

struct M71RayHit {
    M71Vec3 m_pos;
    s32 m_flag;
    f32 m_dist;
    s32 m_14;
    s32 m_18;
    M71Vec3 m_normal;
    M71HitEntity* m_ent;
    u32 m_2C;
};
static_assert(sizeof(M71RayHit) == 0x30, "ray hit size");

struct M71CharHitRecord {
    u8 m_charId;
    u8 m_closeRange;
    s16 m_dx, m_dy, m_dz;
    M71CharHitRecord() : m_charId(0), m_closeRange(0), m_dx(0), m_dy(0), m_dz(0) {}
};

struct M71BulletProj {
    M71Vec3 m_curPos;
    M71Vec3 m_startPos;
    M71Vec3 m_dir;
    f32 m_24;
    f32 m_28;
    s32 m_2C;
    f32 m_30;
    M71HitEntity* m_34;
    s32 m_38;
    s32 m_3C;
    s32 m_40;
    s32 m_44;
};
static_assert(sizeof(M71BulletProj) == 0x48, "bullet proj size");

// First-segment hit of the current shot, consumed by the decal correction (gamefix.cpp).
extern "C" float g_decalShotHit[3] = {}, g_decalShotDir[3] = {}, g_decalShotNormal[3] = {}, g_decalShotStart[3] = {};
extern "C" int g_decalShotValid = 0;
extern "C" int g_decalShotSerial = 0;
extern "C" float g_decalShotWallHit[3] = {}, g_decalShotWallNormal[3] = {};
extern "C" int g_decalShotWallValid = 0;
extern "C" int g_decalShotHits = 0;
static int g_decalShotSegs = 0;

extern "C" void QolMuzzleFlash(const float* pos, const float* dir, bool isPlayer);   // qol.cpp: one-frame muzzle light (+ player gunsmoke)

static void TraceRayEx(M71RayHit* hit, const M71Vec3* startPos, const M71Vec3* endPos, s32 a, s16 b, s32 flags, s32 c) {
    typedef void(__cdecl * Fn)(void*, const void*, const void*, int, int, int, int);
    ((Fn)(uintptr_t)SWAT_FN_M71_TRACE_RAY_EX)(hit, startPos, endPos, a, b, flags, c);
}
static void BulletPenetrate(M71BulletProj* p, M71RayHit* hit) {
    typedef void(__thiscall * Fn)(void*, void*);
    ((Fn)(uintptr_t)SWAT_FN_M71_BULLET_PROJ_PENETRATE)(p, hit);
}
static void NotifyBulletFX(const M71Vec3* startPos, const M71Vec3* dir, s16 ammoId, u8 shooterId, s32 a, s32 numHits, M71CharHitRecord* hits) {
    typedef void(__cdecl * Fn)(const void*, const void*, int, int, int, int, void*);
    ((Fn)(uintptr_t)SWAT_FN_M71_NOTIFY_BULLET_FX)(startPos, dir, ammoId, shooterId, a, numHits, hits);
}
static void NotifyCharHit(M71HitEntity* shooter, M71HitEntity* victim, s32 ammoId, f32 a, s16 oldHealth) {
    typedef void(__cdecl * Fn)(void*, void*, int, float, int);
    ((Fn)(uintptr_t)SWAT_FN_M71_NOTIFY_CHAR_HIT)(shooter, victim, ammoId, a, oldHealth);
}
static void NotifyWorldHit(M71HitEntity* shooter, const M71Vec3* pos, s32 ammoId, f32 a) {
    typedef void(__cdecl * Fn)(void*, const void*, int, float);
    ((Fn)(uintptr_t)SWAT_FN_M71_NOTIFY_WORLD_HIT)(shooter, pos, ammoId, a);
}

static void __thiscall ShootTraceAndFire(void* selfPtr) {
    M71BulletProj* self = (M71BulletProj*)selfPtr;
    M71HitEntity* hitChar = 0;
    s32 hasImpactPos = 0;
    M71Vec3 impactPos;
    s16 oldHealth = 0;
    M71Vec3 startPos = self->m_curPos;
    M71CharHitRecord hits[4];
    s32 numHits = 0;

    ShootDistanceSettings();
    g_decalShotValid = 0;
    g_decalShotWallValid = 0;
    g_decalShotSegs = 0;
    ++g_decalShotSerial;
    bool first = true;
    M71RayHit hit;
    for (;;) {
        M71Vec3 traceEnd = VecMul(self->m_dir, 7200.0f);
        traceEnd.x += self->m_curPos.x; traceEnd.y += self->m_curPos.y; traceEnd.z += self->m_curPos.z;
        TraceRayEx(&hit, &self->m_curPos, &traceEnd, self->m_40, (s16)self->m_44, 0x31009A, 1);
        // Remember the first segment's true hit for the decal correction in gamefix.cpp:
        // under this reimplementation the downstream event handler rebuilds the flight
        // record from gun-forward state (about 25 degrees off the bullet ray), so wall
        // decals/effects land off the true hit. Stock TraceAndFire does not have this issue.
        ++g_decalShotSegs;
        if (hit.m_dist < 100000000.0f && !hit.m_flag) {
            float dx = traceEnd.x - self->m_curPos.x, dy = traceEnd.y - self->m_curPos.y, dz = traceEnd.z - self->m_curPos.z;
            float dl = (float)sqrt((double)(dx * dx + dy * dy + dz * dz));
            if (dl > 1e-4f) {
                if (!g_decalShotValid) {
                    g_decalShotHit[0] = hit.m_pos.x; g_decalShotHit[1] = hit.m_pos.y; g_decalShotHit[2] = hit.m_pos.z;
                    g_decalShotDir[0] = dx / dl; g_decalShotDir[1] = dy / dl; g_decalShotDir[2] = dz / dl;
                    g_decalShotNormal[0] = hit.m_normal.x; g_decalShotNormal[1] = hit.m_normal.y; g_decalShotNormal[2] = hit.m_normal.z;
                    g_decalShotStart[0] = self->m_curPos.x; g_decalShotStart[1] = self->m_curPos.y; g_decalShotStart[2] = self->m_curPos.z;
                    g_decalShotValid = 1;
                } else if (g_decalShotSegs == 2 && !g_decalShotWallValid) {
                    // first post-victim segment hit: where the bullet (and blood spray) lands next
                    g_decalShotWallHit[0] = hit.m_pos.x; g_decalShotWallHit[1] = hit.m_pos.y; g_decalShotWallHit[2] = hit.m_pos.z;
                    g_decalShotWallNormal[0] = hit.m_normal.x; g_decalShotWallNormal[1] = hit.m_normal.y; g_decalShotWallNormal[2] = hit.m_normal.z;
                    g_decalShotWallValid = 1;
                }
            }
        }
        if (!(hit.m_dist < 100000000.0f) || hit.m_flag) break;
        self->m_curPos = hit.m_pos;
        self->m_24 = (1.0f - (f32)sqrt((double)hit.m_dist) * 0.00013888889225199819f) * self->m_24;
        // Keep SWAT's original test after any previous contact. Only extend
        // the first unobstructed segment. The trace itself spans 7200 units.
        bool belowCutoff = self->m_24 < self->m_28 * 0.5f;
        if (belowCutoff) {
            if (!first || !AllowExtendedContact(hit.m_dist)) return;
        }
        first = false;
        if (!hit.m_ent) {
            BulletPenetrate(self, &hit);
            if (!hasImpactPos) {
                impactPos = hit.m_pos;
                hasImpactPos = 1;
            }
        } else {
            if (HitIsKindOf(hit.m_ent, (void*)(uintptr_t)SWAT_G_M71_CHAR_CLASS)) {
                hitChar = hit.m_ent;
                oldHealth = hit.m_ent->health;
                if (HitIsKindOf(hit.m_ent, (void*)(uintptr_t)SWAT_G_M71_KID_CLASS) || HitInClientGracePeriod(hit.m_ent)) {
                    hitChar = 0;
                    self->m_24 = 0.0f;
                    NotifyWorldHit(self->m_34, &hit.m_pos, self->m_2C, self->m_30);
                } else if (!M71Fn42E1A0() && hit.m_ent->m_B30 != 3 &&
                           (HitIsGroupOne(hit.m_ent) == HitIsGroupOne(self->m_34)) &&
                           self->m_34->m_AF4 < 10) {
                    hitChar = 0;
                    self->m_24 = 0.0f;
                    NotifyWorldHit(self->m_34, &hit.m_pos, self->m_2C, self->m_30);
                }
            } else {
                impactPos = hit.m_pos;
                hasImpactPos = 1;
            }
            if (hitChar && numHits < 3) {
                hits[numHits].m_charId = hit.m_ent->m_AF4;
                M71Vec3 diff;
                typedef void(__thiscall * CtorFn)(void*, float, float, float);
                ((CtorFn)(uintptr_t)SWAT_FN_M71_VEC3_CTOR)(&diff, hit.m_pos.x - self->m_startPos.x,
                                                           hit.m_pos.y - self->m_startPos.y,
                                                           hit.m_pos.z - self->m_startPos.z);
                typedef float(__thiscall * LenFn)(void*);
                if (((LenFn)(uintptr_t)SWAT_FN_M71_VEC3_CTOR_LENGTH)(&diff) < 60.0f && !M71IsPaintball()) {
                    hits[numHits].m_closeRange = 1;
                } else {
                    hits[numHits].m_closeRange = 0;
                }
                M71Vec3 rel;
                rel.x = hit.m_pos.x - hitChar->m_pos.x;
                rel.y = hit.m_pos.y - hitChar->m_pos.y;
                rel.z = hit.m_pos.z - hitChar->m_pos.z;
                hits[numHits].m_dx = (s16)(rel.x * 10.0f);
                hits[numHits].m_dy = (s16)(rel.y * 10.0f);
                hits[numHits].m_dz = (s16)(rel.z * 10.0f);
                numHits++;
            }
            if (hitChar || hasImpactPos) {
                HitOnBulletHit(hit.m_ent, &hit, self);
                if (hasImpactPos) {
                    impactPos = hit.m_pos;
                    hasImpactPos = 1;
                }
            }
        }
        if (belowCutoff || self->m_24 < self->m_28 * 0.5f) break;
    }

    u8 shooterId;
    if (self->m_34 && (s32)(s8)self->m_34->m_B08 == -1) {   // m_B08 is a signed id in the original logic (Enhanced declared it u8)
        shooterId = 10;
    } else {
        shooterId = self->m_34->m_B08;
    }
    g_decalShotHits = numHits;
    NotifyBulletFX(&startPos, &self->m_dir, (s16)self->m_2C, shooterId, self->m_3C, numHits, numHits ? hits : 0);
    {   // one-frame muzzle light at the shot origin (consumed by the BeginScene flashlight poll)
        static int s_muzzleOn = -1;
        if (s_muzzleOn < 0) s_muzzleOn = IniIntL("Misc", "MuzzleFlash", 1);
        if (s_muzzleOn) {
            bool isPlayer = false;
            {   // viewpoint player = nearest kind-1 (officer) char to the camera, or its owner
                // char via +0xfa0 (the same chain the flashlight poll uses; kind 0 is not the player)
                tags::Projection pp;
                const Vec<tags::CharView>* cs = tags::Chars(&pp);
                const tags::CharView* best = nullptr;
                if (cs) for (auto& v : *cs) if (v.c && v.kind == 1 && (!best || v.dist < best->dist)) best = &v;
                uint8_t* shooter = (uint8_t*)self->m_34;
                uint8_t* oc = nullptr;
                if (best && shooter) {
                    isPlayer = (shooter == best->c);
                    oc = Readable(best->c + 0xfa0, 4) ? *(uint8_t**)(best->c + 0xfa0) : nullptr;
                    if (!isPlayer && oc && Readable(oc, 4) && *(uint32_t*)oc == *(uint32_t*)best->c) isPlayer = (shooter == oc);
                }
                static int dbgOnce;
                if (!dbgOnce) { dbgOnce = 1; Log("muzzle smoke check: shooter %p best %p dist %.1f owner %p isPlayer %d shooterKind %d handsup %d",
                    (void*)shooter, best ? (void*)best->c : nullptr, best ? best->dist : -1.f, (void*)oc, isPlayer ? 1 : 0,
                    shooter && Readable(shooter + 0xb30, 1) ? *(uint8_t*)(shooter + 0xb30) : -1, g_cfg.argHandsUp); }
            }
            QolMuzzleFlash(&startPos.x, &self->m_dir.x, isPlayer);
        }
    }
    {   // Anchored wall blood: splats at the bullet's post-victim wall hit (segment 2), where
        // the bullet decal also lands - visible by construction, unlike blind re-traces from
        // the wound (which miss doorways/floor or start embedded when the victim is near a wall).
        bool haveWall = g_cfg.bloodWall && numHits > 0 && g_decalShotWallValid;
        float Wfb[3] = {}, Nfb[3] = {};
        if (g_cfg.bloodWall && numHits > 0 && !haveWall && hitChar) {
            // The bullet may have stopped in the victim (energy cutoff breaks the loop
            // before segment 2 is traced): fall back to a trace from the wound along the
            // shot direction, with a generous 400-unit blood reach.
            float wound[3] = {hitChar->m_pos.x + hits[0].m_dx / 10.f, hitChar->m_pos.y + hits[0].m_dy / 10.f, hitChar->m_pos.z + hits[0].m_dz / 10.f};
            float sd[3] = {self->m_dir.x, self->m_dir.y, self->m_dir.z};
            if (g_decalShotValid) { sd[0] = g_decalShotDir[0]; sd[1] = g_decalShotDir[1]; sd[2] = g_decalShotDir[2]; }
            float sl = (float)sqrt((double)(sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2]));
            if (sl > 1e-4f && Readable((void*)SWAT_FN_WORLD_TRACE, 6) && !memcmp((void*)SWAT_FN_WORLD_TRACE, "\x81\xec\x88\x00\x00\x00", 6)) {
                sd[0] /= sl; sd[1] /= sl; sd[2] /= sl;
                typedef void(__cdecl * TraceFn)(float*, float*, float*, void*, int, int);
                float res[16] = {};
                res[4] = 1e8f;
                float to[3] = {wound[0] + sd[0] * 400.f, wound[1] + sd[1] * 400.f, wound[2] + sd[2] * 400.f};
                ((TraceFn)(uintptr_t)SWAT_FN_WORLD_TRACE)(res, wound, to, hitChar, 0x21009a, 1);
                if (res[4] < 400.f) {
                    Wfb[0] = res[0]; Wfb[1] = res[1]; Wfb[2] = res[2];
                    Nfb[0] = res[7]; Nfb[1] = res[8]; Nfb[2] = res[9];
                    haveWall = true;
                    static int fbN; if (fbN < 3) { fbN++; Log("blood: fallback wound trace hit at %.0f %.0f %.0f (%.0f units)", Wfb[0], Wfb[1], Wfb[2], res[4]); }
                }
            }
        }
        if (haveWall) {
            typedef void(__cdecl * DecalFn)(const char*, float*, float*, const char*);
            float W[3] = {g_decalShotWallValid ? g_decalShotWallHit[0] : Wfb[0], g_decalShotWallValid ? g_decalShotWallHit[1] : Wfb[1], g_decalShotWallValid ? g_decalShotWallHit[2] : Wfb[2]};
            float N[3] = {g_decalShotWallValid ? g_decalShotWallNormal[0] : Nfb[0], g_decalShotWallValid ? g_decalShotWallNormal[1] : Nfb[1], g_decalShotWallValid ? g_decalShotWallNormal[2] : Nfb[2]};
            float nl = (float)sqrt((double)(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]));
            if (nl > 1e-4f) {
                N[0] /= nl; N[1] /= nl; N[2] /= nl;
                float into[3] = {-N[0], -N[1], -N[2]};
                float atMain[3] = {W[0] - 2 * g_decalShotDir[0], W[1] - 2 * g_decalShotDir[1], W[2] - 2 * g_decalShotDir[2]};
                ((DecalFn)(uintptr_t)SWAT_FN_DECAL_SPAWN)("decal", atMain, into, "sprite=splatter_sm, depth=8");   // bare 'splatter' is a fullscreen overlay texture - do not use
                LogOnce("bloodcfg", "blood: runtime config WallSplatter=%d ExtraSplats=%d BigSplat=%d", g_cfg.bloodWall, g_cfg.bloodExtra, g_cfg.bloodBig);
                static uint32_t s_seed = 0;
                if (!s_seed) s_seed = GetTickCount() | 1;
                auto rnd = [&]() { s_seed = s_seed * 1664525u + 1013904223u; return (float)(s_seed >> 8) / 16777216.f; };
                float dir[3] = {self->m_dir.x, self->m_dir.y, self->m_dir.z};
                // in-plane basis about the wall normal for random decal roll (up=)
                float bn[3] = {-N[0], -N[1], -N[2]};   // into (toward the room)
                float ax3[3] = {1, 0, 0};
                { float d0 = (float)fabs(bn[0]), d1 = (float)fabs(bn[1]), d2 = (float)fabs(bn[2]);
                  if (d1 <= d0 && d1 <= d2) { ax3[0] = 0; ax3[1] = 1; ax3[2] = 0; }
                  else if (d2 <= d0 && d2 <= d1) { ax3[0] = 0; ax3[1] = 0; ax3[2] = 1; } }
                float t1[3] = {bn[1] * ax3[2] - bn[2] * ax3[1], bn[2] * ax3[0] - bn[0] * ax3[2], bn[0] * ax3[1] - bn[1] * ax3[0]};
                float tl = (float)sqrt((double)(t1[0] * t1[0] + t1[1] * t1[1] + t1[2] * t1[2]));
                float t2[3] = {0, 1, 0};
                if (tl > 1e-4f) { t1[0] /= tl; t1[1] /= tl; t1[2] /= tl;
                    t2[0] = bn[1] * t1[2] - bn[2] * t1[1]; t2[1] = bn[2] * t1[0] - bn[0] * t1[2]; t2[2] = bn[0] * t1[1] - bn[1] * t1[0]; }
                for (int k = 0; k < g_cfg.bloodExtra; k++) {
                    float rv[3] = {rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f};
                    float d1 = rv[0] * dir[0] + rv[1] * dir[1] + rv[2] * dir[2];
                    rv[0] -= dir[0] * d1; rv[1] -= dir[1] * d1; rv[2] -= dir[2] * d1;
                    float d2 = rv[0] * N[0] + rv[1] * N[1] + rv[2] * N[2];
                    rv[0] -= N[0] * d2; rv[1] -= N[1] * d2; rv[2] -= N[2] * d2;
                    float rl = (float)sqrt((double)(rv[0] * rv[0] + rv[1] * rv[1] + rv[2] * rv[2]));
                    if (!(rl > 1e-4f)) continue;
                    float mag = (6.f + rnd() * 18.f) / rl;
                    float at[3] = {W[0] + rv[0] * mag - 2 * dir[0], W[1] + rv[1] * mag - 2 * dir[1], W[2] + rv[2] * mag - 2 * dir[2]};
                    float into2[3] = {-N[0], -N[1], -N[2]};
                    // random roll about the surface normal via up= (DecalEffect param):
                    // a random vector projected into the wall plane (no trig needed);
                    // sprite sizes come from Sprites.dat (inches): splatter_sm/bleed_sm 2,
                    // bleed_lg 3, bleed_preplaced 6 (first extra, when BigSplat is on)
                    float rv2[3] = {rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f};
                    float bd = rv2[0] * bn[0] + rv2[1] * bn[1] + rv2[2] * bn[2];
                    rv2[0] -= bn[0] * bd; rv2[1] -= bn[1] * bd; rv2[2] -= bn[2] * bd;
                    float bl = (float)sqrt((double)(rv2[0] * rv2[0] + rv2[1] * rv2[1] + rv2[2] * rv2[2]));
                    float up[3] = {t1[0], t1[1], t1[2]};
                    if (bl > 1e-4f) { up[0] = rv2[0] / bl; up[1] = rv2[1] / bl; up[2] = rv2[2] / bl; }
                    // First extra (BigSplat on): the static 6-inch bleed_preplaced sprite.
                    // No life= - tested 2026-12-23: bleed_preplaced+up works, life=100000
                    // made it invisible. Animated bleed_sm/bleed_lg also tested invisible -
                    // dropped; variety comes from roll (up=) and jitter. Sizes: Sprites.dat.
                    const char* spr = (k == 0 && g_cfg.bloodBig) ? "bleed_preplaced" : "splatter_sm";
                    char params[160];
                    _snprintf(params, sizeof(params), "sprite=%s, depth=8, up=%.3f %.3f %.3f", spr, up[0], up[1], up[2]);
                    float at2[3] = {at[0] + rv[0] * 2.f, at[1] + rv[1] * 2.f, at[2] + rv[2] * 2.f};   // denser core layer
                    ((DecalFn)(uintptr_t)SWAT_FN_DECAL_SPAWN)("decal", at2, into2, "sprite=splatter_sm, depth=9");
                    ((DecalFn)(uintptr_t)SWAT_FN_DECAL_SPAWN)("decal", at, into2, params);
                    { static int dbgN; if (dbgN < 3) { dbgN++; Log("blood extra %d: spr=%s at %.0f %.0f %.0f params=\"%s\"", k, spr, at[0], at[1], at[2], params); } }
                }
                LogOnce("bloodanchored", "blood: anchored wall splats spawned at bullet hit ([Misc.Blood])");
            }
        } else if (g_cfg.bloodWall && !haveWall && numHits > 0) {
            static int missN; if (missN < 3) { missN++; Log("blood: anchored skipped - no wall hit behind victim (numHits=%d)", numHits); }
        }
    }
    if (hitChar) {
        NotifyCharHit(self->m_34, hitChar, self->m_2C, self->m_30, oldHealth);
    } else if (hasImpactPos) {
        NotifyWorldHit(self->m_34, &impactPos, self->m_2C, self->m_30);
    } else {
        impactPos.x = 0.0f;
        impactPos.y = 0.0f;
        impactPos.z = 100.0f;
        impactPos.RotateY(self->m_34->m_704);
        impactPos.x += self->m_34->m_pos.x;
        impactPos.y = self->m_34->m_pos.y;
        impactPos.z += self->m_34->m_pos.z;
        NotifyWorldHit(self->m_34, &impactPos, self->m_2C, self->m_30);
    }
}

void EnhancedInstallShootDistance() {
    ShootDistanceSettings();
    if (s_distanceLimit <= 3600) { Log("shoot distance: hooks skipped (stock range)"); return; }
    static const uint8_t expect[5] = {0x81, 0xec, 0xa8, 0x00, 0x00};   // @0x61ac10
    if (EnhancedHookEntry(SWAT_FN_BULLET_TRACE_AND_FIRE, expect, (void*)&ShootTraceAndFire))
        Log("shoot distance: extended first-contact range installed");
}
