// The ragdoll itself. A dead body is turned into 23 points (joints) that move under gravity:
//   - the hips and the chest are each a rigid piece joined by a spine that bends a little, and the
//     head is a rigid piece too; kept rigid by "shape matching" (best fit of their starting shape)
//   - arms and legs are chains of fixed-length segments
//   - joints only bend as far as a person's can: hips and shoulders within a range around the
//     body, knees and elbows one way only, ankles, wrists and the neck within a cone
//   - limbs and torso push each other apart, and every point is stopped by the level (the
//     game's own collision trace)
// Each frame the bone matrices are rebuilt from the points and handed to the game, which then
// draws the body in that pose.
#include "symbols.h"
#include "rag.h"
#include "vmath.h"

#ifdef RAG_HARNESS
float g_dbgTwist;
void HarnessPrint(const char*, float, float);
int g_dbgOff;   // test switches: 1 = no joint limits, 2 = no self collision, 4 = no level, 8 = no shape matching
#define DBG_OFF(bit) (g_dbgOff & (bit))
#else
#define DBG_OFF(bit) 0
#endif

namespace {

// ---- skeleton layout (3ds Max Biped, as SWAT 3 uses it) -----------------------------------
enum Bn { B_PELVIS, B_SPINE, B_SPINE1, B_SPINE2, B_NECK, B_HEAD, B_LCLAV, B_LUARM, B_LFARM, B_LHAND, B_RCLAV, B_RUARM,
          B_RFARM, B_RHAND, B_LTHIGH, B_LCALF, B_LFOOT, B_LTOE, B_RTHIGH, B_RCALF, B_RFOOT, B_RTOE, B_COUNT };
const int kTorsoBones[] = {B_PELVIS, B_SPINE, B_SPINE1, B_SPINE2, B_NECK, B_LCLAV, B_RCLAV};
const int kLowerBones[] = {B_PELVIS, B_SPINE};                                   // move with the hips
const int kUpperBones[] = {B_SPINE1, B_SPINE2, B_NECK, B_LCLAV, B_RCLAV};          // move with the chest

// points
enum Pt { P_PELVIS, P_SPINE1, P_CHEST, P_NECK, P_HEAD, P_HTOP, P_HSIDE,
          P_LSH, P_LEL, P_LWR, P_LTIP, P_RSH, P_REL, P_RWR, P_RTIP,
          P_LHIP, P_LKN, P_LAN, P_LTOE, P_RHIP, P_RKN, P_RAN, P_RTOE, NP };
const int kMaxPts = 48;   // solver arrays are sized for this; b->np is the live count
const int kMaxAtt = 16;   // extra-bone attachments (clavicles, ponytails, ...)
// PD motors (milestone 5): stiffness, damping and the hard per-step cap, in the pose layer
const float kMotorKp = 0.5f, kMotorKd = 0.1f, kMotorMaxStep = 0.12f;
// v2 solver model (RigidJoints=1): one rigid body per simulated bone and a joint
// to its nearest simulated ancestor. See notes/re/runtime/ragdoll-rigid-joints-plan.md.
const int kMaxRigid = 32, kMaxJoints = 32;
struct BoneBody { int bone; float invMass; float invInertia; Q q; V3 pos; };
struct RigidJoint {
    int parent, child;       // body indices (-1 = the root has no joint)
    int kind;                // 0 = ball (swing + twist), 1 = hinge
    int tag;                 // 0 other, 1 arm root, 2 arm hinge, 3 arm end, 4 leg root, 5 leg hinge, 6 leg end, 7 neck
    Q restRel;               // parent^-1 * child at the rest pose
    Q bindRel;               // parent^-1 * child at the model bind (T-)pose
    V3 axis;                 // joint axis in the parent's frame (from the rest pose)
    V3 e1;                   // first swing axis in the parent's frame (body front, from the rest pose)
    float swingCone, swingCone2;   // elliptical swing spans (radians) about e1 / e2
    float twistMin, twistMax;
    float hingeMin, hingeMax;
    V3 errPrev;              // last frame's angular error, for the motor's D term
};
const float kMass[NP] = {12, 8, 10, 3, 4, 1.5f, 1.5f, 3, 2, 1.2f, 0.5f, 3, 2, 1.2f, 0.5f, 4, 5, 2.5f, 0.8f, 4, 5, 2.5f, 0.8f};
const float kSelfR[NP] = {6, 6, 6.5f, 3.5f, 4.5f, 3.5f, 3, 3.5f, 2.5f, 2, 1.8f, 3.5f, 2.5f, 2, 1.8f, 4, 3.5f, 2.5f, 2, 4, 3.5f, 2.5f, 2};
const float kWorldR[NP] = {5, 4.5f, 5, 3, 4.5f, 2.5f, 1, 3, 2, 1.8f, 1.2f, 3, 2, 1.8f, 1.2f, 4, 2.5f, 2, 1.2f, 4, 2.5f, 2, 1.2f};
const int kGroup[NP] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 2, 2, 2, 0, 3, 3, 3, 0, 4, 4, 4};
const int kLowerPts[4] = {P_PELVIS, P_SPINE1, P_LHIP, P_RHIP};
const int kUpperPts[5] = {P_SPINE1, P_CHEST, P_NECK, P_LSH, P_RSH};
const int kHeadPts[4] = {P_NECK, P_HEAD, P_HTOP, P_HSIDE};

// limb chains: root point (on the torso) and three more; the bone moved by each segment
struct Chain { int pt[4]; int bone[3]; bool arm; bool left; };
const Chain kChains[4] = {
    {{P_LSH, P_LEL, P_LWR, P_LTIP}, {B_LUARM, B_LFARM, B_LHAND}, true, true},
    {{P_RSH, P_REL, P_RWR, P_RTIP}, {B_RUARM, B_RFARM, B_RHAND}, true, false},
    {{P_LHIP, P_LKN, P_LAN, P_LTOE}, {B_LTHIGH, B_LCALF, B_LFOOT}, false, true},
    {{P_RHIP, P_RKN, P_RAN, P_RTOE}, {B_RTHIGH, B_RCALF, B_RFOOT}, false, false},
};
const float kPi = 3.14159265f, kDeg = kPi / 180;
const float kLimitK = 0.5f;   // share of a joint-limit correction done per pass (softer = no jitter)

// joint ranges, degrees, measured from "straight down along the body":
//                      forward, outward, backward, across the body
const float kHipRange[4] = {115, 55, 25, 25};
const float kShoulderRange[4] = {175, 175, 55, 110};
const float kKneeMax = 150, kElbowMax = 150, kAnkleCone = 35, kWristCone = 75, kNeckCone = 55, kNeckTwist = 45;

enum State { S_WAIT, S_SIM, S_REST, S_LYING, S_OFF };

struct Cluster {
    int n; const int* idx;
    V3 rest[8];        // starting shape, relative to its centre of mass
    V3 com0, com;      // centre of mass at the start / now
    Q q;               // rotation since the start
};

struct Body {
    uint8_t* skel; uint8_t* chr; char name[33];
    int state;
    DWORD t0, tLying, lastHitTick;
    LARGE_INTEGER lastQpc;
    bool seen;
    // skeleton
    int nb; uint8_t* bones;
    int bi[B_COUNT];
    int parent[64];
    int role[64];                  // 0 = left to the game, 1 = hips, 2 = head, 3 = limb segment, 4 = chest
    Xf world0[64], local0[64];
    // points
    int np;                        // points in use (kMaxPts sized arrays below)
    V3 p[kMaxPts], v[kMaxPts], p0[kMaxPts];
    V3 lastP[kMaxPts]; bool lastValid; double lastT;
    V3 waitP0; float waitMinY; bool waitInit;   // S_WAIT settle tracking (death-pose capture)
    int stillFrames; DWORD stillSince; bool witnessedFall;      // stillSince: tick the pose went near-still
    DWORD restCheckT;                     // last S_REST support recheck tick
    DWORD restEnterT; bool restBaseSet, prevPenetrated; int supportStrikes;   // S_REST wake baselines
    bool settleActivated;                     // activated from the settled final death pose
    float invM[kMaxPts];
    float mass[kMaxPts], selfR[kMaxPts], worldR[kMaxPts];
    int group[kMaxPts];
    // extra non-finger bones (clavicles, ponytails, ...) as points tied to their
    // nearest mapped ancestor by a fixed distance
    int nAtt;
    int attParent[kMaxAtt], attPoint[kMaxAtt], attBone[kMaxAtt];
    float attLen[kMaxAtt];
    int bonePt[64];                // native bone -> point index (extras; -1 otherwise)
    // v2 solver model (built from the same skeleton; unused until RigidJoints=1)
    int nRigid, nJoints;
    BoneBody rigid[kMaxRigid];
    RigidJoint joints[kMaxJoints];
    int rigidOf[64];               // native bone -> rigid body index (-1 none)
    bool rigidStarted;
    float segLen[4][3];
    Cluster torso, upper, head;    // torso = the hips piece, upper = the chest piece
    Q qBone[B_COUNT];              // rotation of each moved bone since the start
    Q prevBone[B_COUNT]; bool prevBoneValid;   // last written qBone (orientation rate limiter)
    // the body's own directions at the start: up, its left, its front
    V3 up0, left0, front0;
    float limbExtra[4];            // hip / shoulder range widened when the start pose is outside it
    V3 bend0[4];                   // knee / elbow bend direction at the start
    float neckExtra;
    // effective joint maxima: the anatomical constants, widened (bounded) by the
    // ranges the game's own animation was seen to reach on this skeleton
    float kneeMax, elbowMax, ankleCone, wristCone, neckCone;
    float minDist[kMaxPts][kMaxPts];         // self collision: how close two points may get (less if they started closer)
    bool contact[kMaxPts];
    V3 planeN[kMaxPts]; float planeD[kMaxPts];   // surface a point rests against: n.p >= d
    float planeFull[kMaxPts];               // where d is heading (surface + the point's radius)
    float simTime, stillTime;
    // dying stumble: for a moment the body tries to stay up and steps to catch itself
    float muscleTime;              // how long the muscles last (0 = none)
    float legLen0[2];              // hip to ankle at the start (standing legs)
    int stepFoot; float stepT, stepDur, stepLift; V3 stepFrom, stepTo; int steps;
    bool planted[2]; V3 plantAnkle[2], plantToe[2];   // a foot standing on the floor stays where it is
    V3 snap[kMaxPts]; float snapTime; int stillCount;   // resting test: compare with a quarter second ago
    float jointBudget[kMaxPts];   // per step: how far joint-limit corrections may still move each point
    int probeT;                   // round-robin index for the inside-solid probe
    DWORD probeLast[kMaxPts];      // per-point cooldown for the probe
    int ptParent[kMaxPts];        // capsule collision: the point this one is joined to (-1 = none)
    float finWorst; int finPt;   // [RAGDBG] worst final-pass point move this body (log at rest)
    V3 startPelvis; float startHips;
    float spineLen;               // pelvis-to-chest distance at the start (the torso cannot come apart)
    float lastTwistLog;            // TEMP: twist diagnostics cadence
};

const int kMaxBodies = 48;
Body* g_bodies[kMaxBodies];
int g_nBodies;
DWORD g_lastScan;
DWORD g_lastInterTick;
bool g_loggedSkeleton, g_loggedFront;

struct Hit { uint8_t* chr; DWORD tick; V3 pos, from, dir; };
Hit g_hits[32];
int g_hitHead, g_hitCount;
int g_hitLogs;

double Now() {
    static LARGE_INTEGER f; if (!f.QuadPart) QueryPerformanceFrequency(&f);
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
}

// ---- game access --------------------------------------------------------------------------
uint8_t* Engine() {
    static uintptr_t test = TestAddr("RAG_TEST_ENGINE", 0);
    if (test) return (uint8_t*)test;
    return Readable((void*)SWAT_G_ENGINE, 4) ? *(uint8_t**)SWAT_G_ENGINE : nullptr;
}
bool IsChar(uint8_t* c) {
#ifndef RAG_HARNESS
    // A half-built object during mission load can have a garbage vtable that is still
    // mapped memory - calling through it jumps anywhere. Game vtables live in the exe.
    uint32_t vt = *(uint32_t*)c;
    if (vt < SWAT_EXE_BASE || vt >= SWAT_EXE_IMAGE_END) return false;
#endif
    typedef int(__thiscall * Fn)(void*, const char*);
    return ((Fn)g_fnIsClass)(c, "Char") != 0;
}
void RunFk(uint8_t* skel) {
    typedef void(__thiscall * Fn)(void*);
    ((Fn)g_fnFk)(skel);
}
// Level collision between two points. Characters are ignored (the trace may hit other bodies).
bool Trace(Body* b, const V3& from, const V3& to, V3* hit, V3* normal) {
    float res[20] = {};
    res[4] = 1e8f;
    float f[3] = {from.x, from.y, from.z}, t[3] = {to.x, to.y, to.z};
    typedef void(__cdecl * Fn)(float*, float*, float*, void*, int, int);
    ((Fn)g_fnTrace)(res, f, t, b->chr, g_rc.traceMask, 1);
    if (!(res[4] < 1e8f)) return false;
    uint8_t* ent = *(uint8_t**)&res[10];
    if (ent && Readable(ent, 0x40) && Readable(*(void**)ent, 8) && IsChar(ent)) return false;
    *hit = V3(res[0], res[1], res[2]);
    V3 n(res[7], res[8], res[9]);
    V3 d = to - from;
    if (Len(n) < 0.5f) n = Norm(-d, V3(0, 1, 0));
    else n = Norm(n);
    if (Dot(n, d) > 0) n = -n;    // facing the way we came from
    *normal = n;
    return true;
}
float FloorBelow(Body* b, const V3& p) {
    V3 h, n;
    if (Trace(b, p + V3(0, 2, 0), p - V3(0, 300, 0), &h, &n)) return p.y - h.y;
    return 999;
}

inline uint8_t* BoneRec(Body* b, int i) { return b->bones + i * 0x94; }
inline Xf ReadXf(const uint8_t* at) { Xf m; memcpy(&m, at, sizeof(Xf)); return m; }
Xf RootB(Body* b) {   // what the pelvis hangs from: a mirror in x, then the character's root matrix
    Xf root = ReadXf(b->skel + 0x58);
    Xf m = root;
    m.r[0] = -root.r[0];
    return m;
}

// ---- bone classification ---------------------------------------------------------------------
// The native skeleton is a 3ds Max Biped tree. We find the parts by walking it:
//   - the root is the pelvis
//   - the spine chain is the ancestor path of the head
//   - the arms start at the two children of the neck (clavicles), the legs at the
//     two non-spine children of the pelvis (thighs)
//   - each limb is then followed by its longest child (clavicle -> upper arm ->
//     forearm -> hand, thigh -> calf -> foot -> toe)
// Bone names are only anchors ("Head") and a left/right hint; anything else the
// hierarchy decides. Bones we do not use (fingers, ponytails, ...) keep role 0 and
// simply follow their parent in WritePose, so fingers stay attached to the hand.
static const char* BoneName(Body* b, int i, char* buf) {
    memcpy(buf, BoneRec(b, i), 20); buf[20] = 0;
    return buf;
}
static bool NameHas(const char* nm, const char* word) {   // case-insensitive substring
    size_t n = strlen(word);
    for (const char* p = nm; *p; p++) {
        size_t k = 0;
        while (k < n && p[k] && (p[k] | 32) == (word[k] | 32)) k++;
        if (k == n) return true;
    }
    return false;
}
static float BoneLen(Body* b, int i) {
    const float* t = (const float*)(BoneRec(b, i) + 0x48 + 0x24);
    return Sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
}
static int LongestChild(Body* b, int bone) {
    int best = -1; float bl = -1;
    for (int i = 0; i < b->nb; i++) {
        if (b->parent[i] != bone) continue;
        float l = BoneLen(b, i);
        if (l > bl) { bl = l; best = i; }
    }
    return best;
}
static bool IsLeft(Body* b, int bone) {
    char nm[21]; BoneName(b, bone, nm);
    if (NameHas(nm, " L ") || NameHas(nm, "left")) return true;
    if (NameHas(nm, " R ") || NameHas(nm, "right")) return false;
    // no side in the name: the lateral component of the parent-relative offset
    return ((const float*)(BoneRec(b, bone) + 0x48 + 0x24))[2] >= 0;
}
static bool Classify(Body* b) {
    const char* why = nullptr;
    int head = -1;
    char nm[21];
    for (int i = 0; i < b->nb; i++) { BoneName(b, i, nm); if (NameHas(nm, "head")) { head = i; break; } }
    if (head < 0) why = "no head bone";
    int chain[8], nc = 0;
    if (head >= 0) for (int i = head; i >= 0 && nc < 8; i = b->parent[i]) chain[nc++] = i;
    if (head >= 0 && nc < 5) why = "spine chain too short";
    if (why) { Log("'%s': %s - left to the game", b->name, why); return false; }
    b->bi[B_HEAD] = chain[0];
    b->bi[B_NECK] = chain[1];
    b->bi[B_PELVIS] = chain[nc - 1];
    b->bi[B_SPINE2] = chain[2];
    b->bi[B_SPINE1] = chain[nc - 3];
    b->bi[B_SPINE] = chain[nc - 2];
    // arms: the neck's children other than the head
    int arm[2], na = 0;
    for (int i = 0; i < b->nb && na < 2; i++)
        if (b->parent[i] == b->bi[B_NECK] && i != b->bi[B_HEAD]) arm[na++] = i;
    // legs: the pelvis's children other than the spine
    int leg[2], nl = 0;
    for (int i = 0; i < b->nb && nl < 2; i++)
        if (b->parent[i] == b->bi[B_PELVIS] && i != b->bi[B_SPINE]) leg[nl++] = i;
    if (na != 2 || nl != 2) {
        Log("'%s': expected 2 arms and 2 legs at the neck/pelvis (got %d/%d) - left to the game", b->name, na, nl);
        return false;
    }
    bool leftArm = IsLeft(b, arm[0]), leftLeg = IsLeft(b, leg[0]);
    int clav[2] = {arm[leftArm ? 0 : 1], arm[leftArm ? 1 : 0]};      // [0] = left
    int thigh[2] = {leg[leftLeg ? 0 : 1], leg[leftLeg ? 1 : 0]};
    b->bi[B_LCLAV] = clav[0]; b->bi[B_RCLAV] = clav[1];
    b->bi[B_LTHIGH] = thigh[0]; b->bi[B_RTHIGH] = thigh[1];
    for (int side = 0; side < 2; side++) {
        int ua = LongestChild(b, clav[side]);
        int fa = ua >= 0 ? LongestChild(b, ua) : -1;
        int hd = fa >= 0 ? LongestChild(b, fa) : -1;
        int cf = thigh[side] >= 0 ? LongestChild(b, thigh[side]) : -1;
        int ft = cf >= 0 ? LongestChild(b, cf) : -1;
        int to = ft >= 0 ? LongestChild(b, ft) : -1;
        if (ua < 0 || fa < 0 || hd < 0 || cf < 0 || ft < 0 || to < 0) {
            Log("'%s': incomplete %s limb chain - left to the game", b->name, side ? "right" : "left");
            return false;
        }
        b->bi[side ? B_RUARM : B_LUARM] = ua; b->bi[side ? B_RFARM : B_LFARM] = fa; b->bi[side ? B_RHAND : B_LHAND] = hd;
        b->bi[side ? B_RCALF : B_LCALF] = cf; b->bi[side ? B_RFOOT : B_LFOOT] = ft; b->bi[side ? B_RTOE : B_LTOE] = to;
    }
    return true;
}

// ---- body setup ---------------------------------------------------------------------------
static void BuildRigid(Body* b);   // v2 model builder (defined below)
static void RigidStart(Body* b);   // v2 joint state from the activation pose (defined below)
bool Prepare(Body* b) {
    int nb = *(int*)(b->skel + 0x54);
    uint8_t* bones = *(uint8_t**)(b->skel + 0x50);
    if (nb < 1 || nb > 64 || !Readable(bones, nb * 0x94)) {
        Log("'%s': unusual skeleton (%d bones) - left to the game", b->name, nb);
        return false;
    }
    b->nb = nb; b->bones = bones;
    for (int k = 0; k < B_COUNT; k++) b->bi[k] = -1;
    for (int i = 0; i < nb; i++) {
        int par = *(uint16_t*)(BoneRec(b, i) + 0x14);
        b->parent[i] = par == 0xffff ? -1 : par;
        if (par != 0xffff && par >= i) { Log("'%s': unexpected bone order - left to the game", b->name); return false; }
        b->role[i] = 0;
    }
    if (!Classify(b)) return false;
    if (b->parent[b->bi[B_PELVIS]] != -1) { Log("'%s': unexpected bone order - left to the game", b->name); return false; }
    for (int k : kLowerBones) b->role[b->bi[k]] = 1;
    for (int k : kUpperBones) b->role[b->bi[k]] = 4;
    b->role[b->bi[B_HEAD]] = 2;
    for (auto& c : kChains) for (int k = 0; k < 3; k++) b->role[b->bi[c.bone[k]]] = 3;
    b->np = NP;
    for (int i = 0; i < NP; i++) { b->mass[i] = kMass[i]; b->selfR[i] = kSelfR[i]; b->worldR[i] = kWorldR[i]; b->group[i] = kGroup[i]; }
    // Every bone the semantic points already cover keeps its point; other non-finger
    // bones (clavicles, ponytails, ...) get a point of their own, tied by a fixed
    // distance to the nearest mapped ancestor. Fingers stay rigidly on the hand.
    for (int i = 0; i < 64; i++) b->bonePt[i] = -1;
    static const int kPtBone[NP] = {
        B_PELVIS, B_SPINE1, B_SPINE2, B_NECK, B_HEAD, -1, -1, B_LUARM, B_LFARM, B_LHAND, B_RUARM, B_RFARM,
        B_RHAND, -1, B_LTHIGH, B_LCALF, B_LFOOT, B_LTOE, B_RTHIGH, B_RCALF, B_RFOOT, B_RTOE, -1};
    for (int k = 0; k < NP; k++) if (kPtBone[k] >= 0) b->bonePt[b->bi[kPtBone[k]]] = k;
    b->nAtt = 0;
    char nm[21];
    for (int i = 0; i < nb && g_rc.extraBones && b->np < kMaxPts && b->nAtt < kMaxAtt; i++) {
        if (b->bonePt[i] >= 0) continue;
        BoneName(b, i, nm);
        if (NameHas(nm, "finger")) continue;   // fingers follow the hand
        int anc = b->parent[i];
        while (anc >= 0 && b->bonePt[anc] < 0) anc = b->parent[anc];
        if (anc < 0) continue;
        int idx = b->np++;
        float L = BoneLen(b, i);
        b->mass[idx] = Fmin(Fmax(L * 0.35f, 0.3f), 2.5f);
        b->selfR[idx] = Fmin(Fmax(L * 0.25f, 1.0f), 3.5f);
        b->worldR[idx] = Fmin(Fmax(L * 0.15f, 0.5f), 2.0f);
        b->group[idx] = 0;   // no self-collision for extras
        b->bonePt[i] = idx;
        b->role[i] = 5;
        b->attParent[b->nAtt] = b->bonePt[anc];
        b->attPoint[b->nAtt] = idx;
        b->attBone[b->nAtt] = i;
        b->attLen[b->nAtt] = L;   // refined at activation from the real pose
        b->nAtt++;
    }
    b->kneeMax = kKneeMax; b->elbowMax = kElbowMax; b->ankleCone = kAnkleCone;
    b->wristCone = kWristCone; b->neckCone = kNeckCone;
    // capsule collision: each point's segment partner (limb chain, spine, head, extras)
    for (int i = 0; i < b->np; i++) b->ptParent[i] = -1;
    for (auto& c : kChains) for (int k = 1; k < 4; k++) b->ptParent[c.pt[k]] = c.pt[k - 1];
    b->ptParent[P_SPINE1] = P_PELVIS; b->ptParent[P_CHEST] = P_SPINE1; b->ptParent[P_NECK] = P_CHEST;
    b->ptParent[P_HEAD] = P_NECK; b->ptParent[P_HTOP] = P_HEAD; b->ptParent[P_HSIDE] = P_HEAD;
    for (int k = 0; k < b->nAtt; k++) b->ptParent[b->attPoint[k]] = b->attParent[k];
    BuildRigid(b);
    if (!g_loggedSkeleton) { g_loggedSkeleton = true; Log("skeleton: %d bones, %d points, %d extra attachments", nb, b->np, b->nAtt); }
    return true;
}

// ---- rigid-joint model (v2) -----------------------------------------------------------------
// Built from the same native skeleton: one body per bone that has a point, one joint to
// the nearest body ancestor. Limits reuse the anatomical constants of the point model,
// keyed by what the bone is in the chains. No simulation yet (RigidJoints=1 milestone 2).
static Q QFromBasis(const Xf& m) {   // rotation part of a bone matrix (rows = images of the axes)
    float m00 = m.r[0].x, m01 = m.r[1].x, m02 = m.r[2].x;
    float m10 = m.r[0].y, m11 = m.r[1].y, m12 = m.r[2].y;
    float m20 = m.r[0].z, m21 = m.r[1].z, m22 = m.r[2].z;
    float tr = m00 + m11 + m22;
    Q q;
    if (tr > 0) {
        float s = Sqrt(tr + 1.0f) * 2;
        q = Q(0.25f * s, (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s);
    } else if (m00 > m11 && m00 > m22) {
        float s = Sqrt(1.0f + m00 - m11 - m22) * 2;
        q = Q((m21 - m12) / s, 0.25f * s, (m01 + m10) / s, (m02 + m20) / s);
    } else if (m11 > m22) {
        float s = Sqrt(1.0f + m11 - m00 - m22) * 2;
        q = Q((m02 - m20) / s, (m01 + m10) / s, 0.25f * s, (m12 + m21) / s);
    } else {
        float s = Sqrt(1.0f + m22 - m00 - m11) * 2;
        q = Q((m10 - m01) / s, (m02 + m20) / s, (m12 + m21) / s, 0.25f * s);
    }
    return Normalize(q);
}

// Bind-pose rotation of a bone: the quaternion the GSM loader wrote at record+0x78
// (notes/re/models/gsm-models.md). Animation playback recomposes the +0x48 local matrix every
// frame but never touches +0x78, so this is the true rest rotation even mid-animation.
// Returns false when the data is unusable (zero/non-unit) so callers can fall back.
static bool BindLocalQ(Body* b, int bone, Q* out) {
    const float* q = (const float*)(BoneRec(b, bone) + 0x78);
    float l2 = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    if (!(l2 > 0.25f && l2 < 4.0f)) return false;
    *out = Normalize(Q(q[3], q[0], q[1], q[2]));
    return true;
}

static void BuildRigid(Body* b) {
    b->nRigid = b->nJoints = 0;
    for (int i = 0; i < 64; i++) b->rigidOf[i] = -1;
    for (int i = 0; i < b->nb && b->nRigid < kMaxRigid; i++) {
        if (b->bonePt[i] < 0) continue;          // only bones the point model simulates
        if (b->role[i] == 5) continue;           // extra bones (clavicles, ponytails) follow their parent; no rigid joint needed
        BoneBody& bb = b->rigid[b->nRigid];
        bb.bone = i;
        float L = BoneLen(b, i);
        if (L < 0.01f) L = 0.01f;
        float m = Fmax(b->mass[b->bonePt[i]], 0.1f);
        bb.invMass = 1.0f / m;
        bb.invInertia = 1.0f / (m * L * L * 0.1f + 0.01f);   // rod about the joint
        b->rigidOf[i] = b->nRigid++;
    }
    for (int k = 0; k < b->nRigid && b->nJoints < kMaxJoints; k++) {
        int bone = b->rigid[k].bone;
        int anc = b->parent[bone];
        while (anc >= 0 && b->rigidOf[anc] < 0) anc = b->parent[anc];
        if (anc < 0) continue;                   // the root body has no joint
        RigidJoint& j = b->joints[b->nJoints++];
        j.parent = b->rigidOf[anc];
        j.child = k;
        j.kind = 0;
        j.tag = 0;
        j.restRel = QFromBasis(ReadXf(BoneRec(b, bone) + 0x48));
        float cone = 60 * kDeg, twist = 30 * kDeg;
        for (int ci = 0; ci < 4; ci++) {
            const Chain& c = kChains[ci];
            int rootB = b->bi[c.bone[0]], midB = b->bi[c.bone[1]], endB = b->bi[c.bone[2]];
            if (rootB == bone) { cone = (c.arm ? kShoulderRange[0] : kHipRange[0]) * kDeg; twist = 45 * kDeg; j.tag = ci < 2 ? 1 : 4; j.swingCone2 = Fmax(c.arm ? kShoulderRange[1] : kHipRange[1], c.arm ? kShoulderRange[3] : kHipRange[3]) * kDeg; }
            else if (midB == bone) { j.kind = 1; cone = (c.arm ? kElbowMax : kKneeMax) * kDeg; twist = 0; j.tag = ci < 2 ? 2 : 5; }
            else if (endB == bone) { cone = (c.arm ? kWristCone : kAnkleCone) * kDeg; twist = 20 * kDeg; j.tag = ci < 2 ? 3 : 6; }
        }
        for (int s = 0; s < 3; s++) if (bone == b->bi[B_SPINE + s]) { cone = 35 * kDeg; twist = 25 * kDeg; }
        if (bone == b->bi[B_NECK]) { cone = kNeckCone * kDeg; twist = kNeckTwist * kDeg; j.tag = 7; }
        if (bone == b->bi[B_HEAD]) { cone = 30 * kDeg; twist = kNeckTwist * kDeg; }
        j.swingCone = cone;
        j.swingCone2 = j.swingCone2 > 0 ? j.swingCone2 : cone;   // circular unless set above
        j.twistMin = -twist; j.twistMax = twist;
        j.hingeMin = 0; j.hingeMax = cone;
    }
}

// Rest-relative joint state from the activation pose: orientations of every bone body,
// the joint axes (in each parent's frame) and the rest-relative rotations.
// Uses the bind pose (T-pose) from the GSM loader to find the stable anatomical twist
// axes, but keeps the orientations relative to the activation pose to prevent snapping.
static void RigidStart(Body* b) {
    for (int k = 0; k < b->nRigid; k++) {
        const Xf& w = b->world0[b->rigid[k].bone];
        b->rigid[k].q = QFromBasis(w);
        b->rigid[k].pos = w.t;
    }

    Q bindQ[64];
    bool bindOk[64];
    Q rootQ = QFromBasis(RootB(b));
    for (int i = 0; i < b->nb; i++) {
        Q lq;
        bindOk[i] = BindLocalQ(b, i, &lq);
        bindQ[i] = !bindOk[i] ? Q() : (b->parent[i] < 0 ? Mul(rootQ, lq) : Mul(bindQ[b->parent[i]], lq));
    }

    for (int j = 0; j < b->nJoints; j++) {
        RigidJoint& rj = b->joints[j];
        int pb = b->rigid[rj.parent].bone, cb = b->rigid[rj.child].bone;
        rj.restRel = Mul(Conj(b->rigid[rj.parent].q), b->rigid[rj.child].q);

        // the joint's twist axis: use the death-pose bone direction (matches point solver's roll)
        // bind pose is only used as a stable fallback when death-pose data is degenerate
        V3 ax = Norm(b->world0[cb].r[0],
                     Norm(b->rigid[rj.child].pos - b->rigid[rj.parent].pos, V3(1, 0, 0)));
        ax = Rot(Conj(b->rigid[rj.parent].q), ax);
        rj.axis = ax;
        // store bindRel for future limit-range tuning (not used for axis)
        if (bindOk[pb] && bindOk[cb]) {
            rj.bindRel = Mul(Conj(bindQ[pb]), bindQ[cb]);
        } else {
            rj.bindRel = Q();  // identity, no bind data
        }

        // the swing ellipse is aligned with the body: front vs side
        V3 f = Rot(Conj(b->rigid[rj.parent].q), b->front0);
        rj.e1 = Norm(f - rj.axis * Dot(f, rj.axis), Norm(Cross(rj.axis, V3(0, 1, 0))));
    }
    b->rigidStarted = true;
}

// The point solver's effective limits (anatomical + animation-sampled widening) must
// mean the same thing to the rigid joints, or SampledLimits would silently do nothing
// in RigidJoints mode.
static void SyncJointLimits(Body* b) {
    for (int j = 0; j < b->nJoints; j++) {
        RigidJoint& rj = b->joints[j];
        switch (rj.tag) {
        case 1: rj.swingCone = kShoulderRange[0] * kDeg + b->limbExtra[0];
                rj.swingCone2 = Fmax(kShoulderRange[1], kShoulderRange[3]) * kDeg + b->limbExtra[0]; break;
        case 4: rj.swingCone = kHipRange[0] * kDeg + b->limbExtra[2];
                rj.swingCone2 = Fmax(kHipRange[1], kHipRange[3]) * kDeg + b->limbExtra[2]; break;
        case 2: rj.hingeMax = b->elbowMax * kDeg; break;
        case 5: rj.hingeMax = b->kneeMax * kDeg; break;
        case 3: rj.swingCone = b->wristCone * kDeg; break;
        case 6: rj.swingCone = b->ankleCone * kDeg; break;
        case 7: rj.swingCone = b->neckCone * kDeg + b->neckExtra; break;
        }
    }
}

static float QAngleDeg(const Q& q) { float w = q.w < 0 ? -q.w : q.w; if (w > 1) w = 1; return 2 * Acos(w) / kDeg; }

// Project one joint inside its swing/twist (or hinge) limits. The correction is shared
// between parent and child by inverse inertia. Returns the over-limit angle before the
// correction (degrees), so a test can see that there was something to fix.
// twistOnly: clamp only the roll about the bone axis. Used by the pose write path: there
// the bone's position is fixed by the ragdoll points, so rotating its direction (swing)
// would tear the bone away from its child point and stretch the mesh. The point solver
// already enforces the swing ranges.
static float ProjectJoint(RigidJoint& rj, BoneBody& pb, BoneBody& cb, bool twistOnly = false) {
    Q rel = Mul(Conj(pb.q), cb.q);
    Q dev = Mul(Conj(rj.restRel), rel);          // deviation from the rest pose: limits act on this
    float d = dev.x * rj.axis.x + dev.y * rj.axis.y + dev.z * rj.axis.z;
    Q tw = Normalize(Q(dev.w, rj.axis.x * d, rj.axis.y * d, rj.axis.z * d));
    if (tw.w < 0) tw = Q(-tw.w, -tw.x, -tw.y, -tw.z);
    Q sw = Normalize(Mul(dev, Conj(tw)));
    float swDeg = QAngleDeg(sw), twDeg = QAngleDeg(tw);
    float twSigned = (tw.x * rj.axis.x + tw.y * rj.axis.y + tw.z * rj.axis.z) < 0 ? -twDeg : twDeg;
    float coneDeg = rj.swingCone / kDeg, twMinDeg = rj.twistMin / kDeg, twMaxDeg = rj.twistMax / kDeg;
    float twClamp = rj.kind == 1 ? 0 : (twSigned < twMinDeg ? twMinDeg : twSigned > twMaxDeg ? twMaxDeg : twSigned);
    // elliptical swing cone: the limit depends on which way the swing points (Bullet's
    // swingSpan1/2), in the body-aligned basis captured at the start
    V3 swAx = Norm(V3(sw.x, sw.y, sw.z), rj.e1), e2 = Cross(rj.axis, rj.e1);
    float c1 = Dot(swAx, rj.e1), c2 = Dot(swAx, e2);
    float sp1 = rj.swingCone / kDeg, sp2 = rj.swingCone2 / kDeg;
    if (sp1 < 1e-3f) sp1 = 1e-3f;
    if (sp2 < 1e-3f) sp2 = 1e-3f;
    float coneEff = 1.0f / Sqrt((c1 * c1) / (sp1 * sp1) + (c2 * c2) / (sp2 * sp2) + 1e-9f);
    float swClamp = twistOnly ? swDeg : (swDeg > coneEff ? coneEff : swDeg);
    float excess = Fabs(twSigned - twClamp) + (swDeg - swClamp);
    if (excess < 1e-3f) return 0;
    V3 swAxis = Norm(V3(sw.x, sw.y, sw.z), V3(1, 0, 0));
    Q want = Mul(AxisAngle(swAxis, swClamp * kDeg), AxisAngle(rj.axis, twClamp * kDeg));
    cb.q = Normalize(Mul(pb.q, Mul(rj.restRel, want)));   // clamp the relative pose, keep the parent (4b: share it)
    return excess;
}

static void ProjectJointLimits(Body* b) {
    if (!b->rigidStarted) RigidStart(b);
    for (int j = 0; j < b->nJoints; j++)
        ProjectJoint(b->joints[j], b->rigid[b->joints[j].parent], b->rigid[b->joints[j].child]);
}

// ---- animation-sampled joint ranges (stage 3) ------------------------------------------------
// While a character is still animated by the game, SKIN_UPDATE runs every frame with its
// skeleton in hand. We measure the joint angles reached there (throttled to 20 Hz) and keep
// the maximum per skeleton. At death the ragdoll reads them: a joint the game's own
// animation reaches beyond our anatomical constant gets a wider effective limit. Bounded on
// purpose - a ragdoll may be looser than the animation, but never much different.
struct AnimRange {
    uint8_t* skel;
    DWORD last;
    int frames;
    int nb;
    uint8_t* bones;
    int bi[B_COUNT];
    float ball[4];    // max flexion, degrees: hip L/R, shoulder L/R
    float hinge[4];   // knee L/R, elbow L/R
    float cone[4];    // ankle L/R, wrist L/R
    float neck;
};
static AnimRange g_ranges[16];

static float AngleDeg(const V3& a, const V3& b) {
    float l = Len(a) * Len(b);
    if (l < 1e-6f) return 0;
    float c = Dot(a, b) / l;
    c = c > 1 ? 1 : c < -1 ? -1 : c;
    return Acos(c) * (180.0f / kPi);
}
static float BendDeg(const V3& a, const V3& b, const V3& c) { return AngleDeg(b - a, c - b); }

static AnimRange* RangeFor(uint8_t* skel, bool create) {
    AnimRange* oldest = &g_ranges[0];
    for (auto& r : g_ranges) {
        if (r.skel == skel) return &r;
        if (r.last < oldest->last) oldest = &r;
    }
    if (!create) return nullptr;
    memset(oldest, 0, sizeof(*oldest));
    oldest->skel = skel;
    return oldest;
}

static void SampleAnim(uint8_t* skel) {
    for (int i = 0; i < g_nBodies; i++)
        if (g_bodies[i]->skel == skel && (g_bodies[i]->state == S_SIM || g_bodies[i]->state == S_REST)) return;   // our own pose
    DWORD tick = GetTickCount();
    AnimRange* r = RangeFor(skel, false);
    if (r && tick - r->last < 50) return;
    if (!r) {
        r = RangeFor(skel, true);
        static Body tmp;
        memset(&tmp, 0, sizeof(tmp));
        tmp.skel = skel;
        if (!Prepare(&tmp)) { r->last = tick; return; }   // not a usable character skeleton
        for (int k = 0; k < B_COUNT; k++) r->bi[k] = tmp.bi[k];
        r->nb = tmp.nb;
        r->bones = tmp.bones;
    }
    r->last = tick;
    if (!r->bones) return;
    Xf w[64];
    for (int i = 0; i < r->nb; i++) w[i] = ReadXf(r->bones + i * 0x94 + 0x18);
    auto T = [&](int k) { return w[r->bi[k]].t; };
    V3 up = Norm(T(B_SPINE2) - T(B_PELVIS), V3(0, 1, 0)), down = -up;
    for (int side = 0; side < 2; side++) {
        int ar = side ? B_RUARM : B_LUARM, am = side ? B_RFARM : B_LFARM, ae = side ? B_RHAND : B_LHAND;
        int lr = side ? B_RTHIGH : B_LTHIGH, lm = side ? B_RCALF : B_LCALF, le = side ? B_RFOOT : B_LFOOT, lt = side ? B_RTOE : B_LTOE;
        float v;
        v = AngleDeg(T(am) - T(ar), down); if (v > r->ball[2 + side]) r->ball[2 + side] = v;
        v = AngleDeg(T(lm) - T(lr), down); if (v > r->ball[side]) r->ball[side] = v;
        v = BendDeg(T(lr), T(lm), T(le)); if (v > r->hinge[side]) r->hinge[side] = v;
        v = BendDeg(T(ar), T(am), T(ae)); if (v > r->hinge[2 + side]) r->hinge[2 + side] = v;
        v = BendDeg(T(lm), T(le), T(lt)); if (v > r->cone[side]) r->cone[side] = v;
        v = AngleDeg(T(ae) - T(am), w[r->bi[ae]].r[0]); if (v > r->cone[2 + side]) r->cone[2 + side] = v;
    }
    float nv = BendDeg(T(B_SPINE2), T(B_NECK), T(B_HEAD));
    if (nv > r->neck) r->neck = nv;
    r->frames++;
}

void PointsFromWorld(Body* b, const Xf* w, V3* p) {
    auto W = [&](int k) -> const Xf& { return w[b->bi[k]]; };
    p[P_PELVIS] = W(B_PELVIS).t; p[P_SPINE1] = W(B_SPINE1).t; p[P_CHEST] = W(B_SPINE2).t; p[P_NECK] = W(B_NECK).t;
    const Xf& hd = W(B_HEAD);
    // three head points that are not in a line, so the head's turn is always clear
    V3 hx = Norm(hd.r[0]), hy = Norm(hd.r[1], V3(0, 0, 1)), hz = Norm(Cross(hx, hy), V3(1, 0, 0));
    p[P_HEAD] = hd.t; p[P_HTOP] = hd.t + hx * 7 + hz * 2.5f; p[P_HSIDE] = hd.t + hx * 3 + hy * 3.5f;
    for (auto& c : kChains) {
        p[c.pt[0]] = W(c.bone[0]).t; p[c.pt[1]] = W(c.bone[1]).t; p[c.pt[2]] = W(c.bone[2]).t;
        if (c.arm) p[c.pt[3]] = W(c.bone[2]).t + Norm(W(c.bone[2]).r[0]) * 6;
        else p[c.pt[3]] = W(c.left ? B_LTOE : B_RTOE).t;
    }
    for (int k = 0; k < b->nAtt; k++) p[b->attPoint[k]] = w[b->attBone[k]].t;
}

void ReadWorld(Body* b, Xf* w) {
    for (int i = 0; i < b->nb; i++) w[i] = ReadXf(BoneRec(b, i) + 0x18);
}

void InitCluster(Body* b, Cluster& c, const int* idx, int n) {
    c.n = n; c.idx = idx;
    V3 com; float m = 0;
    for (int i = 0; i < n; i++) { com += b->p[idx[i]] * b->mass[idx[i]]; m += b->mass[idx[i]]; }
    com *= 1.0f / m;
    c.com0 = c.com = com;
    for (int i = 0; i < n; i++) c.rest[i] = b->p[idx[i]] - com;
    c.q = Q();
}

// Best rotation of the starting shape onto the points now, then put the points on that shape.
void ShapeMatch(Body* b, Cluster& c) {
    V3 com; float m = 0;
    for (int i = 0; i < c.n; i++) { com += b->p[c.idx[i]] * b->mass[c.idx[i]]; m += b->mass[c.idx[i]]; }
    com *= 1.0f / m;
    V3 a[3];   // columns of A = sum m (p - com) rest^T
    for (int i = 0; i < c.n; i++) {
        V3 d = (b->p[c.idx[i]] - com) * b->mass[c.idx[i]];
        const V3& r = c.rest[i];
        a[0] += d * r.x; a[1] += d * r.y; a[2] += d * r.z;
    }
    Q q = c.q;
    for (int it = 0; it < 10; it++) {
        V3 r0 = Rot(q, V3(1, 0, 0)), r1 = Rot(q, V3(0, 1, 0)), r2 = Rot(q, V3(0, 0, 1));
        V3 om = Cross(r0, a[0]) + Cross(r1, a[1]) + Cross(r2, a[2]);
        float den = Fabs(Dot(r0, a[0]) + Dot(r1, a[1]) + Dot(r2, a[2])) + 1e-9f;
        om *= 1.0f / den;
        float w = Len(om);
        if (w < 1e-7f) break;
        q = Normalize(Mul(AxisAngle(om * (1.0f / w), w), q));
    }
    // never turn by more than a little per pass: a squashed shape can otherwise fit "flipped over"
    Q dq = Mul(q, Conj(c.q));
    float dang = 2 * Atan2(Sqrt(dq.x * dq.x + dq.y * dq.y + dq.z * dq.z), dq.w < 0 ? -dq.w : dq.w);
    if (dang > 0.5f) { q = c.q; dang = 0; }   // reject implausible re-fits: a >29 deg jump in one pass is the degenerate-shape artifact (chest squashed/rolled), not real motion
    if (dang > 0.1f) q = Normalize(Mul(Partial(dq, 0.1f / dang), c.q));
    if (b->settleActivated) {
        // Settled final poses must not roll over: the near-planar torso/head clusters can
        // fit a flipped rotation through degenerate configurations, and reprojection then
        // rolls the whole body face-up -> face-down over a second (observed 2026-12-23).
        float qw = q.w < 0 ? -q.w : q.w;
        float qs = Sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
        float tot = 2 * Atan2(qs, qw > 1 ? 1 : qw);
        const float kMaxSettleTilt = 0.10f;   // ~6 deg from the captured orientation: the capture is already the final rest pose, and small clusters (head is ~7 units) turn a lot per unit of point drift
        if (tot > kMaxSettleTilt) q = Normalize(Partial(q, kMaxSettleTilt / tot));
    }
    if (g_rc.angularDamp > 0) {
        // Angular damping (the reference ragdoll runs Bullet's ~0.45): keep only part of
        // this pass's rotation, so spinning limbs bleed energy instead of rotating forever.
        float keep = 1.f - g_rc.angularDamp / 100.f;
        Q d = Mul(q, Conj(c.q));
        if (d.w < 0) d = Q(-d.w, -d.x, -d.y, -d.z);
        q = Normalize(Mul(Partial(d, keep), c.q));
    }
    c.q = q; c.com = com;
    for (int i = 0; i < c.n; i++) b->p[c.idx[i]] = com + Rot(q, c.rest[i]);
}

// Rotation of each moved bone since the start, from the points now
// Clamp the twist (roll about the bone's own axis) of a rotation: swing-twist
// decomposition, keeping the swing and bounding the twist.
static Q ClampTwist(const Q& q, const V3& axis, float maxRad) {
    float d = q.x * axis.x + q.y * axis.y + q.z * axis.z;
    Q tw = Normalize(Q(q.w, axis.x * d, axis.y * d, axis.z * d));
    if (tw.w < 0) tw = Q(-tw.w, -tw.x, -tw.y, -tw.z);
    float ang = 2 * Acos(tw.w < 1 ? tw.w : 1);
    if (ang <= maxRad) return q;
    Q swing = Mul(q, Conj(tw));
    float s = Sin(maxRad * 0.5f), c = Cos(maxRad * 0.5f);
    return Normalize(Mul(swing, Q(c, axis.x * s, axis.y * s, axis.z * s)));
}
void UpdateBoneRotations(Body* b) {
    for (int k : kLowerBones) b->qBone[k] = b->torso.q;
    for (int k : kUpperBones) b->qBone[k] = b->upper.q;
    b->qBone[B_HEAD] = b->head.q;
    for (int ci = 0; ci < 4; ci++) {
        const Chain& c = kChains[ci];
        Q par = c.arm ? b->upper.q : b->torso.q;
        // elbow/knee hinge axis in the rest frame: across the bend (upper direction x bend direction)
        V3 d0u = Norm(b->p0[c.pt[1]] - b->p0[c.pt[0]]);
        V3 axis0 = Norm(Cross(d0u, b->bend0[ci]), V3(1, 0, 0));
        for (int k = 0; k < 3; k++) {
            V3 d0 = Norm(b->p0[c.pt[k + 1]] - b->p0[c.pt[k]]);
            V3 pred = Rot(par, d0);
            V3 act = Norm(b->p[c.pt[k + 1]] - b->p[c.pt[k]], pred);
            if (k == 0) {
                par = Normalize(Mul(Swing(pred, act), par));   // ball joint: shortest arc from the torso frame
            } else {
                // Hinge joints (elbow/knee, then wrist/ankle): rotate about the anatomical
                // hinge axis transported by the parent bone, not by the shortest arc. The
                // shortest arc rolls the hand/foot frame around the bone axis (palm
                // backwards, fingers flipped) even when the bend angle itself is legal,
                // and snaps when the swing nears 180 degrees. A small aim swing on top
                // still tracks out-of-plane motion from the solver.
                V3 axisW = Rot(par, axis0);
                float th = Atan2(Dot(Cross(pred, act), axisW), Dot(pred, act));
                Q ref = Mul(AxisAngle(axisW, th), par);
                if (k == 2) {
                    par = ref;   // end effector (hand/foot): hinge only - the aim swing on the
                                 // short (synthetic 6u) hand segment mostly injects roll noise
                } else {
                    V3 pred2 = Rot(ref, d0);
                    par = Normalize(Mul(Swing(pred2, act), ref));
                }
            }
            b->qBone[c.bone[k]] = (g_rc.twistClamp && !g_rc.rigidJoints) ? ClampTwist(par, d0, (k == 0 ? 45.f : 30.f) * kDeg) : par;
        }
    }
}

// Turn the points from index `from` of a chain about `pivot`
void TurnChain(Body* b, const Chain& c, int from, const V3& pivot, const Q& q) {
    for (int k = from; k < 4; k++) b->p[c.pt[k]] = pivot + Rot(q, b->p[c.pt[k]] - pivot);
}

float RangeAt(const float* r, float ca, float sa) {   // elliptical blend of the four limits (radians)
    float a = (ca >= 0 ? r[0] : r[2]) * kDeg, o = (sa >= 0 ? r[1] : r[3]) * kDeg;
    float x = ca / a, y = sa / o;
    return 1.0f / Sqrt(x * x + y * y + 1e-12f);
}
// Angle of a limb from straight down, and its direction around the body
void LimbAngles(Body* b, const Chain& c, const V3& d, float* phi, float* ca, float* sa, V3* U, V3* F, V3* O) {
    const Q& tq = c.arm ? b->upper.q : b->torso.q;
    *U = Rot(tq, b->up0);
    V3 L = Rot(tq, b->left0);
    *F = Rot(tq, b->front0);
    *O = c.left ? L : -L;
    V3 down = -*U;
    float cd = Dot(d, down); cd = cd > 1 ? 1 : cd < -1 ? -1 : cd;
    *phi = Acos(cd);
    float fx = Dot(d, *F), ox = Dot(d, *O);
    float l = Sqrt(fx * fx + ox * ox);
    if (l < 1e-5f) { *ca = 1; *sa = 0; } else { *ca = fx / l; *sa = ox / l; }
}

// Axial roll of a limb: how far its bend plane has turned around the limb since the
// start (degrees, signed). 0 = the rest pose's roll.
static float RollDeg(Body* b, int ci) {    const Chain& c = kChains[ci];
    V3 u0 = Norm(b->p0[c.pt[1]] - b->p0[c.pt[0]]);
    V3 v0 = Norm(b->p0[c.pt[2]] - b->p0[c.pt[1]]);
    V3 n0 = Norm(Cross(u0, v0), V3(0, 1, 0));
    V3 u = Norm(b->p[c.pt[1]] - b->p[c.pt[0]]);
    V3 v = Norm(b->p[c.pt[2]] - b->p[c.pt[1]]);
    V3 n = Norm(Cross(u, v), n0);
    V3 nT0 = Rot(Swing(u0, u), n0);
    V3 nT = Norm(nT0 - u * Dot(nT0, u), n0);
    V3 nP = Norm(n - u * Dot(n, u), nT);
    return Atan2(Dot(Cross(nT, nP), u), Dot(nT, nP)) / kDeg;
}

// Part of a joint correction, capped by the remaining per-step joint budget of every
// point it moves, so the corrections of one step can never teleport a limb (a full limit
// snap moved a toe 15-50 units in one frame before). k is the usual per-pass share.
const float kJointMaxMove = 8.f;   // units a point may travel per step due to joint limits

// One point about a pivot, within its budget.
static void TurnPointCapped(Body* b, int pt, const V3& pivot, const Q& q, float k) {
    Q n = q.w < 0 ? Q(-q.w, -q.x, -q.y, -q.z) : q;
    float s = Sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    if (s < 1e-7f) return;
    V3 axis(n.x / s, n.y / s, n.z / s);
    float use = 2 * Atan2(s, n.w) * k, r = Len(b->p[pt] - pivot);
    if (r > 1e-3f && b->jointBudget[pt] / r < use) use = b->jointBudget[pt] / r;
    if (use <= 1e-5f) return;
    b->p[pt] = pivot + Rot(AxisAngle(axis, use), b->p[pt] - pivot);
    b->jointBudget[pt] = Fmax(0.f, b->jointBudget[pt] - use * r);
}

// Turn points [from..3] of chain c about pivot, within the per-point budget.
static void TurnChainCapped(Body* b, const Chain& c, int from, const V3& pivot, const Q& q, float k) {
    Q n = q.w < 0 ? Q(-q.w, -q.x, -q.y, -q.z) : q;
    float s = Sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    if (s < 1e-7f) return;
    V3 axis(n.x / s, n.y / s, n.z / s);
    float use = 2 * Atan2(s, n.w) * k;
    for (int i = from; i < 4; i++) {
        float r = Len(b->p[c.pt[i]] - pivot);
        if (r > 1e-3f && b->jointBudget[c.pt[i]] / r < use) use = b->jointBudget[c.pt[i]] / r;
    }
    if (use <= 1e-5f) return;
    Q turn = AxisAngle(axis, use);
    for (int i = from; i < 4; i++) {
        float r = Len(b->p[c.pt[i]] - pivot);
        b->p[c.pt[i]] = pivot + Rot(turn, b->p[c.pt[i]] - pivot);
        b->jointBudget[c.pt[i]] = Fmax(0.f, b->jointBudget[c.pt[i]] - use * r);
    }
}

void JointLimits(Body* b) {
    UpdateBoneRotations(b);
    // spine: the chest bends against the hips only so far, and twists only a little
    {
        V3 u0 = Norm(b->p0[P_NECK] - b->p0[P_SPINE1]);
        V3 want0 = Rot(b->torso.q, u0);
        V3 u = Norm(b->p[P_NECK] - b->p[P_SPINE1], want0);
        float ang = Acos(Dot(u, want0)), lim = 35 * kDeg;
        Q q;
        bool turn = false;
        if (ang > lim) { q = Partial(Swing(u, Norm(Rot(AxisAngle(Norm(Cross(want0, u), V3(1, 0, 0)), lim), want0))), kLimitK); turn = true; }
        // twist: the shoulders' line against the hips' line
        V3 sl = b->p[P_LSH] - b->p[P_RSH], hl = Rot(b->torso.q, Norm(b->p0[P_LSH] - b->p0[P_RSH]));
        V3 sp = Norm(sl - u * Dot(sl, u), hl), hp = Norm(hl - u * Dot(hl, u), sp);
        float tw = Atan2(Dot(Cross(hp, sp), u), Dot(hp, sp)), tl = 25 * kDeg;
        if (tw > tl || tw < -tl) { q = Mul(AxisAngle(u, (tw > 0 ? tl - tw : -tl - tw) * kLimitK), q); turn = true; }
        if (turn) {
            V3 pv = b->p[P_SPINE1];
            const int moved[] = {P_CHEST, P_NECK, P_LSH, P_RSH, P_HEAD, P_HTOP, P_HSIDE, P_LEL, P_LWR, P_LTIP, P_REL, P_RWR, P_RTIP};
            for (int i : moved) b->p[i] = pv + Rot(q, b->p[i] - pv);
            b->upper.q = Normalize(Mul(q, b->upper.q)); b->head.q = Normalize(Mul(q, b->head.q));
        }
    }
    // neck: head stays within a cone around the body's up direction
    {
        V3 U = Rot(b->upper.q, b->up0);
        V3 hu = Norm(b->p[P_HTOP] - b->p[P_HEAD], U);
        float lim = b->neckCone * kDeg + b->neckExtra;
        float ang = Acos(Fmax(-1.f, Fmin(1.f, Dot(hu, U))));
        if (ang > lim) {
            V3 axis = Norm(Cross(U, hu), Norm(Cross(U, V3(1, 0, 0))));
            V3 want = Rot(AxisAngle(axis, lim), U);
            Q q = Partial(Swing(hu, want), kLimitK);
            V3 pv = b->p[P_NECK];
            const int moved[3] = {P_HEAD, P_HTOP, P_HSIDE};
            for (int i : moved) b->p[i] = pv + Rot(q, b->p[i] - pv);
            b->head.q = Normalize(Mul(q, b->head.q));   // the head's fit turns with it (else it pulls back)
        }
        // and turns left / right only so far: compare the side of the head with where it would be
        // if the head had kept its starting turn relative to the body
        V3 hu2 = Norm(b->p[P_HTOP] - b->p[P_HEAD], U);
        V3 hu0 = Rot(b->upper.q, Norm(b->p0[P_HTOP] - b->p0[P_HEAD]));
        V3 ref = Rot(Swing(hu0, hu2), Rot(b->upper.q, Norm(b->p0[P_HSIDE] - b->p0[P_HEAD])));
        V3 side = b->p[P_HSIDE] - b->p[P_HEAD];
        V3 sp = Norm(side - hu2 * Dot(side, hu2), ref), rp = Norm(ref - hu2 * Dot(ref, hu2), sp);
        float tw = Atan2(Dot(Cross(rp, sp), hu2), Dot(rp, sp));
        float tlim = kNeckTwist * kDeg;
#ifdef RAG_HARNESS
        g_dbgTwist = tw / kDeg;
#endif
        if (tw > tlim || tw < -tlim) {
            float back = (tw > 0 ? tlim - tw : -tlim - tw) * kLimitK;
            Q tq = AxisAngle(hu2, back);
            V3 pv = b->p[P_HEAD];
            const int moved[3] = {P_HTOP, P_HSIDE, P_NECK};
            for (int i : moved) if (i != P_NECK) b->p[i] = pv + Rot(tq, b->p[i] - pv);
            b->head.q = Normalize(Mul(tq, b->head.q));
        }
    }
    for (int ci = 0; ci < 4; ci++) {
        const Chain& c = kChains[ci];
        // hip / shoulder range
        V3 root = b->p[c.pt[0]];
        V3 d = Norm(b->p[c.pt[1]] - root);
        float phi, ca, sa; V3 U, F, O;
        LimbAngles(b, c, d, &phi, &ca, &sa, &U, &F, &O);
        float lim = RangeAt(c.arm ? kShoulderRange : kHipRange, ca, sa) + b->limbExtra[ci];
        if (lim < kPi && phi > lim) {
            V3 want = -U * Cos(lim) + (F * ca + O * sa) * Sin(lim);
            TurnChainCapped(b, c, 1, root, Swing(d, Norm(want, d)), kLimitK);
        }
        UpdateBoneRotations(b);
        // knee / elbow: bends one way only, and not past its limit
        {
            V3 mid = b->p[c.pt[1]];
            V3 x = Norm(mid - b->p[c.pt[0]]);
            V3 bend = Rot(b->qBone[c.bone[0]], b->bend0[ci]);
            bend = Norm(bend - x * Dot(bend, x), bend);
            V3 e = Norm(b->p[c.pt[2]] - mid, x);
            float ex = Dot(e, x), eb = Dot(e, bend);
            if (eb < 0) eb = 0;
            float th = Atan2(eb, ex), maxB = (c.arm ? b->elbowMax : b->kneeMax) * kDeg;
            if (th > maxB) th = maxB;
            V3 want = x * Cos(th) + bend * Sin(th);
            if (Dot(want, e) < 0.99999f) TurnChainCapped(b, c, 2, mid, Swing(e, want), kLimitK);
        }
        UpdateBoneRotations(b);
        // ankle / wrist: within a cone of where it pointed at the start (relative to the lower leg / arm)
        {
            V3 j = b->p[c.pt[2]];
            V3 d0 = Norm(b->p0[c.pt[3]] - b->p0[c.pt[2]]);
            V3 ref = Rot(b->qBone[c.bone[1]], d0);
            V3 e = Norm(b->p[c.pt[3]] - j, ref);
            float lim2 = (c.arm ? b->wristCone : b->ankleCone) * kDeg;
            float ang = Acos(Fmax(-1.f, Fmin(1.f, Dot(e, ref))));
            if (ang > lim2) {
                V3 axis = Norm(Cross(ref, e), Norm(Cross(ref, V3(0, 1, 0)), V3(1, 0, 0)));
                V3 want = Rot(AxisAngle(axis, lim2), ref);
                TurnPointCapped(b, c.pt[3], j, Swing(e, want), kLimitK);
            }
        }
        // axial roll: the femur / humerus cannot spin freely around its own axis. This
        // is the roll the rigid projection bounds in the pose; limiting it in the solve
        // keeps the proxy points (and the mip/extra-bone frames) from drifting too. The
        // per-point budget bounds the correction, so it cannot teleport the limb.
        if (g_rc.twistClamp) {
            V3 u = Norm(b->p[c.pt[1]] - b->p[c.pt[0]]);
            float roll = RollDeg(b, ci), rlim = c.arm ? 40.f : 30.f;
            float corr = roll > rlim ? rlim - roll : roll < -rlim ? -rlim - roll : 0;
            if (corr != 0) TurnChainCapped(b, c, 1, b->p[c.pt[0]], AxisAngle(u, corr * kDeg), 1.0f);
        }
    }
}

void Lengths(Body* b) {
    for (int ci = 0; ci < 4; ci++) {
        const Chain& c = kChains[ci];
        for (int k = 0; k < 3; k++) {
            int i = c.pt[k], j = c.pt[k + 1];
            V3 d = b->p[j] - b->p[i];
            float l = Len(d);
            if (l < 1e-5f) continue;
            float wi = b->invM[i], wj = b->invM[j];
            float corr = (l - b->segLen[ci][k]) / (l * (wi + wj));
            b->p[i] += d * (corr * wi);
            b->p[j] -= d * (corr * wj);
        }
    }
    for (int k = 0; k < b->nAtt; k++) {   // extra bones stay at their rest distance from the ancestor
        int i = b->attParent[k], j = b->attPoint[k];
        V3 d = b->p[j] - b->p[i];
        float l = Len(d);
        if (l < 1e-5f) continue;
        float wi = b->invM[i], wj = b->invM[j];
        float wsum = wi + wj;
        if (wsum <= 0) continue;
        float corr = (l - b->attLen[k]) / (l * wsum);
        b->p[i] += d * (corr * wi);
        b->p[j] -= d * (corr * wj);
    }
    {   // the spine cannot come apart: the hips and chest clusters share only P_SPINE1,
        // so without this the torso can fold or shear in the middle. Max distance only:
        // bending the spine shortens the chord, separating is what looks broken.
        int i = P_PELVIS, j = P_CHEST;
        V3 d = b->p[j] - b->p[i];
        float l = Len(d);
        if (l > b->spineLen && l > 1e-5f) {
            float wi = b->invM[i], wj = b->invM[j], wsum = wi + wj;
            if (wsum > 0) {
                float corr = (l - b->spineLen) / (l * wsum);
                b->p[i] += d * (corr * wi);
                b->p[j] -= d * (corr * wj);
            }
        }
    }
}

void SelfCollide(Body* b) {
    bool strongMuscle = b->muscleTime > 0 && b->simTime < 0.6f * b->muscleTime;   // still stumbling: arms/legs may tag each other
    for (int i = 0; i < b->np; i++) {
        if (b->group[i] == 0) continue;
        for (int j = 0; j < b->np; j++) {
            if (b->group[j] == b->group[i] || (b->group[j] != 0 && j < i)) continue;
            // arms against legs: a sagging knee would shovel a hanging hand upwards at full
            // radius, so these pairs keep a reduced radius instead of being skipped outright
            // (the old blanket skip let arms pass straight through thighs)
            bool armLeg = ((b->group[i] == 1 || b->group[i] == 2) && (b->group[j] == 3 || b->group[j] == 4)) ||
                          ((b->group[j] == 1 || b->group[j] == 2) && (b->group[i] == 3 || b->group[i] == 4));
            if (armLeg && strongMuscle) continue;
            // same for hands against the hips (hands hang right beside them)
            bool hand = i == P_LWR || i == P_LTIP || i == P_RWR || i == P_RTIP;
            if (hand && (j == P_PELVIS || j == P_LHIP || j == P_RHIP)) continue;
            V3 d = b->p[i] - b->p[j];
            float r = b->minDist[i][j] * (armLeg ? 0.45f : 1.0f);
            float l2 = Dot(d, d);
            if (l2 >= r * r || l2 < 1e-8f) continue;
            float l = Sqrt(l2);
            float wi = b->invM[i], wj = b->invM[j];
            float corr = 0.5f * (r - l) / (l * (wi + wj));
            b->p[i] += d * (corr * wi);
            b->p[j] -= d * (corr * wj);
        }
    }
}

// Segment-vs-segment self collision for the pairs the points miss: a forearm can cross
// a thigh mid-segment while every joint point passes either side without getting close.
// Closest points between the two segments, pushed apart with the same soft share and
// reduced radius as the arm/leg point pairs.
static void ClosestSegSeg(const V3& p1, const V3& q1, const V3& p2, const V3& q2, V3& c1, V3& c2, float& s, float& t) {
    V3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    float a = Dot(d1, d1), e = Dot(d2, d2), f = Dot(d2, r);
    auto clamp01 = [](float v) { return v < 0 ? 0 : v > 1 ? 1 : v; };
    if (a <= 1e-8f && e <= 1e-8f) { s = t = 0; }
    else if (a <= 1e-8f) { s = 0; t = clamp01(f / e); }
    else {
        float c = Dot(d1, r);
        if (e <= 1e-8f) { t = 0; s = clamp01(-c / a); }
        else {
            float b = Dot(d1, d2);
            float denom = a * e - b * b;
            s = denom > 1e-8f ? clamp01((b * f - c * e) / denom) : 0;
            t = (b * s + f) / e;
            if (t < 0) { t = 0; s = clamp01(-c / a); }
            else if (t > 1) { t = 1; s = clamp01((b - c) / a); }
        }
    }
    c1 = p1 + d1 * s;
    c2 = p2 + d2 * t;
}
static void SelfSegCollide(Body* b) {
    if (b->muscleTime > 0 && b->simTime < 0.6f * b->muscleTime) return;   // stumbling: see SelfCollide
    static const int kFore[2][2] = {{P_LEL, P_LWR}, {P_REL, P_RWR}};
    static const int kThigh[2][2] = {{P_LHIP, P_LKN}, {P_RHIP, P_RKN}};
    for (auto& fg : kFore) for (auto& tg : kThigh) {
        V3 c1, c2;
        float s, t;
        ClosestSegSeg(b->p[fg[0]], b->p[fg[1]], b->p[tg[0]], b->p[tg[1]], c1, c2, s, t);
        float r = (Fmax(b->selfR[fg[0]], b->selfR[fg[1]]) * 0.8f + Fmax(b->selfR[tg[0]], b->selfR[tg[1]]) * 0.8f) * 0.5f;
        V3 d = c1 - c2;
        float l2 = Dot(d, d);
        if (l2 >= r * r || l2 < 1e-8f) continue;
        float l = Sqrt(l2);
        float wa0 = b->invM[fg[0]], wa1 = b->invM[fg[1]];
        float wb0 = b->invM[tg[0]], wb1 = b->invM[tg[1]];
        float wsum = (1 - s) * wa0 + s * wa1 + (1 - t) * wb0 + t * wb1;
        if (wsum <= 0) continue;
        float pen = (r - l) * 0.5f;
        V3 n = d * (1.0f / l);
        b->p[fg[0]] += n * (pen * (1 - s) * wa0 / wsum);
        b->p[fg[1]] += n * (pen * s * wa1 / wsum);
        b->p[tg[0]] -= n * (pen * (1 - t) * wb0 / wsum);
        b->p[tg[1]] -= n * (pen * t * wb1 / wsum);
    }
}

// Points that start inside a wall or the floor (a hand through a wall in the death animation)
// are brought back to the room side, seen from the chest.
void FixStartPenetration(Body* b) {
    V3 h, n;
    V3 c = b->p[P_CHEST];
    if (Trace(b, c + V3(0, 12, 0), c, &h, &n)) c = h + n * b->worldR[P_CHEST];
    for (int i = 0; i < b->np; i++) {
        if (i == P_CHEST) continue;
        if (Trace(b, c, b->p[i], &h, &n)) b->p[i] = h + n * b->worldR[i];
    }
    b->p[P_CHEST] = c;
}

float Muscle(Body* b) {   // 1 at the start, fading to 0
    if (b->muscleTime <= 0 || b->simTime >= b->muscleTime) return 0;
    // full strength for the first half, then giving way
    float t = b->simTime / b->muscleTime;
    if (t < 0.35f) return 1;
    float u = (t - 0.35f) / 0.65f;
    return 1 - u * u * (3 - 2 * u);
}
void ApplyHit(Body* b, const Hit& h) {
    float best = 0;
    float w[kMaxPts];
    for (int i = 0; i < b->np; i++) {
        V3 r = b->p[i] - h.from;
        float t = Dot(r, h.dir);
        float d = t < 0 ? Len(r) : Len(r - h.dir * t);
        w[i] = d < 12 ? 1 - d / 12 : 0;
        if (w[i] > best) best = w[i];
    }
    if (best <= 0) {   // the bullet line misses the moved body: use the wound position
        for (int i = 0; i < b->np; i++) { float d = Len(b->p[i] - h.pos); w[i] = d < 16 ? 1 - d / 16 : 0; }
    }
    float push = 60 * g_rc.bulletPush;
    for (int i = 0; i < b->np; i++) if (w[i] > 0) b->v[i] += h.dir * (push * w[i]);
    // while still on its feet, a hit makes the whole body stagger
    float m = Muscle(b);
    if (m > 0) { V3 st = h.dir; st.y = 0; for (int i = 0; i < b->np; i++) b->v[i] += st * (55 * g_rc.bulletPush * m); }
}

inline bool Collides(int i);   // defined below at FindContacts
static void RelaxCapture(Body* b);   // defined below at PushOutOfSolids

bool Activate(Body* b, bool byHit) {
    if (byHit) b->settleActivated = false;   // reactivated by a fresh hit: full depenetration applies again
    b->prevBoneValid = false;   // fresh capture: no rate limiting against the previous pose
    if (*(int*)(b->skel + 0x88)) RunFk(b->skel);
    for (int i = 0; i < b->nb; i++) {
        b->world0[i] = ReadXf(BoneRec(b, i) + 0x18);
        b->local0[i] = ReadXf(BoneRec(b, i) + 0x48);
    }
    Xf rb = RootB(b);
    if (!(Fabs(XDet(rb)) > 1e-4f) || !Finite(rb.t)) { Log("'%s': root matrix not usable - left to the game", b->name); return false; }
    // check our understanding of the skeleton: rebuild every bone from its parent
    float err = 0;
    for (int i = 0; i < b->nb; i++) {
        Xf w = XMul(b->local0[i], b->parent[i] < 0 ? rb : b->world0[b->parent[i]]);
        float e = XDiff(w, b->world0[i]);
        if (e > err) err = e;
    }
    if (!(err < 0.02f)) {
        Log("'%s': the skeleton does not follow the expected rules (error %.3f) - left to the game", b->name, err);
        return false;
    }
    PointsFromWorld(b, b->world0, b->p);
    b->spineLen = Len(b->p[P_CHEST] - b->p[P_PELVIS]);
    for (int k = 0; k < b->nAtt; k++) b->attLen[k] = Len(b->p[b->attPoint[k]] - b->p[b->attParent[k]]);
    double now = Now();
    for (int i = 0; i < b->np; i++) {
        b->v[i] = V3();
        if (!byHit && b->lastValid && now - b->lastT > 0.004 && now - b->lastT < 0.25) {
            V3 v = (b->p[i] - b->lastP[i]) * (float)(1.0 / (now - b->lastT));
            float s = Len(v);
            b->v[i] = s > 150 ? v * (150 / s) : v;
            b->v[i] = b->v[i] * g_rc.captureVelocity;   // keep a fraction of the animation's momentum (1 = old behaviour)
        }
        b->invM[i] = 1.0f / b->mass[i];
    }
    float hips = FloorBelow(b, b->p[P_PELVIS]);
    if (!byHit && !g_rc.alreadyLying && !b->witnessedFall && hips < 12) {
        Log("'%s': already lying still (hips %.0f above the floor) - left as it is unless shot", b->name, hips);
        b->state = S_LYING; b->tLying = GetTickCount();
        return true;
    }
    // (The old chest-trace depenetration teleported points 15-30 units along trace normals,
    // which the bone constraints then fought - the dominant capture-time twitch source in
    // testing. The gentle pull-toward-pelvis loop below plus the capped per-step probe
    // covers embedded points without teleporting.)
    for (int i = 0; i < b->np; i++) b->p0[i] = b->p[i];
    for (int ci = 0; ci < 4; ci++)
        for (int k = 0; k < 3; k++) b->segLen[ci][k] = Len(b->p[kChains[ci].pt[k + 1]] - b->p[kChains[ci].pt[k]]);
    for (int i = 0; i < b->np; i++)
        for (int j = 0; j < b->np; j++) {
            float r = b->selfR[i] + b->selfR[j], d0 = Len(b->p[i] - b->p[j]);
            b->minDist[i][j] = d0 < r ? d0 * 0.9f : r;
        }
    InitCluster(b, b->torso, kLowerPts, 4);
    InitCluster(b, b->upper, kUpperPts, 5);
    InitCluster(b, b->head, kHeadPts, 4);
    // the body's own directions
    V3 U = Norm(b->p[P_CHEST] - b->p[P_PELVIS], V3(0, 1, 0));
    V3 L = (b->p[P_LHIP] - b->p[P_RHIP]) + (b->p[P_LSH] - b->p[P_RSH]);
    L = Norm(L - U * Dot(L, U), Norm(Cross(U, V3(1, 0, 0))));
    V3 F = Cross(U, L);
    V3 est = (b->p[P_LTOE] - b->p[P_LAN]) + (b->p[P_RTOE] - b->p[P_RAN]);
    for (int s = 0; s < 2; s++) {   // knees point to the front too
        const Chain& c = kChains[2 + s];
        V3 midHA = (b->p[c.pt[0]] + b->p[c.pt[2]]) * 0.5f;
        est += (b->p[c.pt[1]] - midHA) * 0.5f;
    }
    bool sure = Fabs(Dot(F, Norm(est))) > 0.3f;
    if (Dot(F, est) < 0) F = -F;
    b->up0 = U; b->left0 = L; b->front0 = F;
    if (!g_loggedFront) {
        g_loggedFront = true;
        const Xf& pw = b->world0[b->bi[B_PELVIS]];
        Log("front of the body in pelvis axes: %.2f, %.2f, %.2f (%s)", Dot(F, Norm(pw.r[0])), Dot(F, Norm(pw.r[1])),
            Dot(F, Norm(pw.r[2])), sure ? "from feet and knees" : "feet and knees unclear");
    }
    // limb ranges, knee and elbow bend directions
    for (int ci = 0; ci < 4; ci++) {
        const Chain& c = kChains[ci];
        V3 root = b->p[c.pt[0]];
        V3 d = Norm(b->p[c.pt[1]] - root);
        float phi, ca, sa; V3 u, f, o;
        LimbAngles(b, c, d, &phi, &ca, &sa, &u, &f, &o);
        float lim = RangeAt(c.arm ? kShoulderRange : kHipRange, ca, sa);
        b->limbExtra[ci] = phi > lim ? phi - lim + 5 * kDeg : 0;
        V3 x = d, e = Norm(b->p[c.pt[2]] - b->p[c.pt[1]], d);
        V3 w = e - x * Dot(e, x);
        if (Len(w) > Sin(20 * kDeg)) b->bend0[ci] = Norm(w);
        else {
            V3 y = -b->world0[b->bi[c.bone[0]]].r[1];   // the game's poses bend towards -y of the upper bone
            y = y - x * Dot(y, x);
            b->bend0[ci] = Norm(y, Norm(c.arm ? F - x * Dot(F, x) : -F - x * Dot(-F, x), V3(0, 1, 0)));
        }
    }
    {
        V3 hu = Norm(b->p[P_HTOP] - b->p[P_HEAD], U);
        float a0 = Acos(Fmax(-1.f, Fmin(1.f, Dot(hu, U))));
        b->neckExtra = a0 > kNeckCone * kDeg ? a0 - kNeckCone * kDeg + 5 * kDeg : 0;
    }
    // Joint maxima from the game's own animation, where it was seen to go beyond the
    // anatomical constants: widen (bounded), never tighten.
    {
        AnimRange* r = g_rc.sampledLimits ? RangeFor(b->skel, false) : nullptr;
        if (r && r->frames > 10) {
            float hipObs = Fmax(r->ball[0], r->ball[1]), shObs = Fmax(r->ball[2], r->ball[3]);
            float hipLim = Fmax(Fmax(kHipRange[0], kHipRange[1]), Fmax(kHipRange[2], kHipRange[3]));
            float shLim = Fmax(Fmax(kShoulderRange[0], kShoulderRange[1]), Fmax(kShoulderRange[2], kShoulderRange[3]));
            if (hipObs > hipLim) b->limbExtra[2] = b->limbExtra[3] = Fmax(b->limbExtra[2], Fmin((hipObs - hipLim) * kDeg + 5 * kDeg, hipLim * kDeg * 0.5f));
            if (shObs > shLim) b->limbExtra[0] = b->limbExtra[1] = Fmax(b->limbExtra[0], Fmin((shObs - shLim) * kDeg + 5 * kDeg, shLim * kDeg * 0.5f));
            b->kneeMax = Fmin(Fmax(kKneeMax, Fmax(r->hinge[0], r->hinge[1]) + 10), kKneeMax * 1.3f);
            b->elbowMax = Fmin(Fmax(kElbowMax, Fmax(r->hinge[2], r->hinge[3]) + 10), kElbowMax * 1.3f);
            b->ankleCone = Fmin(Fmax(kAnkleCone, Fmax(r->cone[0], r->cone[1]) + 5), kAnkleCone * 1.3f);
            b->wristCone = Fmin(Fmax(kWristCone, Fmax(r->cone[2], r->cone[3]) + 5), kWristCone * 1.3f);
            b->neckCone = Fmin(Fmax(kNeckCone, r->neck + 5), kNeckCone * 1.3f);
            Log("'%s': animation ranges (deg) hip %.0f shoulder %.0f knee %.0f elbow %.0f ankle %.0f wrist %.0f neck %.0f -> limits knee %.0f ankle %.0f wrist %.0f neck %.0f (%d frames)",
                b->name, hipObs, shObs, Fmax(r->hinge[0], r->hinge[1]), Fmax(r->hinge[2], r->hinge[3]),
                Fmax(r->cone[0], r->cone[1]), Fmax(r->cone[2], r->cone[3]), r->neck,
                b->kneeMax, b->ankleCone, b->wristCone, b->neckCone, r->frames);
        }
    }
    UpdateBoneRotations(b);
    SyncJointLimits(b);   // the joint table follows the effective (sampled) limits
    if (g_rc.rigidJoints) RigidStart(b);
    // Points captured inside geometry (the death-anim pose overlapping furniture):
    // trace-based KeepOut cannot see a point that starts inside a solid, so pull each
    // trapped point toward the pelvis until the segment between them is clear.
    for (int iter = 0; iter < 8; iter++) {
        bool any = false;
        for (int i = 0; i < b->np; i++) {
            if (i == P_PELVIS || !Collides(i)) continue;
            V3 toP = b->p[P_PELVIS] - b->p[i];
            if (Len(toP) < 2.f) continue;
            V3 hit, n;
            if (Trace(b, b->p[i], b->p[P_PELVIS], &hit, &n)) { b->p[i] += toP * 0.25f; any = true; }
        }
        if (!any) break;
    }
    Lengths(b);
    for (int i = 0; i < b->np; i++) b->contact[i] = false;
    if (!b->settleActivated) RelaxCapture(b);   // settle captures are authored ground contact; others extract embedded points before simulating
    b->simTime = 0; b->stillTime = 0; b->stillCount = 0; b->snapTime = 0; b->finWorst = 0; b->finPt = -1;
    for (int i = 0; i < b->np; i++) b->snap[i] = b->p[i];
    b->startPelvis = b->p[P_PELVIS]; b->startHips = hips;
    // standing when it died: the muscles try to keep it up for a moment
    b->muscleTime = 0; b->stepFoot = -1; b->steps = 0; b->planted[0] = b->planted[1] = false;
    if (g_rc.stumble > 0 && !byHit && hips > 25 && b->up0.y > 0.6f) {
        b->muscleTime = 0.7f * g_rc.stumble;
        for (int leg = 0; leg < 2; leg++) b->legLen0[leg] = Len(b->p[kChains[2 + leg].pt[0]] - b->p[kChains[2 + leg].pt[2]]);
    }
    b->state = S_SIM;
    QueryPerformanceCounter(&b->lastQpc);
    Log("'%s': ragdoll started (hips %.0f above the floor%s%s; head %+.0f rel pelvis; skeleton check %.4f)", b->name, hips,
        byHit ? ", shot while lying" : "", b->muscleTime > 0 ? ", stumbling" : "", b->p[P_HEAD].y - b->p[P_PELVIS].y, err);
    return true;
}

// Find the surface each point would run into on its way from where it was (outside) to where
// it is heading; remembered as a plane the point must stay in front of.
// The point on the side of the head only fixes which way the head faces; the head's centre and top
// meet walls and floors. (Pushing the side point would twist the head round against the neck.)
inline bool Collides(int i) { return i != P_HSIDE && i != P_HTOP; }

void FindContacts(Body* b, const V3* old) {
    for (int i = 0; i < b->np; i++) {
        if (!Collides(i)) { b->contact[i] = false; continue; }
        if (b->contact[i]) {
            if (Dot(b->planeN[i], old[i]) - b->planeFull[i] > 1.5f) b->contact[i] = false;   // moved away
            else b->planeD[i] = Fmin(b->planeFull[i], b->planeD[i] + 0.25f);                // ease out of the surface
        }
        if (DBG_OFF(4)) { b->contact[i] = false; continue; }
        V3 d = b->p[i] - old[i];
        float l = Len(d);
        V3 dir = l > 1e-4f ? d * (1.0f / l) : V3(0, -1, 0);
        V3 hit, n;
        bool got = Trace(b, old[i], b->p[i] + dir * b->worldR[i], &hit, &n);
        // also look straight down by the point's radius: catches resting and sliding on a floor.
        // (No dir.y gate: the near-still fallback direction IS straight down, and excluding it
        // left resting points contact-less for PushOutOfSolids to "rescue" through the floor.
        // The probe starts above the point: starting at old[i] fails when the point already
        // sits slightly inside the floor, as anim-pose toes do.)
        if (!got && !b->contact[i]) got = Trace(b, b->p[i] + V3(0, b->worldR[i], 0), b->p[i] - V3(0, b->worldR[i], 0), &hit, &n);
        if (got) {
            float full = Dot(n, hit) + b->worldR[i], cur = Dot(n, old[i]);
            b->contact[i] = true; b->planeN[i] = n; b->planeFull[i] = full;
            // a point already closer than its radius is eased out, not thrown out
            b->planeD[i] = cur < full ? Fmin(full, cur + 0.25f) : full;
        }
        // Capsule-style collision: the bone between this point and its parent is a
        // capsule, not two spheres - trace the segment too, so a thin limb cannot pass
        // through a wall between its joints (the hand/forearm straddling an edge case).
        if (g_rc.capsuleCollide && !b->contact[i]) {
            int par = b->ptParent[i];
            if (par >= 0 && par < b->np) {
                V3 ax = b->p[i] - b->p[par];
                float al = Len(ax);
                if (al > 2.f) {
                    V3 aend = b->p[i] + ax * (b->worldR[i] / al);
                    V3 hit2, n2;
                    if (Trace(b, b->p[par], aend, &hit2, &n2) && Len(hit2 - b->p[par]) > 1.f) {
                        float full = Dot(n2, hit2) + b->worldR[i], cur = Dot(n2, b->p[i]);
                        b->contact[i] = true; b->planeN[i] = n2; b->planeFull[i] = full;
                        b->planeD[i] = cur < full ? Fmin(full, cur + 0.25f) : full;
                    }
                }
            }
        }
    }
}
void KeepOut(Body* b) {
    for (int i = 0; i < b->np; i++) {
        if (!b->contact[i]) continue;
        float pen = b->planeD[i] - Dot(b->planeN[i], b->p[i]);
        if (pen > 0) b->p[i] += b->planeN[i] * pen;
    }
}

// A point that starts inside a solid has no contact plane (a trace cannot see the
// inside), so it would stay embedded forever - the "stuck in a wall" case. Probe from the
// outside towards the point: if the hit's face has the point BEHIND it, the point is
// embedded and the exit distance is known. Push along the exit that leads back towards
// where the point came from (never deeper through the world), shortest first. One point
// per step (round robin), skipped for resting bodies, keeps the trace cost bounded.
// Exit distance for a point embedded in geometry: probes from 40 units out in six axis
// directions; a hit whose face has the point behind it gives the exit distance along that
// face's normal. Prefers exits that lead back toward `back` (where the point came from, or
// the body centre); returns 0 when nothing plausible was found.
static float ProbeExit(Body* b, const V3& p, const V3& back, V3* nOut, bool allowAny) {
    static const V3 dirs[6] = {V3(1, 0, 0), V3(-1, 0, 0), V3(0, 1, 0), V3(0, -1, 0), V3(0, 0, 1), V3(0, 0, -1)};
    float best = 1e9f, bestAny = 1e9f; V3 bestN, bestAnyN;
    for (const V3& d : dirs) {
        V3 hit, n;
        if (!Trace(b, p + d * 40.f, p, &hit, &n)) continue;
        if (Len(hit - (p + d * 40.f)) < 0.5f) continue;   // the probe itself starts inside solid: no reliable face
        float side = Dot(p - hit, n);
        if (side >= -0.5f) continue;   // the point is on the free side of that face
        float exit = -side;
        if (n.y < -0.7f) {
            // a downward push: only plausible if the point is not already supported from
            // above (a from-below probe sees the underside of the very slab the point
            // rests on, and would shove it through the floor). Long vertical probe: raised
            // points (chest/shoulders of a lying body) still have the floor within 48 below.
            V3 sh, sn;
            if (Trace(b, p + V3(0, 48.f, 0), p - V3(0, 48.f, 0), &sh, &sn)) continue;
        }
        if (exit < bestAny) { bestAny = exit; bestAnyN = n; }
        if (Dot(n, back) < 0.2f && exit > 4.f) continue;   // would push deeper into the world
        if (exit < best) { best = exit; bestN = n; }
    }
    if (best > 1e8f) {
        // Nothing pushes back toward `back`. Only fall back to the any-exit candidate when
        // allowed (a moving/embedding point); for a near-still point the any-exit candidate
        // is usually the underside of its own support.
        if (!allowAny) return 0;
        best = bestAny; bestN = bestAnyN;
    }
    if (best > 1e8f) return 0;
    *nOut = bestN;
    return best;
}
static void PushOutOfSolids(Body* b, const V3* old) {
    if (b->np <= 0 || b->state == S_REST || b->settleActivated) return;   // settled final poses: probing only re-fights the bone constraints (visible jitter)
    int i = b->probeT++ % b->np;
    if (b->contact[i]) return;   // the normal trace path already manages it
    DWORD now = GetTickCount();
    if (now - b->probeLast[i] < 500) return;   // one nudge per point per half second: repeated pushes keep a wedged point climbing
    b->probeLast[i] = now;
    V3 n;
    bool allowAny = Len(old[i] - b->p[i]) >= 0.5f;   // a near-still point is resting, not embedded-at-speed
    float best = ProbeExit(b, b->p[i], Norm(old[i] - b->p[i]), &n, allowAny);
    if (best <= 0.01f || best >= 12.f) return;   // no exit, or one implausibly far for a local wall (point radii are <=5): the probe found distant geometry, not the surface the point is stuck in
    // Cap the extraction per call: a full exit+radius jump teleports the point past
    // its bone constraints, which yank it back next step - a tug-of-war cycle that
    // reads as twitching. Gradual pulls let the constraints follow.
    float push = best + b->worldR[i];
    if (push > 3.f) push = 3.f;   // reduced from 4 to 3: less aggressive depenetration reduces drift
    b->p[i] += n * push;
    static int logged;
    if (best > 8.f && logged < 20) { logged++; Log("[RAGDBG] depenetration pushed pt %d %.0f units along %.1f %.1f %.1f", i, best, n.x, n.y, n.z); }
}

// Pre-simulation depenetration at capture: every embedded point gets a small exit push,
// then the bone lengths are re-applied, repeated a few rounds so extraction and constraints
// converge together (the old one-shot chest trace did the opposite: teleport, then fight).
// back = toward the body's centre (a point belongs near the rest of the body).
static void RelaxCapture(Body* b) {
    for (int round = 0; round < 5; round++) {
        bool any = false;
        for (int i = 0; i < b->np; i++) {
            if (!Collides(i)) continue;
            V3 toC = b->p[P_PELVIS] - b->p[i];
            if (Len(toC) < 2.f) continue;
            V3 n;
            float best = ProbeExit(b, b->p[i], Norm(toC), &n, true);
            if (best > 0.01f && best < 30.f) {
                float push = best + b->worldR[i];
                if (push > 3.f) push = 3.f;
                b->p[i] += n * push;
                any = true;
            }
        }
        Lengths(b);
        if (!any) break;
    }
}

V3 CentreOfMass(Body* b) {
    V3 c; float m = 0;
    for (int i = 0; i < b->np; i++) { c += b->p[i] * b->mass[i]; m += b->mass[i]; }
    return c * (1.0f / m);
}
V3 ComVelocity(Body* b) {
    V3 c; float m = 0;
    for (int i = 0; i < b->np; i++) { c += b->v[i] * b->mass[i]; m += b->mass[i]; }
    return c * (1.0f / m);
}

// Once per small step: when the body leans past its feet, a foot steps under it
void PlanStep(Body* b, float h) {
    float s = Muscle(b);
    if (b->stepFoot >= 0) {
        b->stepT += h / b->stepDur;
        if (b->stepT >= 1) { b->stepFoot = -1; b->steps++; }
        return;
    }
    if (s < 0.3f || b->steps >= 2) return;
    V3 com = CentreOfMass(b), vel = ComVelocity(b);
    V3 la = b->p[P_LAN], ra = b->p[P_RAN];
    if (!b->planted[0] && !b->planted[1]) return;            // not standing on anything
    V3 mid = (la + ra) * 0.5f;
    V3 lean = com + vel * 0.15f - mid; lean.y = 0;
    float l = Len(lean);
    if (l < 5) return;
    V3 dir = lean * (1.0f / l);
    // the foot further behind the lean moves
    int foot = Dot(la - mid, dir) < Dot(ra - mid, dir) ? 0 : 1;
    V3 from = foot == 0 ? la : ra;
    // dying people shuffle: short, uneven steps that barely leave the floor
    uint32_t r = (uint32_t)(uintptr_t)b->chr * 2654435761u + b->steps * 40503u;
    float r1 = ((r >> 8) & 255) / 255.f, r2 = ((r >> 16) & 255) / 255.f, r3 = ((r >> 24) & 255) / 255.f;
    V3 side = Cross(V3(0, 1, 0), dir);
    V3 shift = dir * (l * (0.8f + 0.4f * r1) + 2) + side * ((r2 - 0.5f) * 6);
    float sl = Len(shift); if (sl > 18) shift = shift * (18 / sl);
    // only onto floor at the same height (never up onto furniture or down a step)
    V3 to = from + shift, hit, n;
    if (!Trace(b, to + V3(0, 20, 0), to - V3(0, 30, 0), &hit, &n) || n.y < 0.7f || Fabs(hit.y + b->worldR[P_LAN] - from.y) > 4) return;
    if (Trace(b, from + V3(0, 4, 0), to + V3(0, 4, 0), &hit, &n)) return;   // something in the way
    b->stepFoot = foot; b->stepT = 0; b->stepFrom = from; b->stepTo = to;
    b->stepDur = 0.22f + 0.14f * r3; b->stepLift = 1.5f + 2.5f * r1;
    b->planted[foot] = false;
}

// Inside the constraint passes: legs hold the body up, the torso tries to stay upright, limbs keep
// their pose, and a stepping foot moves along its path. All of it fades out over about a second.
void Muscles(Body* b) {
    float s = Muscle(b);
    if (s <= 0) return;
    // limbs keep their starting pose relative to the torso (arms only a little)
    for (int ci = 0; ci < 4; ci++) {
        const Chain& c = kChains[ci];
        if (c.arm) continue;                     // arms hang loose
        float w = 0.04f * s;
        for (int k = 1; k < 4; k++) {
            int i = c.pt[k];
            if (!c.arm && k >= 2 && (b->stepFoot == ci - 2 || b->planted[ci - 2])) continue;
            V3 target = b->torso.com + Rot(b->torso.q, b->p0[i] - b->torso.com0);
            b->p[i] += (target - b->p[i]) * w;
        }
    }
    // legs push the hips up to their standing length
    for (int leg = 0; leg < 2; leg++) {
        const Chain& c = kChains[2 + leg];
        if (b->stepFoot == leg) continue;
        V3 d = b->p[c.pt[0]] - b->p[c.pt[2]];
        float l = Len(d);
        float give = b->simTime / b->muscleTime;              // knees sag from the start...
        float want = b->legLen0[leg] * (0.97f - 0.17f * give) * (0.85f + 0.15f * s);   // ...and give way at the end
        if (l < 1e-3f) continue;
        float high = b->p[c.pt[0]].y - b->p[c.pt[2]].y;
        if (l > want) {   // hips higher than the legs can hold: they drop and the knees bend forward
            if (high <= want) continue;     // a leaning leg is long but not high: that is for a step to fix
            float over = (high - want) * 0.12f;
            b->p[c.pt[0]] -= d * (over / l);
            b->p[c.pt[1]] += Rot(b->torso.q, b->front0) * over;
            continue;
        }
        V3 push = d * ((want - l) / l * 0.3f * s);
        // the legs hold the hips up, but never lift them above where they started
        float room = b->startPelvis.y + 1 - b->p[P_PELVIS].y;
        if (push.y * 0.7f > room) push *= room > 0 ? room / (push.y * 0.7f) : 0;
        b->p[c.pt[0]] += push * 0.7f;            // the hip rises...
        b->p[c.pt[2]] -= push * 0.3f;            // ...and the foot presses down (the floor holds it)
    }
    // the torso leans back towards upright, turning about the hips
    {
        V3 U = Rot(b->torso.q, b->up0);
        V3 axis = Cross(U, V3(0, 1, 0));
        float sa = Len(axis);
        if (sa > 1e-4f) {
            // only while the legs still carry the body (not once it has sunk to its knees)
            float hipH = ((b->p[P_LHIP].y - b->p[P_LAN].y) + (b->p[P_RHIP].y - b->p[P_RAN].y)) / (b->legLen0[0] + b->legLen0[1]);
            float carry = hipH > 0.75f ? 1 : hipH < 0.5f ? 0 : (hipH - 0.5f) / 0.25f;
            float ang = Atan2(sa, U.y) * 0.015f * s * carry;
            Q q = AxisAngle(axis * (1.0f / sa), ang);
            V3 piv = (b->p[P_LHIP] + b->p[P_RHIP]) * 0.5f;
            for (int i = 0; i < b->np; i++) {
                if (b->group[i] != 0) continue;   // the trunk and head only: arms just hang from the shoulders
                b->p[i] = piv + Rot(q, b->p[i] - piv);
            }
        }
    }
    // a stepping foot follows its arc (lifted in the middle)
    if (b->stepFoot >= 0) {
        const Chain& c = kChains[2 + b->stepFoot];
        float t = b->stepT > 1 ? 1 : b->stepT;
        float e = t * t * (3 - 2 * t);           // slow start and end
        V3 want = b->stepFrom + (b->stepTo - b->stepFrom) * e + V3(0, b->stepLift * Sin(t * kPi), 0);
        V3 d = (want - b->p[c.pt[2]]) * (0.5f * s + 0.2f);
        b->p[c.pt[2]] += d;
        b->p[c.pt[3]] += d;
    }
}

// Twist of the head against the upper body (shared by the harness tracer and the
// temporary in-game twist log).
float TwistNow(Body* b) {
    V3 U = Rot(b->upper.q, b->up0);
    V3 hu2 = Norm(b->p[P_HTOP] - b->p[P_HEAD], U);
    V3 hu0 = Rot(b->upper.q, Norm(b->p0[P_HTOP] - b->p0[P_HEAD]));
    V3 ref = Rot(Swing(hu0, hu2), Rot(b->upper.q, Norm(b->p0[P_HSIDE] - b->p0[P_HEAD])));
    V3 side = b->p[P_HSIDE] - b->p[P_HEAD];
    V3 sp = Norm(side - hu2 * Dot(side, hu2), ref), rp = Norm(ref - hu2 * Dot(ref, hu2), sp);
    return Atan2(Dot(Cross(rp, sp), hu2), Dot(rp, sp)) / kDeg;
}

#ifdef RAG_HARNESS
float g_tw; const char* g_twStage;
void TW(Body* b, const char* st) {
    float t = TwistNow(b), d = t - g_tw;
    if (d > 180) d -= 360; if (d < -180) d += 360;
    if (d > 25 || d < -25) ::HarnessPrint(st, g_tw, t);
    g_tw = t;
}
#define TWS(x) TW(b, x)
#else
#define TWS(x)
#endif

// TEMP twist diagnostics (remove after the twist investigation): axial roll of each
// limb and the head twist, once per simulated second. TAGGED [RAGTWIST] for easy removal.
static void TwistLog(Body* b) {
    if (b->simTime - b->lastTwistLog < 1.0f) return;
    b->lastTwistLog = b->simTime;
    // torso twist: shoulders' line against hips' line, around the spine (as JointLimits measures it)
    V3 u = Norm(b->p[P_NECK] - b->p[P_SPINE1], V3(0, 1, 0));
    V3 sl = b->p[P_LSH] - b->p[P_RSH], hl = b->p[P_LHIP] - b->p[P_RHIP];
    V3 sp = Norm(sl - u * Dot(sl, u)), hp = Norm(hl - u * Dot(hl, u));
    float torso = Atan2(Dot(Cross(hp, sp), u), Dot(hp, sp)) / kDeg;
    Log("[RAGTWIST] '%s' t=%.1f hips=%.0f roll armL=%.0f armR=%.0f legL=%.0f legR=%.0f head=%.0f torso=%.0f",
        b->name, b->simTime, b->p[P_PELVIS].y, RollDeg(b, 0), RollDeg(b, 1), RollDeg(b, 2), RollDeg(b, 3), TwistNow(b), torso);
}

// Planted feet: ankle and toe keep their place on the floor (they may still lift and turn)
void PinFeet(Body* b) {
    for (int leg = 0; leg < 2; leg++) {
        if (!b->planted[leg]) continue;
        const Chain& c = kChains[2 + leg];
        V3& a = b->p[c.pt[2]]; V3& t = b->p[c.pt[3]];
        a.x = b->plantAnkle[leg].x; a.z = b->plantAnkle[leg].z;
        t.x = b->plantToe[leg].x; t.z = b->plantToe[leg].z;
    }
}
void UpdatePlants(Body* b) {
    float s = Muscle(b);
    for (int leg = 0; leg < 2; leg++) {
        const Chain& c = kChains[2 + leg];
        bool down = s > 0.15f && b->stepFoot != leg && (b->contact[c.pt[2]] || b->contact[c.pt[3]]);
        // pulled away from it (shoved, or the body pushed by a wall): the foot slips
        if (down && b->planted[leg] && Len(b->p[c.pt[0]] - b->plantAnkle[leg]) > b->legLen0[leg] * 1.03f) down = false;
        if (down && !b->planted[leg]) { b->plantAnkle[leg] = b->p[c.pt[2]]; b->plantToe[leg] = b->p[c.pt[3]]; }
        b->planted[leg] = down;
    }
}

void Step(Body* b, float h) {
    V3 g(0, -386.0f * g_rc.gravity, 0);
    for (int i = 0; i < b->np; i++) b->jointBudget[i] = kJointMaxMove;   // shared by every limit pass of this step
    float damp = 0.4f + (b->simTime > 3 ? (b->simTime - 3) * 1.5f : 0);
    float keep = 1 - h * damp; if (keep < 0) keep = 0;
    V3 old[kMaxPts];
    for (int i = 0; i < b->np; i++) {
        old[i] = b->p[i];
        b->v[i] = (b->v[i] + g * h) * keep;
        b->p[i] += b->v[i] * h;
    }
    float kePre = 0;
    for (int i = 0; i < b->np; i++) kePre += b->mass[i] * Dot(b->v[i], b->v[i]);
    TWS("integrate");
    PlanStep(b, h);
    FindContacts(b, old);
    if (b->stepFoot >= 0) {   // the stepping foot is in the air
        const Chain& c = kChains[2 + b->stepFoot];
        b->contact[c.pt[2]] = b->contact[c.pt[3]] = b->stepT > 0.85f;
    }
    UpdatePlants(b);
    PushOutOfSolids(b, old);   // points that start inside geometry have no contact plane to push them out
    for (int it = 0; it < 6; it++) {
        Lengths(b); TWS("lengths");
        if (!DBG_OFF(8)) { ShapeMatch(b, b->torso); ShapeMatch(b, b->upper); TWS("torso"); ShapeMatch(b, b->head); TWS("head"); }
        if (!DBG_OFF(1)) JointLimits(b);
        TWS("limits");
        Muscles(b); TWS("muscles");
        if (!DBG_OFF(2)) { SelfCollide(b); SelfSegCollide(b); }
        TWS("self");
        KeepOut(b); TWS("keepout");
        PinFeet(b);
    }
    // finish on the hard rules: bone lengths and the rigid torso and head
    Lengths(b);
    if (!DBG_OFF(8)) { ShapeMatch(b, b->torso); ShapeMatch(b, b->upper); ShapeMatch(b, b->head); }
    KeepOut(b);
    Lengths(b);   // limbs caught on an edge: a little into the surface beats a stretched arm
    // safety: a point the other parts dragged through a surface goes back to its near side
    if (!DBG_OFF(4)) {
        for (int i = 0; i < b->np; i++) {
            if (!Collides(i)) continue;
            V3 hit, n;
            if (Trace(b, old[i], b->p[i], &hit, &n)) {
                b->p[i] = hit + n * Fmin(b->worldR[i], 0.5f + Len(hit - old[i]));
                b->contact[i] = true; b->planeN[i] = n; b->planeD[i] = Dot(n, b->p[i]);
                b->planeFull[i] = Dot(n, hit) + b->worldR[i];
            }
        }
    }
    TWS("safety");
    Lengths(b);   // a point put back on the near side of a wall drags its limb along
    // Finish on the joint limits: the pull-backs above (safety trace, shape match) can
    // re-break a hinge after the loop checked it - re-check once more before velocities.
    {
        V3 pre[kMaxPts]; bool havePre = false;
        if (g_rc.finalLimits && !DBG_OFF(1)) { for (int i = 0; i < b->np; i++) pre[i] = b->p[i]; havePre = true; JointLimits(b); }
        if (havePre) {
            // Cap the final pass: no point may be moved more than 8u by it in one step.
            // A full hinge snap (15-40u measured) reads as a teleport and can rotate a
            // point straight into geometry; blending back keeps most of the correction
            // (the in-loop passes already did the bulk) without the pop. finWorst still
            // records the uncapped pressure for the rest-line diagnostic.
            for (int i = 0; i < b->np; i++) {
                V3 d = b->p[i] - pre[i];
                float m = Len(d);
                if (m > b->finWorst) { b->finWorst = m; b->finPt = i; }
                if (m > 8.f) b->p[i] = pre[i] + d * (8.f / m);
            }
        }
        Lengths(b);
        KeepOut(b);   // the final limits may have rotated points into remembered surfaces: push back out
        Lengths(b);
    }
    // speeds from the motion; points on a surface lose the push into it and slide with friction
    float slide = Pow(1 - g_rc.friction, h * 30);
    for (int i = 0; i < b->np; i++) {
        V3 v = (b->p[i] - old[i]) * (1.0f / h);
        if (b->contact[i]) {
            float vn = Dot(v, b->planeN[i]);
            if (vn < 0) vn = 0;
            if (vn > 15) vn = 15;    // being pushed out of a surface is not a throw
            V3 vt = v - b->planeN[i] * Dot(v, b->planeN[i]);
            vt *= slide;
            if (Len(vt) < 25 * g_rc.friction) vt = V3();   // resting on the surface: it sticks
            v = b->planeN[i] * vn + vt;
        }
        b->v[i] = v;
    }
    // the constraints may push points around, but never make the body faster than it was
    float kePost = 0;
    for (int i = 0; i < b->np; i++) kePost += b->mass[i] * Dot(b->v[i], b->v[i]);
    if (Muscle(b) > 0) kePre += 6000 * h;     // muscles may do a little work (no more than a person could)
    if (kePost > kePre && kePost > 1e-6f) {
        float sc = Sqrt(kePre / kePost);
        for (int i = 0; i < b->np; i++) b->v[i] *= sc;
    }
    // the body's parts calm down relative to each other (joints and muscles are not springs)
    V3 mean; float m = 0;
    for (int i = 0; i < b->np; i++) { mean += b->v[i] * b->mass[i]; m += b->mass[i]; }
    mean *= 1.0f / m;
    float k = 1 - 3.0f * h; if (k < 0) k = 0;
    for (int i = 0; i < b->np; i++) b->v[i] = mean + (b->v[i] - mean) * k;
    // limp arms are heavy and slow: their swing against the shoulder dies away quickly
    float ka = 1 - 3.0f * h; if (ka < 0) ka = 0;
    for (int ci = 0; ci < 2; ci++) {
        const V3 vs = b->v[kChains[ci].pt[0]];
        for (int k2 = 1; k2 < 4; k2++) { V3& v = b->v[kChains[ci].pt[k2]]; v = vs + (v - vs) * ka; }
    }
    b->simTime += h;
}

// ---- inter-body collision -------------------------------------------------------------------
// Bodies against bodies: the level trace ignores characters and the per-body self
// collision only sees one body, so corpses interpenetrated freely. Positional
// relaxation over the global body list, once per tick before stepping: point
// spheres (kSelfR radii) plus segment-vs-point so a hand or foot cannot stab
// through another body's torso between its joint points. Resting bodies are
// static obstacles (inverse mass 0) unless pushed hard, which wakes them.
// Bodies still playing their death animation (S_WAIT) are not obstacles yet.
static float BodyInvM(Body* b, int i) { return b->state == S_REST ? 0 : b->invM[i]; }
static void WakeBody(Body* b) {
    if (b->state != S_REST) return;
    b->state = S_SIM; b->stillTime = 0; b->stillCount = 0;
    if (b->simTime > 2) b->simTime = 2;
    QueryPerformanceCounter(&b->lastQpc);
}
static const int kSegs[][2] = {
    {P_PELVIS, P_SPINE1}, {P_SPINE1, P_CHEST}, {P_CHEST, P_NECK}, {P_NECK, P_HEAD},
    {P_LSH, P_LEL}, {P_LEL, P_LWR}, {P_LWR, P_LTIP}, {P_RSH, P_REL}, {P_REL, P_RWR}, {P_RWR, P_RTIP},
    {P_LHIP, P_LKN}, {P_LKN, P_LAN}, {P_LAN, P_LTOE}, {P_RHIP, P_RKN}, {P_RKN, P_RAN}, {P_RAN, P_RTOE},
};
static void CollideSegPoints(Body* S, Body* P) {   // segments of S against points of P
    for (auto& sg : kSegs) {
        V3 a = S->p[sg[0]], b = S->p[sg[1]];
        V3 ab = b - a;
        float len2 = Dot(ab, ab);
        if (len2 < 1e-8f) continue;
        float segR = Fmax(S->selfR[sg[0]], S->selfR[sg[1]]) * 0.8f;
        float wa0 = BodyInvM(S, sg[0]), wa1 = BodyInvM(S, sg[1]);
        for (int j = 0; j < P->np; j++) {
            float wp = BodyInvM(P, j);
            float t = Dot(P->p[j] - a, ab) / len2;
            if (t < 0) t = 0; else if (t > 1) t = 1;
            V3 closest = a + ab * t;
            V3 d = P->p[j] - closest;
            float r = segR + P->selfR[j] * 0.85f;
            float l2 = Dot(d, d);
            if (l2 >= r * r || l2 < 1e-8f) continue;
            float l = Sqrt(l2);
            float rawPen = r - l;
            float wseg = (1 - t) * wa0 + t * wa1;
            float wsum = wp + wseg;
            if (wsum <= 0) continue;
            float pen = rawPen * 0.4f;   // reduced from 0.6 to 0.4
            V3 n = d * (1.0f / l);
            P->p[j] += n * (pen * wp / wsum);
            S->p[sg[0]] -= n * (pen * (1 - t) * wa0 / wsum);
            S->p[sg[1]] -= n * (pen * t * wa1 / wsum);
            if (rawPen > 8) { WakeBody(S); WakeBody(P); }
        }
    }
}
static void InterBodyCollide() {
    if (!g_rc.interBody || DBG_OFF(16)) return;
    static V3 coms[kMaxBodies];
    static Body* bs[kMaxBodies];
    int nb = 0;
    for (int i = 0; i < g_nBodies; i++) {
        Body* b = g_bodies[i];
        if (b->state == S_SIM || b->state == S_REST) bs[nb++] = b;
    }
    if (nb < 2) return;
    for (int it = 0; it < 2; it++) {   // reduced from 3 to 2 iterations: less cumulative drift
        for (int i = 0; i < nb; i++) coms[i] = CentreOfMass(bs[i]);
        for (int a = 0; a < nb; a++) for (int c = a + 1; c < nb; c++) {
            V3 dc = coms[a] - coms[c];
            if (Dot(dc, dc) > 90.0f * 90.0f) continue;   // broadphase: whole bodies apart
            Body* A = bs[a];
            Body* B = bs[c];
            for (int i = 0; i < A->np; i++) {
                float wi = BodyInvM(A, i);
                for (int j = 0; j < B->np; j++) {
                    float wj = BodyInvM(B, j);
                    float wsum = wi + wj;
                    if (wsum <= 0) continue;
                    V3 d = A->p[i] - B->p[j];
                    float r = (A->selfR[i] + B->selfR[j]) * 0.85f;
                    float l2 = Dot(d, d);
                    if (l2 >= r * r || l2 < 1e-8f) continue;
                    float l = Sqrt(l2);
                    float rawPen = r - l;
                    float corr = rawPen * 0.4f / (l * wsum);   // reduced from 0.6 to 0.4: gentler inter-body collision reduces drift
                    A->p[i] += d * (corr * wi);
                    B->p[j] -= d * (corr * wj);
                    if (rawPen > 8) { WakeBody(A); WakeBody(B); }
                }
            }
            CollideSegPoints(A, B);
            CollideSegPoints(B, A);
        }
    }
}

bool Sane(Body* b) {
    for (int i = 0; i < b->np; i++)
        if (!Finite(b->p[i]) || Len(b->p[i] - b->p[P_PELVIS]) > 400 || !Finite(b->v[i])) return false;
    return true;
}

// New bone matrices from the points, written as the game's local (parent-relative) matrices
static int SlotOfBone(Body* b, int bone) { for (int k = 0; k < B_COUNT; k++) if (b->bi[k] == bone) return k; return -1; }

// Apply the rigid joint limits to the pose rotations before they are written. This is
// where the swing/twist limits act on the drawn skeleton: they clamp the relative
// rotation between parent and child (bounded by each joint's own table entry), which the
// point solver cannot express.
static Xf XfFromQ(const Q& q, const V3& t) {   // bone matrix from an orientation and a position
    Xf m;
    m.r[0] = Rot(q, V3(1, 0, 0)); m.r[1] = Rot(q, V3(0, 1, 0)); m.r[2] = Rot(q, V3(0, 0, 1));
    m.t = t;
    return m;
}
// PD motor on every joint towards its rest pose, with the target clipped to the joint
// limits (the limits are re-projected right after) and a hard cap on the correction per
// step. `strength` comes from the muscle timer: 1 just after death, 0 when it is over.
static void MotorPass(Body* b, float dt, float strength) {
    if (strength <= 0) return;
    for (int j = 0; j < b->nJoints; j++) {
        RigidJoint& rj = b->joints[j];
        BoneBody& pb = b->rigid[rj.parent];
        BoneBody& cb = b->rigid[rj.child];
        Q rel = Mul(Conj(pb.q), cb.q);
        Q dev = Mul(Conj(rj.restRel), rel);
        if (dev.w < 0) dev = Q(-dev.w, -dev.x, -dev.y, -dev.z);
        float ang = 2 * Acos(dev.w > 1 ? 1 : dev.w);
        V3 err = Norm(V3(dev.x, dev.y, dev.z), V3(1, 0, 0)) * ang;
        V3 vel = err - rj.errPrev;   // per-frame change (a discrete D term)
        rj.errPrev = err;
        V3 cmd = err * (-kMotorKp * strength) - vel * kMotorKd;   // dev points rest -> current
        float step = kMotorMaxStep * strength;
        float cl = Len(cmd);
        if (cl > step) cmd = cmd * (step / cl);
        if (Len(cmd) > 1e-6f) {
            Q corr = AxisAngle(Norm(cmd), Len(cmd));
            cb.q = Normalize(Mul(pb.q, Mul(rj.restRel, Mul(corr, dev))));
        }
    }
}

static void RigidProjectPose(Body* b) {
    if (!b->rigidStarted) return;
    for (int k = 0; k < b->nRigid; k++) {   // qBone is "since start": the joint math wants world orientations
        int bone = b->rigid[k].bone;
        int slot = SlotOfBone(b, bone);
        if (slot >= 0) b->rigid[k].q = Mul(b->qBone[slot], QFromBasis(b->world0[bone]));   // XRotate applies q after the bone
        else {   // extra bone: the same swing its role-5 pose uses
            int j = b->bonePt[bone], parPt = -1;
            for (int k2 = 0; k2 < b->nAtt; k2++) if (b->attPoint[k2] == j) parPt = b->attParent[k2];
            if (parPt >= 0)
                b->rigid[k].q = Swing(Norm(b->p0[j] - b->p0[parPt]), Norm(b->p[j] - b->p[parPt], Norm(b->world0[bone].r[0])));
        }
    }
    int fixed = 0; float worstEx = 0; int worstJ = -1;
    for (int it = 0; it < 4; it++) {   // iterate to convergence: one pass leaves residual twist
        worstEx = 0;
        for (int j = 0; j < b->nJoints; j++) {
            float ex = ProjectJoint(b->joints[j], b->rigid[b->joints[j].parent], b->rigid[b->joints[j].child], true);
            if (ex > 0) { fixed++; if (ex > worstEx) { worstEx = ex; worstJ = j; } }
        }
        if (worstEx < 1.0f) break;
    }
#ifdef RAG_HARNESS
    {   // 5b: what the projection is doing, per frame (first frames only)
        static int logged;
        if (logged < 12) {
            logged++;
            Log("rigid pose: %d/%d joints over limit, worst %.0f deg (joint %d: bone %d -> %d)", fixed, b->nJoints, worstEx, worstJ, worstJ >= 0 ? b->rigid[b->joints[worstJ].parent].bone : -1, worstJ >= 0 ? b->rigid[b->joints[worstJ].child].bone : -1);
            for (int j = 0; j < b->nJoints; j++) {   // the deviation the rigid layer sees AFTER projection
                RigidJoint& rj = b->joints[j];
                Q rel = Mul(Conj(b->rigid[rj.parent].q), b->rigid[rj.child].q);
                Q dev = Mul(Conj(rj.restRel), rel);
                float dd = dev.x * rj.axis.x + dev.y * rj.axis.y + dev.z * rj.axis.z;
                float ang = QAngleDeg(Normalize(Q(dev.w, rj.axis.x * dd, rj.axis.y * dd, rj.axis.z * dd)));
                if (ang > 20) Log("  joint %d (%d -> %d) dev twist after %.0f", j, b->rigid[rj.parent].bone, b->rigid[rj.child].bone, ang);
            }
        }
    }
#endif
    // motors: PD towards the rest pose while the dying muscles last, with the target
    // clipped to the joint limits (re-projected below) and a hard cap per step. The
    // rigid-layer version of Muscles(): pose only, it adds no energy to the simulation.
    MotorPass(b, 1.0f / 60, Muscle(b));
    for (int j = 0; j < b->nJoints; j++)   // clip the motor's target to the limits (Bullet does this too)
        ProjectJoint(b->joints[j], b->rigid[b->joints[j].parent], b->rigid[b->joints[j].child], true);
    for (int k = 0; k < b->nRigid; k++) {
        int slot = SlotOfBone(b, b->rigid[k].bone);
        if (slot >= 0) b->qBone[slot] = Normalize(Mul(b->rigid[k].q, Conj(QFromBasis(b->world0[b->rigid[k].bone]))));
    }
}
void WritePose(Body* b) {
    UpdateBoneRotations(b);
    if (g_rc.rigidJoints) RigidProjectPose(b);
    // Rate-limit bone orientation changes: extremity orientations come from shortest-arc
    // swings between point directions, so point micro-jitter flips hand/foot roll frame
    // to frame while positions barely move (visible mesh flicker at rest, worst at the
    // synthetic hand point). Cap the per-update turn; legitimate fast motion at 60 Hz
    // skin updates stays well under this.
    if (b->prevBoneValid) {
        const float kMaxBoneStep = 0.45f;   // radians per skin update (~26 deg)
        for (int k = 0; k < B_COUNT; k++) {
            int bone = b->bi[k];
            if (bone < 0 || b->role[bone] == 0) continue;
            Q dq = Mul(b->qBone[k], Conj(b->prevBone[k]));
            if (dq.w < 0) dq = Q(-dq.w, -dq.x, -dq.y, -dq.z);
            float ang = 2 * Acos(dq.w > 1 ? 1 : dq.w);
            if (ang > kMaxBoneStep) b->qBone[k] = Normalize(Mul(Partial(dq, kMaxBoneStep / ang), b->prevBone[k]));
            // hysteresis: ease toward the new orientation so alternating corrections (the
            // rapid hand flapping) average out instead of flipping every update
            Q d2 = Mul(b->qBone[k], Conj(b->prevBone[k]));
            if (d2.w < 0) d2 = Q(-d2.w, -d2.x, -d2.y, -d2.z);
            b->qBone[k] = Normalize(Mul(Partial(d2, 0.6f), b->prevBone[k]));
        }
    }
    Xf w[64];
    Xf rb = RootB(b);
    for (int i = 0; i < b->nb; i++) {
        uint8_t* rec = BoneRec(b, i);
        const Xf& par = b->parent[i] < 0 ? rb : w[b->parent[i]];
        int r = b->role[i];
        if (r == 0) { w[i] = XMul(ReadXf(rec + 0x48), par); continue; }
        int k = 0;
        for (; k < B_COUNT; k++) if (b->bi[k] == i) break;
        if (r == 1 || r == 4) {
            const Cluster& cl = r == 1 ? b->torso : b->upper;
            Q q = g_rc.rigidJoints ? b->qBone[k] : cl.q;   // rotation and offset must agree
            w[i] = XRotate(b->world0[i], q);
            w[i].t = cl.com + Rot(q, b->world0[i].t - cl.com0);
        } else if (r == 2) {
            Q q = g_rc.rigidJoints ? b->qBone[k] : b->head.q;
            w[i] = XRotate(b->world0[i], q);
            w[i].t = b->head.com + Rot(q, b->world0[i].t - b->head.com0);
        } else if (r == 5) {
            // extra bone: swing from its rest direction to the simulated one
            int j = b->bonePt[i], parPt = -1;
            for (int k2 = 0; k2 < b->nAtt; k2++) if (b->attPoint[k2] == j) parPt = b->attParent[k2];
            if (parPt >= 0) {
                if (g_rc.rigidJoints && b->rigidOf[i] >= 0) {
                    w[i] = XfFromQ(b->rigid[b->rigidOf[i]].q, b->p[j]);   // the projected orientation
                } else {
                    V3 d0 = Norm(b->p0[j] - b->p0[parPt]), d1 = Norm(b->p[j] - b->p[parPt], Norm(b->world0[i].r[0]));
                    w[i] = XRotate(b->world0[i], Swing(d0, d1));
                    w[i].t = b->p[j];
                }
            } else w[i] = b->world0[i];
        } else {
            w[i] = XRotate(b->world0[i], b->qBone[k]);
            int pt = -1;
            for (auto& c : kChains) for (int s = 0; s < 3; s++) if (c.bone[s] == k) pt = c.pt[s];
            w[i].t = b->p[pt];
        }
        Xf inv;
        if (!XInverse(par, &inv)) continue;
        Xf local = XMul(w[i], inv);
        memcpy(rec + 0x48, &local, sizeof(Xf));
    }
    for (int k = 0; k < B_COUNT; k++) b->prevBone[k] = b->qBone[k];
    b->prevBoneValid = true;
    *(int*)(b->skel + 0x88) = 1;
}

void TakeHits(Body* b, bool apply) {
    for (int n = 0; n < g_hitCount; n++) {
        const Hit& h = g_hits[(g_hitHead - 1 - n + 32) % 32];
        if (h.chr != b->chr || (int)(h.tick - b->lastHitTick) <= 0) continue;
        if (apply) ApplyHit(b, h);
    }
    for (int n = 0; n < g_hitCount; n++) {
        const Hit& h = g_hits[(g_hitHead - 1 - n + 32) % 32];
        if (h.chr == b->chr && (int)(h.tick - b->lastHitTick) > 0) b->lastHitTick = h.tick;
    }
}
bool NewHit(Body* b, DWORD since) {
    for (int n = 0; n < g_hitCount; n++) {
        const Hit& h = g_hits[(g_hitHead - 1 - n + 32) % 32];
        if (h.chr == b->chr && (int)(h.tick - since) > 0 && (int)(h.tick - b->lastHitTick) > 0) return true;
    }
    return false;
}

// ---- which characters are dead ------------------------------------------------------------
void Scan() {
    for (int i = 0; i < g_nBodies; i++) g_bodies[i]->seen = false;
    uint8_t* eng = Engine();
    if (eng && Readable(eng, 0x4e0)) {
        uint8_t* s = *(uint8_t**)(eng + 0x4d8);
        int wrapOff = 0x4040, cntOff = 0x8040;
        if (!s) { s = *(uint8_t**)(eng + 0x4d4); wrapOff = 0x409c; cntOff = 0x809c; }
        uint8_t** skels = *(uint8_t***)(eng + 0x1b0);
        if (s && skels && Readable(s, cntOff + 4)) {
            int n = *(int*)(s + cntOff);
            if (n > 0 && n <= 0x1000) {
                uint8_t** wr = (uint8_t**)(s + wrapOff);
                for (int i = 0; i < n; i++) {
                    uint8_t* w = wr[i];
                    if (!w || !Readable(w, 0x38)) continue;
                    uint8_t* c = *(uint8_t**)(w + 0x34);
                    if (!c || !Readable(c, 0xdf4)) continue;
                    int st = c[0xdf0];
                    if (!(st == 4 || (st == 3 && g_rc.includeDowned))) continue;
                    if (!IsChar(c)) continue;
                    uint8_t* model = *(uint8_t**)(c + 0x2dc);
                    if (!model || !Readable(model, 0x38) || *(int*)(model + 0x2c) == -1) continue;
                    uint8_t** slot = skels + (*(uint32_t*)(model + 0x20) & 0xffff);
                    if (!Readable(slot, 4)) continue;
                    uint8_t* skel = *slot;
                    if (!skel || !Readable(skel, 0xa0)) continue;
                    Body* found = nullptr;
                    for (int k = 0; k < g_nBodies; k++) if (g_bodies[k]->skel == skel && g_bodies[k]->chr == c) found = g_bodies[k];
                    if (found) { found->seen = true; continue; }
                    if (g_nBodies >= kMaxBodies) continue;
                    Body* b = (Body*)calloc(1, sizeof(Body));
                    b->skel = skel; b->chr = c; b->seen = true;
                    memcpy(b->name, w + 0x12, 32); b->name[32] = 0;
                    // the shots that killed them (just before) count too: they set the stagger
                    b->state = S_WAIT; b->t0 = GetTickCount(); b->lastHitTick = b->t0 - 600;
                    b->nb = 0;
                    g_bodies[g_nBodies++] = b;
                }
            }
        }
    }
    for (int i = 0; i < g_nBodies;) {
        if (!g_bodies[i]->seen) { free(g_bodies[i]); g_bodies[i] = g_bodies[--g_nBodies]; }
        else i++;
    }
}

}  // namespace

#ifdef RAG_HARNESS
void RagDebugPoints(void (*print)(int i, float y, float vy, int contact, float d)) {
    if (!g_nBodies) return;
    Body* b = g_bodies[0];
    for (int i = 0; i < b->np; i++) print(i, b->p[i].y, Len(b->v[i]), b->contact[i] ? (int)(b->planeN[i].y * 100) : -999, b->p[i].z);
}
float RagDebugRoll(int ci) {   // axial roll of limb ci since the start, degrees (the joint limit's target)
    return g_nBodies ? RollDeg(g_bodies[0], ci) : 0;
}
int RagDebugState() {   // 0 wait, 1 sim, 2 rest, 3 lying, 4 off; -1 no body
    return g_nBodies ? g_bodies[0]->state : -1;
}
// 5b: the projection's rest state for a joint, so tests measure against the same rest.
int RagDebugJointIndex(int parentBone, int childBone) {
    if (!g_nBodies) return -1;
    Body* b = g_bodies[0];
    if (!b->rigidStarted) RigidStart(b);   // the rest state exists in both modes for measuring
    for (int j = 0; j < b->nJoints; j++)
        if (b->rigid[b->joints[j].parent].bone == parentBone && b->rigid[b->joints[j].child].bone == childBone) return j;
    return -1;
}
void RagDebugJointRest(int k, float* rest4, float* axis3) {
    Q id;
    memcpy(rest4, &id, 16);
    axis3[0] = axis3[1] = axis3[2] = 0;
    if (!g_nBodies || k < 0 || k >= g_bodies[0]->nJoints) return;
    RigidJoint& rj = g_bodies[0]->joints[k];
    rest4[0] = rj.restRel.w; rest4[1] = rj.restRel.x; rest4[2] = rj.restRel.y; rest4[3] = rj.restRel.z;
    axis3[0] = rj.axis.x; axis3[1] = rj.axis.y; axis3[2] = rj.axis.z;
}
// Unit test for the rigid joint projection: twist a ball joint past its limit, project,
// return the residual twist (degrees). -1 when there is nothing to test.
float RagDebugJointProject(int twistDeg) {
    if (!g_nBodies) return -1;
    Body* b = g_bodies[0];
    int j = 0;
    for (; j < b->nJoints; j++) if (b->joints[j].kind == 0) break;
    if (j >= b->nJoints) return -1;
    RigidStart(b);
    ProjectJointLimits(b);
    RigidJoint& rj = b->joints[j];
    BoneBody& pb = b->rigid[rj.parent];
    BoneBody& cb = b->rigid[rj.child];
    cb.q = Normalize(Mul(pb.q, AxisAngle(rj.axis, twistDeg * kDeg)));   // pure twist about the joint axis
    ProjectJoint(rj, pb, cb);
    Q rel = Mul(Conj(pb.q), cb.q);
    Q dev = Mul(Conj(rj.restRel), rel);
    float d = dev.x * rj.axis.x + dev.y * rj.axis.y + dev.z * rj.axis.z;
    return QAngleDeg(Normalize(Q(dev.w, rj.axis.x * d, rj.axis.y * d, rj.axis.z * d)));
}
// Unit test for the motor: put a ball joint `deg` off its rest pose, run the PD motor for
// `steps` frames, return the remaining deviation (degrees).
float RagDebugJointMotor(int deg, int steps) {
    if (!g_nBodies) return -1;
    Body* b = g_bodies[0];
    int j = 0;
    for (; j < b->nJoints; j++) if (b->joints[j].kind == 0) break;
    if (j >= b->nJoints) return -1;
    RigidStart(b);
    ProjectJointLimits(b);
    RigidJoint& rj = b->joints[j];
    BoneBody& pb = b->rigid[rj.parent];
    BoneBody& cb = b->rigid[rj.child];
    rj.errPrev = V3();
    cb.q = Normalize(Mul(pb.q, Mul(rj.restRel, AxisAngle(rj.axis, deg * kDeg))));
    for (int i = 0; i < steps; i++) {
        MotorPass(b, 1.0f / 60, 1.0f);
        ProjectJoint(rj, pb, cb);
    }
    Q rel = Mul(Conj(pb.q), cb.q);
    Q dev = Mul(Conj(rj.restRel), rel);
    if (dev.w < 0) dev = Q(-dev.w, -dev.x, -dev.y, -dev.z);
    return 2 * Acos(dev.w > 1 ? 1 : dev.w) / kDeg;
}

// Same unit test along the second swing span (the elliptical cone's other axis).
float RagDebugJointSwing(int swingDeg) {
    if (!g_nBodies) return -1;
    Body* b = g_bodies[0];
    int j = 0;
    for (; j < b->nJoints; j++) if (b->joints[j].kind == 0) break;
    if (j >= b->nJoints) return -1;
    RigidStart(b);
    ProjectJointLimits(b);
    RigidJoint& rj = b->joints[j];
    BoneBody& pb = b->rigid[rj.parent];
    BoneBody& cb = b->rigid[rj.child];
    V3 e2 = Cross(rj.axis, rj.e1);
    cb.q = Normalize(Mul(pb.q, AxisAngle(e2, swingDeg * kDeg)));
    ProjectJoint(rj, pb, cb);
    Q rel = Mul(Conj(pb.q), cb.q);
    Q dev = Mul(Conj(rj.restRel), rel);
    float d = dev.x * rj.axis.x + dev.y * rj.axis.y + dev.z * rj.axis.z;
    Q tw = Normalize(Q(dev.w, rj.axis.x * d, rj.axis.y * d, rj.axis.z * d));
    return QAngleDeg(Normalize(Mul(dev, Conj(tw))));
}
#endif

extern "C" void __cdecl RagOnHit(const float* bullet, const uint32_t* args) {
    if (!g_rc.enabled || g_rc.bulletPush <= 0 || !Readable(bullet, 0x18) || !Readable(args, 0x14)) return;
#ifndef RAG_HARNESS
    if (!InMissionSession()) return;   // attract-mode fire during menu scene loads hits half-built actors
#endif
    uint8_t* c = (uint8_t*)(uintptr_t)args[0];
    if (!c || !Readable(c, 0x28)) return;
    V3 from(bullet[0], bullet[1], bullet[2]), to(bullet[3], bullet[4], bullet[5]);
    V3 d = to - from;
    float l = Len(d);
    if (!(l > 0.001f && l < 1e6f)) return;
    const float* off = (const float*)(args + 2);
    V3 pos(*(float*)(c + 0x1c) + off[0], *(float*)(c + 0x20) + off[1], *(float*)(c + 0x24) + off[2]);
    if (!Finite(pos)) return;
    Hit& h = g_hits[g_hitHead];
    h.chr = c; h.tick = GetTickCount(); h.pos = pos; h.from = from; h.dir = d * (1.0f / l);
    if (h.tick == 0) h.tick = 1;
    g_hitHead = (g_hitHead + 1) % 32;
    if (g_hitCount < 32) g_hitCount++;
    if (g_hitLogs < 3) { g_hitLogs++; Log("bullet hit seen at %.0f, %.0f, %.0f", pos.x, pos.y, pos.z); }
}

// Debug aid (env RAG_DUMP_SKEL=1): dump the native bone hierarchy we build on.
// One line per bone: index, name, parent, world and local translation.
static int g_skelDumps;
static void DumpSkeleton(uint8_t* skel, const char* who) {
    if (g_skelDumps >= 3 || !Readable(skel, 0xa0)) return;
    int nb = *(int*)(skel + 0x54);
    uint8_t* bones = *(uint8_t**)(skel + 0x50);
    if (nb < 1 || nb > 64 || !Readable(bones, nb * 0x94)) return;
    if (nb < 20) return;   // only character skeletons are interesting here
    g_skelDumps++;
    Log("skel dump %s: %d bones", who, nb);
    {   // classify it the way Prepare would, to check against real data
        static Body tmp;
        memset(&tmp, 0, sizeof(tmp));
        tmp.skel = skel;
        memcpy(tmp.name, who, 4);
        bool ok = Prepare(&tmp);
        Log("  classify: %s", ok ? "ok" : "FAILED");
        if (ok)
            for (int k = 0; k < B_COUNT; k++) {
                char bnm[21];
                Log("  slot %2d -> bone %2d (%s)", k, tmp.bi[k], BoneName(&tmp, tmp.bi[k], bnm));
            }
        if (ok) {
            Log("  rigid model: %d bodies, %d joints", tmp.nRigid, tmp.nJoints);
            for (int j = 0; j < tmp.nJoints; j++) {
                const RigidJoint& rj = tmp.joints[j];
                char n1[21], n2[21];
                Log("    joint %2d %-18s -> %-18s kind %d cone %3.0f twist %+3.0f..%+3.0f hinge %.0f",
                    j, BoneName(&tmp, tmp.rigid[rj.parent].bone, n1), BoneName(&tmp, tmp.rigid[rj.child].bone, n2),
                    rj.kind, rj.swingCone / kDeg, rj.twistMin / kDeg, rj.twistMax / kDeg, rj.hingeMax / kDeg);
            }
        }
    }
    for (int i = 0; i < nb; i++) {
        uint8_t* rec = bones + i * 0x94;
        char nm[21]; memcpy(nm, rec, 20); nm[20] = 0;
        int par = *(uint16_t*)(rec + 0x14);
        if (par == 0xffff) par = -1;
        const float* wt = (const float*)(rec + 0x18 + 0x24);
        const float* lt = (const float*)(rec + 0x48 + 0x24);
        Log("  %2d %-20s par %2d world %.1f %.1f %.1f local %.1f %.1f %.1f", i, nm, par, wt[0], wt[1], wt[2], lt[0], lt[1], lt[2]);
        if (i < 3) {   // unknown fields: would hold joint limits if the skeleton carried any
            const uint32_t* u = (const uint32_t*)rec;
            Log("       par %04x at16 %04x | tail: %08x %08x %08x %08x %08x %08x %08x",
                u[5] & 0xffff, u[5] >> 16, u[30], u[31], u[32], u[33], u[34], u[35], u[36]);
        }
    }
}

// Resting-body world checks (S_REST reactivation): is anything still under the body, and
// has geometry moved between a point and the pelvis since the body came to rest?
static bool BodySupported(Body* b) {
    const int supPts[4] = {P_PELVIS, P_CHEST, kChains[2].pt[3], kChains[3].pt[3]};
    for (int s2 = 0; s2 < 4; s2++) {
        int pi = supPts[s2];
        if (pi >= b->np) continue;
        V3 h, n;
        float reach = b->worldR[pi] + 6.f;
        if (Trace(b, b->p[pi] + V3(0, reach, 0), b->p[pi] - V3(0, reach, 0), &h, &n)) return true;
    }
    return false;
}
static bool BodyPenetrated(Body* b) {
    for (int i = 0; i < b->np; i++) {
        if (i == P_PELVIS || !Collides(i)) continue;
        V3 h, n;
        if (Trace(b, b->p[i], b->p[P_PELVIS], &h, &n) && Len(h - b->p[i]) < Len(b->p[P_PELVIS] - b->p[i]) - 2.f) return true;
    }
    return false;
}

extern "C" int __cdecl RagOnSkin(uint8_t* skin) {
    if (!g_rc.enabled || !skin || !Readable(skin, 0xb8)) return 1;
#ifndef RAG_HARNESS
    {   // a freed/half-built object has a garbage vtable: running the original would jump through it
        uint32_t svt = *(uint32_t*)skin;
        if (svt < SWAT_EXE_BASE || svt >= SWAT_EXE_IMAGE_END) {
            static int logged;
            if (logged < 5) { logged++; Log("[DEBUG-rag] bad skin vtable %08x: caller %08x - skipping", svt, (unsigned)g_ragCaller); }
            return 0;
        }
    }
#endif
    DWORD tick = GetTickCount();
    if (tick - g_lastScan >= 100) { g_lastScan = tick; Scan(); }
    if (tick != g_lastInterTick) { g_lastInterTick = tick; InterBodyCollide(); }
    uint8_t* skel = *(uint8_t**)(skin + 0x78);
    if (!skel || !Readable(skel, 0xa0)) {
#ifndef RAG_HARNESS
        Log("[DEBUG-rag] %s skeleton: caller %08x", skel ? "unreadable" : "null", (unsigned)g_ragCaller);
#endif
        return 0;
    }
#ifndef RAG_HARNESS
    // The part loader (0x5744xx) calls SKIN_UPDATE on half-built part objects whose
    // skeleton pointer may be non-null but whose model/mesh fields are still zero.
    // The original body dereferences skin+0x80 (model) and skin+0x7c/+0x70 (vertex
    // buffer / mesh) unconditionally, so a missing field is a wild jump. Skip those.
    {
        uint8_t* model = *(uint8_t**)(skin + 0x80);
        if (!model || !Readable(model, 0x70) ||
            !*(uint8_t**)(skin + 0x7c) || !*(uint8_t**)(skin + 0x70)) {
            static int logged2;
            if (logged2 < 5) { logged2++; Log("[DEBUG-rag] half-built part (model=%p mesh=%p skel=%p): caller %08x - skipping", (void*)model, *(void**)(skin + 0x70), (void*)skel, (unsigned)g_ragCaller); }
            return 0;
        }
    }
#endif
#ifndef RAG_HARNESS
    if (getenv("RAG_DUMP_SKEL")) DumpSkeleton(skel, "skin");
#endif
    if (*(int*)(skel + 0x54) >= 20) SampleAnim(skel);   // learn the animation's joint ranges while alive
    Body* b = nullptr;
    for (int i = 0; i < g_nBodies; i++) if (g_bodies[i]->skel == skel) { b = g_bodies[i]; break; }
    if (!b || b->state == S_OFF || !Readable(skel, 0xa0)) return 1;
    if (b->nb == 0) {
        if (!Prepare(b)) { b->state = S_OFF; return 1; }
    } else if (*(int*)(skel + 0x54) != b->nb || *(uint8_t**)(skel + 0x50) != b->bones) {
        b->state = S_OFF; return 1;
    }
    switch (b->state) {
    case S_WAIT: {
        if (*(int*)(skel + 0x88)) RunFk(skel);
        Xf w[64];
        ReadWorld(b, w);
        V3 cur[kMaxPts];
        PointsFromWorld(b, w, cur);
        if (!b->waitInit) { b->waitInit = true; b->waitP0 = cur[P_PELVIS]; b->waitMinY = cur[P_PELVIS].y; }
        if (cur[P_PELVIS].y < b->waitMinY) b->waitMinY = cur[P_PELVIS].y;
        if (b->waitP0.y - b->waitMinY > 10.f || Len(cur[P_PELVIS] - b->waitP0) > 20.f) b->witnessedFall = true;
        float md = 0;
        if (b->lastValid) for (int i = 0; i < b->np; i++) { float d = Len(cur[i] - b->lastP[i]); if (d > md) md = d; }
        if (b->lastValid && md < 0.35f) { if (!b->stillSince) b->stillSince = tick; b->stillFrames++; }
        else { b->stillSince = 0; b->stillFrames = 0; }
        memcpy(b->lastP, cur, sizeof(b->lastP));
        b->lastT = Now(); b->lastValid = true;
        DWORD elapsed = tick - b->t0;
        DWORD delayMs = (DWORD)(g_rc.delay * 1000);
        bool settled = b->stillSince && (tick - b->stillSince >= 100);   // ~100 ms of near-still pose: death anim finished (time-based: skin updates are not uniform rate)
        bool hybrid = g_rc.settleCapture >= 2;
        // Hybrid: hand over at an explicit "halfway" time (HybridDelay), not merely when the
        // fall has slowed - the start of a death animation is slow too, so a slowdown test
        // triggers far too early. Still requires the fall to be witnessed.
        bool halfway = elapsed >= (DWORD)Fmax((float)delayMs, g_rc.hybridDelay * 1000.f);
        bool ready = hybrid ? (halfway && b->witnessedFall) : settled;
        bool due;
        if (g_rc.settleCapture) due = (elapsed >= delayMs && ready) || elapsed >= delayMs + 4000;
        else due = elapsed >= delayMs;
        if (due) {
            bool capDue = !ready;
            if (g_rc.settleCapture == 1 && settled) b->settleActivated = true;
            if (g_rc.settleCapture && ready && b->witnessedFall) {
                if (hybrid) Log("'%s': hybrid takeover after %.2f s (drop %.0f) - ragdoll from mid-animation pose without launch", b->name, elapsed / 1000.f, b->waitP0.y - b->waitMinY);
                else Log("'%s': death pose settled after %.2f s (drop %.0f) - ragdoll from final pose", b->name, elapsed / 1000.f, b->waitP0.y - b->waitMinY);
            }
            else if (g_rc.settleCapture) Log("'%s': death pose never settled (%.2f s) - ragdoll from the current pose without velocity", b->name, elapsed / 1000.f);
            if (capDue || hybrid) b->lastValid = false;   // start with zero velocities (mid-animation capture carries no momentum)
            if (!Activate(b, false)) { b->state = S_OFF; return 1; }
            TakeHits(b, b->state == S_SIM);
            if (b->state == S_SIM) { WritePose(b); *(int*)(skin + 0xb4) = 0; }
            return 1;
        }
        return 1;
    }
    case S_LYING:
        if (NewHit(b, b->tLying)) {
            if (!Activate(b, true)) { b->state = S_OFF; return 1; }
            TakeHits(b, true);
            WritePose(b); *(int*)(skin + 0xb4) = 0;
        }
        return 1;
    case S_REST: {
        bool byHit = NewHit(b, 0);
        bool wake = byHit;
        if (!wake && tick - b->restCheckT >= 250) {
            // The world can move under a resting body (a door opening/closing is the common
            // case): frozen WritePose would leave it levitating or intersected. Wake only on
            // CHANGES since rest began: newly penetrated geometry (a door leaf sweeping in)
            // or support lost on two consecutive checks. Baseline state is captured at the
            // first check (with a 1 s grace): a body already wedged when it came to rest
            // stays put - reactivating on static intersection only spins it against the
            // leaf (observed 2026-12-23: continuous waking/spinning while a door was shut
            // through the body).
            b->restCheckT = tick;
            bool supported = BodySupported(b);
            bool penetrated = BodyPenetrated(b);
            if (!b->restBaseSet) {
                b->restBaseSet = true; b->restEnterT = tick; b->prevPenetrated = penetrated;
                b->supportStrikes = supported ? 0 : 1;
            } else {
                b->supportStrikes = supported ? 0 : b->supportStrikes + 1;
                if (tick - b->restEnterT >= 1000) {
                    if (penetrated && !b->prevPenetrated) { wake = true; Log("'%s': geometry moved into the body at rest - reactivating", b->name); }
                    else if (b->supportStrikes >= 2) { wake = true; Log("'%s': support lost at rest - reactivating", b->name); }
                }
                b->prevPenetrated = penetrated;
            }
        }
        if (!wake) { WritePose(b); return 1; }
        if (byHit) { b->state = S_SIM; b->settleActivated = false; b->stillTime = 0; b->stillCount = 0; if (b->simTime > 2) b->simTime = 2; QueryPerformanceCounter(&b->lastQpc); }
        else {
            // settleActivated intentionally kept as-is: PushOutOfSolids against a moving
            // leaf only spins the body; plane contacts + gravity re-settle it.
            for (int i = 0; i < b->np; i++) { b->contact[i] = false; b->snap[i] = b->p[i]; }
            b->stillTime = 0; b->stillCount = 0; b->snapTime = 0; b->simTime = 0;
            b->state = S_SIM; QueryPerformanceCounter(&b->lastQpc);
        }
        // fall through: simulate again
    }
    case S_SIM: {
        LARGE_INTEGER now, f; QueryPerformanceCounter(&now); QueryPerformanceFrequency(&f);
        float dt = (float)((double)(now.QuadPart - b->lastQpc.QuadPart) / (double)f.QuadPart);
        if (dt >= 0.004f) {
            b->lastQpc = now;
            if (dt > 0.05f) dt = 0.05f;
            TakeHits(b, true);
            int n = (int)ceil(dt * 120); if (n < 1) n = 1; if (n > 6) n = 6;
            for (int s = 0; s < n; s++) Step(b, dt / n);
            TwistLog(b);   // TEMP twist diagnostics
            if (!Sane(b)) {
                int bad = -1; float bd = 0; bool bn = false;
                for (int i = 0; i < b->np; i++) {
                    if (!Finite(b->p[i]) || !Finite(b->v[i])) { bad = i; bn = true; break; }
                    float d = Len(b->p[i] - b->p[P_PELVIS]);
                    if (d > bd) { bd = d; bad = i; }
                }
                bool snapOk = true;
                for (int i = 0; i < b->np; i++) if (!Finite(b->snap[i])) { snapOk = false; break; }
                if (snapOk) {   // snap[] only ever holds sane poses: freeze there instead of abandoning the body (S_OFF leaves it to the game's finished death anim, where it can vanish into the terrain)
                    for (int i = 0; i < b->np; i++) { b->p[i] = b->snap[i]; b->v[i] = V3(); }
                    b->state = S_REST; b->stillCount = 0; b->stillTime = 0; b->restBaseSet = false; b->supportStrikes = 0; b->prevPenetrated = false; b->restCheckT = 0;
                    Log("[RAGDBG] '%s': simulation went wrong (pt %d %s dist %.0f) - restored last sane pose and resting", b->name, bad, bn ? "non-finite" : "too far from pelvis", bd);
                    WritePose(b); *(int*)(skin + 0xb4) = 0; return 1;
                }
                Log("'%s': simulation went wrong - body left to the game", b->name);
                b->state = S_OFF; return 1;
            }
            if (b->simTime - b->snapTime >= 0.25f) {
                float moved = 0;
                for (int i = 0; i < b->np; i++) { float m = Len(b->p[i] - b->snap[i]); if (m > moved) moved = m; b->snap[i] = b->p[i]; }
                b->stillCount = moved < 3.0f ? b->stillCount + 1 : 0;   // creep under ~12 u/s counts as still (incl. occasional plane-ease bursts): freezing beats visible drift
                b->snapTime = b->simTime;
            }
            if ((b->simTime > 1 && b->stillCount >= 2) || b->simTime > 8) {
                bool timeout = b->simTime > 8;
                b->state = S_REST; b->restBaseSet = false; b->supportStrikes = 0; b->prevPenetrated = false; b->restCheckT = 0;
                Log("'%s': came to rest after %.1f s%s, %.0f units from where it started, hips %.1f lower, %d steps, final-pass worst %.1f u pt %d | clusters lower %.0f upper %.0f head %.0f deg, att %d", b->name, b->simTime, timeout ? " (timeout)" : "",
                    Len(b->p[P_PELVIS] - b->startPelvis), b->startPelvis.y - b->p[P_PELVIS].y, b->steps, b->finWorst, b->finPt,
                    QAngleDeg(b->torso.q), QAngleDeg(b->upper.q), QAngleDeg(b->head.q), b->nAtt);
            }
        }
        WritePose(b);
        *(int*)(skin + 0xb4) = 0;
        return 1;
    }
    }
}
