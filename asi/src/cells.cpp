// Cells and portals from a loose SWAT 3 .scn file (item 4, modder/QA tools).
//
// Layout per the SCNEdit clean-room reference (Samples/SCNEdit: scntypes.h, CSolidLoader.cpp):
//   header:  "NCSM", version 269, n_ents, n_solids, base_solid_offset, ...
//   each solid at base + sum(previous solid lengths):
//     10 u32: unk, n_verts, n_uvpos, n_faceidx, n_planes, n_nodes, n_surfs, n_cells,
//             n_names, length
//     then surfs (72 bytes each, + 4*n_faceidx shading when hasVertexColors at +60),
//     nodes (16), planes (16), verts (12), uvpos (8), vertidxs (4*n_faceidx),
//     uvidxs (4*n_faceidx), projection (36*n_surfs), cells, names (32 each)
//   cell: name[32], n_nodesidxs, n_portals, n_occluders, skyname[32], nodes id u16 array,
//         portals, cell BVH
//   portal: name[32], nextcell s16, flag1, flag2, plane (4 floats), winding f32,
//           n_verts s32, bb_verts[2] (6 floats), verts (12 * n_verts)
//   cell BVH node: bb_verts[2] (6 floats), n_children u16, n_surfs u16, surfs (u16 each),
//           children recursively; a childless node is a leaf
// Parsing is strictly bounds-checked against the file size; counts are capped.
#include "symbols.h"
#include "qol.h"
#include <stdio.h>

namespace cells {

static Vec<CellInfo> g_cells;
static Vec<PortalInfo> g_portals;
static Vec<LeafBox> g_leaves;
static Vec<float> g_origins;   // entity "origin" triples from the loaded scene (flat x,y,z)
static Vec<float> g_lightPos, g_lightCol;   // light-entity origin/colour triples (classname contains "light")
static bool g_loaded;
static void* g_session;   // mission session the data was loaded in (overlay dies with it)

// BSP data for the current-cell lookup: node_t (16 bytes) has the cell at +0xc and plane at +0,
// plane_t is 4 floats, and plane == -1 marks a leaf. Per-solid bases keep indices meaningful.
struct BspNode { int16_t plane; int8_t area; uint8_t material; int16_t node1, node2, nodep, cell, specialGeomIdx, visframe; };
struct BspPlane { float a, b, c, d; };
static Vec<BspNode> g_nodes;
static Vec<BspPlane> g_planes;
static int g_nodeBase[4096], g_nodeCount[4096];
static int g_planeBase[4096];
static int g_cellBase[4096], g_cellCount[4096];
static int g_maxSolid;

static const uint8_t* g_buf;
static int g_len, g_cur;

static bool Need(int n) { return n >= 0 && g_cur >= 0 && g_cur <= g_len - n; }
static bool Read(void* dst, int n) {
    if (!Need(n)) return false;
    memcpy(dst, g_buf + g_cur, n);
    g_cur += n;
    return true;
}
static bool Skip(int n) { if (!Need(n)) return false; g_cur += n; return true; }

// Mission session object (same source nametags uses: host at engine+0x4d4, client at +0x4d8).
static void* CurrentSession() {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x4e0)) return nullptr;
    uint8_t* s = *(uint8_t**)(eng + 0x4d8);
    if (!s) s = *(uint8_t**)(eng + 0x4d4);
    return s;
}

static bool ParseCellData(int cell, int depth) {
    if (depth > 64) return false;
    float bb[6];
    uint16_t nch = 0, nsurf = 0;
    if (!Read(bb, 24) || !Read(&nch, 2) || !Read(&nsurf, 2)) return false;
    if (depth == 0 && cell >= 0 && cell < g_cells.size()) memcpy(g_cells[cell].bb, bb, sizeof(bb));   // cell extent
    if (!Skip((int)nsurf * 2)) return false;
    if (nch == 0) {
        LeafBox lb = {};
        lb.cell = cell;
        memcpy(lb.bb, bb, sizeof(lb.bb));
        g_leaves.push(lb);
    }
    for (int i = 0; i < nch; i++) if (!ParseCellData(cell, depth + 1)) return false;
    return true;
}

static bool ParseSolid(int solidIdx, uint32_t* solidLen) {
    uint32_t h[10];
    if (!Read(h, 40)) return false;
    *solidLen = h[9];
    uint32_t n_verts = h[1], n_uvpos = h[2], n_faceidx = h[3], n_planes = h[4], n_nodes = h[5];
    uint32_t n_surfs = h[6], n_cells = h[7], n_names = h[8];
    if (n_surfs > 65536 || n_cells > 4096 || n_nodes > 0x100000 || n_verts > 0x400000 ||
        n_uvpos > 0x400000 || n_faceidx > 0x400000 || n_planes > 0x100000 || n_names > 65536) return false;
    if (solidIdx < 0 || solidIdx >= 4096) return false;
    g_maxSolid = solidIdx + 1;
    for (uint32_t i = 0; i < n_surfs; i++) {
        uint8_t surf[72];
        if (!Read(surf, 72)) return false;
        uint16_t hasVC = *(uint16_t*)(surf + 60), flen = *(uint16_t*)(surf + 58);
        if (hasVC == 1 && !Skip((int)flen * 4)) return false;
    }
    g_nodeBase[solidIdx] = g_nodes.size();
    g_nodeCount[solidIdx] = (int)n_nodes;
    for (uint32_t i = 0; i < n_nodes; i++) {
        BspNode nd;
        if (!Read(&nd, 16)) return false;
        g_nodes.push(nd);
    }
    g_planeBase[solidIdx] = g_planes.size();
    for (uint32_t i = 0; i < n_planes; i++) {
        BspPlane pl;
        if (!Read(&pl, 16)) return false;
        g_planes.push(pl);
    }
    if (!Skip((int)n_verts * 12)) return false;
    if (!Skip((int)n_uvpos * 8)) return false;
    if (!Skip((int)n_faceidx * 4)) return false;
    if (!Skip((int)n_faceidx * 4)) return false;
    if (!Skip((int)n_surfs * 36)) return false;
    g_cellBase[solidIdx] = g_cells.size();
    g_cellCount[solidIdx] = (int)n_cells;
    for (uint32_t i = 0; i < n_cells; i++) {
        CellInfo ci = {};
        ci.solid = solidIdx;
        uint8_t nm[32], sky[32];
        int32_t nn = 0, np = 0, no = 0;
        if (!Read(nm, 32) || !Read(&nn, 4) || !Read(&np, 4) || !Read(&no, 4) || !Read(sky, 32)) return false;
        memcpy(ci.name, nm, 32);
        memcpy(ci.sky, sky, 32);
        ci.nodes = nn; ci.portals = np; ci.occluders = no;
        if (nn < 0 || np < 0 || nn > 65536 || np > 4096) return false;
        g_cells.push(ci);
        const int cellIdx = g_cells.size() - 1;
        if (!Skip(nn * 2)) return false;
        for (int p = 0; p < np; p++) {
            uint8_t pn[32];
            int16_t next = 0;
            uint8_t f1 = 0, f2 = 0;
            float plane[4], winding, bb[6];
            int32_t nv = 0;
            if (!Read(pn, 32) || !Read(&next, 2) || !Read(&f1, 1) || !Read(&f2, 1) ||
                !Read(plane, 16) || !Read(&winding, 4) || !Read(&nv, 4) || !Read(bb, 24)) return false;
            if (nv < 0 || nv > 4096) return false;
            if (!Skip(nv * 12)) return false;
            PortalInfo pi = {};
            pi.cell = cellIdx;
            pi.nextCell = next;
            pi.nVerts = nv;
            memcpy(pi.bb, bb, sizeof(pi.bb));
            g_portals.push(pi);
        }
        if (!ParseCellData(cellIdx, 0)) return false;
    }
    if (!Skip((int)n_names * 32)) return false;
    return true;
}

// Shared image parse: g_buf/g_len hold the complete .scn image (file contents or the loaded
// scene already inflated by the engine). Fills the cell/portal/leaf lists.
static bool ParseImage() {
    g_cur = 0;
    g_origins.clear();
    char magic[4];
    uint32_t version = 0, datalen = 0, n_ents = 0, n_solids = 0, base = 0, skip = 0;
    uint32_t ents_off2 = 0, ents_size = 0;
    bool ok = Read(magic, 4) && Read(&version, 4) && Read(&datalen, 4) && Read(&n_ents, 4) &&
              Read(&n_solids, 4) && Read(&base, 4);
    for (int i = 0; ok && i < 4; i++) ok = Read(&skip, 4);   // solid lengths, planes offset
    for (int i = 0; ok && i < 3; i++) ok = Read(&skip, 4);   // ents offset/length/version
    ok = ok && Read(&ents_off2, 4) && Read(&ents_size, 4);
    if (!ok || memcmp(magic, "NCSM", 4) || version != 269) return false;
    if (n_solids == 0 || n_solids > 4096 || base >= (uint32_t)g_len) return false;
    int offset = (int)base;
    for (uint32_t i = 0; ok && i < n_solids; i++) {
        g_cur = offset;
        uint32_t len = 0;
        ok = ParseSolid((int)i, &len);
        if (!ok) {
            Log("cells: solid %u failed at %d (start %d, file %d, n_solids %u, base %u)",
                i, g_cur, offset, g_len, n_solids, base);
            return false;
        }
        if (i < n_solids - 1) {
            if (len == 0 || offset + (int)len <= offset || offset + (int)len > g_len) {
                Log("cells: solid %u bad length %u at %d", i, len, offset);
                return false;
            }
            offset += (int)len;
        }
    }
    // entity key/value strings: collect "origin" triples (used to identify which scene a
    // running mission uses). A malformed entity section never fails the scene itself.
    if (ok && ents_off2 && ents_size && ents_off2 < (uint32_t)g_len) {
        g_cur = (int)ents_off2;
        bool eok = true;
        for (uint32_t e = 0; e < n_ents && eok; e++) {
            uint32_t nf = 0, sref = 0;
            eok = Read(&nf, 4) && Read(&sref, 4);
            if (!eok || nf > 256) break;
            char cls[96] = ""; float lx = 0, ly = 0, lz = 0, lr = 1, lg = 1, lb = 1; bool hasO = false;
            for (uint32_t k = 0; k < nf && eok; k++) {
                uint16_t kl = 0, vl = 0;
                eok = Read(&kl, 2) && Read(&vl, 2);
                if (!eok || kl > 512 || vl > 512) break;
                char key[513], val[513];
                eok = Read(key, kl) && Read(val, vl);
                if (!eok) break;
                key[kl] = 0; val[vl] = 0;
                if (!_stricmp(key, "origin")) {
                    float x = 0, y = 0, z = 0;
                    if (sscanf(val, "%f %f %f", &x, &y, &z) == 3) { g_origins.push(x); g_origins.push(y); g_origins.push(z); lx = x; ly = y; lz = z; hasO = true; }
                } else if (!_stricmp(key, "classname")) {
                    strncpy(cls, val, 95); cls[95] = 0;
                } else if (!_stricmp(key, "color")) {
                    sscanf(val, "%f %f %f", &lr, &lg, &lb);
                }
            }
            if (hasO && strstr(cls, "light")) {
                g_lightPos.push(lx); g_lightPos.push(ly); g_lightPos.push(lz);
                g_lightCol.push(lr); g_lightCol.push(lg); g_lightCol.push(lb);
            }
        }
        if (!eok) g_origins.clear();
    }
    return ok;
}

static void ClearAll() {
    g_cells.clear(); g_portals.clear(); g_leaves.clear(); g_origins.clear(); g_lightPos.clear(); g_lightCol.clear();
    g_nodes.clear(); g_planes.clear();
    memset(g_nodeBase, 0, sizeof(g_nodeBase));
    memset(g_nodeCount, 0, sizeof(g_nodeCount));
    memset(g_planeBase, 0, sizeof(g_planeBase));
    memset(g_cellBase, 0, sizeof(g_cellBase));
    memset(g_cellCount, 0, sizeof(g_cellCount));
    g_maxSolid = 0;
    g_loaded = false;
    g_session = nullptr;
}
bool Load(const char* path) {
    ClearAll();
    FILE* f = fopen(path, "rb");
    if (!f) { Log("cells: cannot open %s", path); return false; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > (64 << 20)) { fclose(f); Log("cells: %s has an unexpected size (%ld)", path, n); return false; }
    uint8_t* buf = (uint8_t*)malloc(n);
    size_t got = buf ? fread(buf, 1, (size_t)n, f) : 0;
    fclose(f);
    if (!buf || got != (size_t)n) { free(buf); Log("cells: read failed for %s", path); return false; }
    g_buf = buf; g_len = (int)n;
    bool ok = ParseImage();
    free(buf);
    g_buf = nullptr;
    if (!ok) { ClearAll(); Log("cells: parse failed in %s", path); return false; }
    g_loaded = true; g_session = CurrentSession();
    Log("cells: %s: %d cells, %d portals, %d leaf boxes", path, g_cells.size(), g_portals.size(), g_leaves.size());
    return true;
}

// Open a scene by name through the engine's own file manager (the same path the mission
// loader uses: FUN_00428540 opens "<scene>.<ext>" via manager vtable+4, reads with vtable+0x14
// and closes with vtable[0](1)). The manager resolves Scenes.res members and inflates them,
// so no zip/inflate code is needed here. PTR_DAT_006b0448+4 holds the manager object.
bool LoadFromManager(const char* member) {
    ClearAll();
    uint8_t* fm = *(uint8_t**)SWAT_G_PENGINE;
    if (!fm || !Readable(fm, 8)) { Log("cells: file manager not available"); return false; }
    uint8_t* mgr = *(uint8_t**)(fm + 4);
    if (!mgr || !Readable(mgr, 4)) { Log("cells: file manager object missing"); return false; }
    void** vt = *(void***)mgr;
    if (!vt || !Readable(vt, 0x18)) { Log("cells: file manager vtable missing"); return false; }
    typedef void* (__thiscall * OpenFn)(void*, const char*);
    void* stream = ((OpenFn)vt[1])(mgr, member);
    if (!stream) { LogV(2, "cells: engine could not open %s", member); return false; }
    void** svt = *(void***)stream;
    if (!svt || !Readable(svt, 0x18)) { Log("cells: stream vtable missing"); return false; }
    typedef int (__thiscall * ReadFn)(void*, void*, int);
    typedef void (__thiscall * CloseFn)(void*, int);
    static uint8_t* buf; static int cap;
    int total = 0;
    for (;;) {
        if (total + 0x10000 > cap) {
            int nc = cap ? cap * 2 : (1 << 20);
            if (nc > (64 << 20)) break;
            uint8_t* nb = (uint8_t*)realloc(buf, nc);
            if (!nb) break;
            buf = nb; cap = nc;
        }
        int got = ((ReadFn)svt[5])(stream, buf + total, cap - total);
        if (got <= 0) break;
        total += got;
    }
    ((CloseFn)svt[0])(stream, 1);
    if (total < 0x98) { Log("cells: %s read only %d bytes", member, total); return false; }
    g_buf = buf; g_len = total;
    bool ok = ParseImage();
    g_buf = nullptr;
    if (!ok) { ClearAll(); Log("cells: parse failed in %s (%d bytes)", member, total); return false; }
    g_loaded = true; g_session = CurrentSession();
    Log("cells: %s (engine file manager): %d cells, %d portals, %d leaf boxes", member, g_cells.size(), g_portals.size(), g_leaves.size());
    return true;
}
// Fallback: the current mission's scene without a file name - look for the loaded image in
// our own memory (magic NCSM, version 269, sane solid count and base offset) and parse it in
// place. Regions are filtered by size and skipped if they are images, guarded or unreadable.
bool LoadCurrent() {
    ClearAll();
    MEMORY_BASIC_INFORMATION mbi;
    uint8_t* addr = nullptr;
    size_t scanned = 0;
    DWORD t0 = GetTickCount();
    while (VirtualQuery(addr, &mbi, sizeof(mbi))) {
        uint8_t* b = (uint8_t*)mbi.BaseAddress;
        size_t sz = mbi.RegionSize;
        const DWORD prot = mbi.Protect;
        bool readable = mbi.State == MEM_COMMIT && !(prot & (PAGE_NOACCESS | PAGE_GUARD)) &&
                        (prot & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY));
        if (readable && mbi.Type != MEM_IMAGE && sz >= (1u << 20) && sz <= (512u << 20)) {
            scanned += sz;
            for (size_t i = 0; i + 0x18 <= sz; i += 4) {
                const uint32_t* q = (const uint32_t*)(b + i);
                if (q[0] != 0x4d43534eu) continue;   // 'NCSM'
                if (q[1] != 269) continue;
                uint32_t n_solids = *(const uint32_t*)(b + i + 0x10);
                uint32_t base = *(const uint32_t*)(b + i + 0x14);
                if (n_solids == 0 || n_solids > 4096 || base < 0x98 || base >= sz - i) continue;
                Log("cells: loaded scene image at %p (%u bytes region tail, %u solids)", b + i, (unsigned)(sz - i), n_solids);
                g_buf = b + i;
                g_len = (int)(sz - i);
                bool ok = ParseImage();
                g_buf = nullptr;
                if (!ok) { Log("cells: loaded scene image did not parse - ignored"); continue; }
                g_loaded = true; g_session = CurrentSession();
                Log("cells: current scene: %d cells, %d portals, %d leaf boxes", g_cells.size(), g_portals.size(), g_leaves.size());
                return true;
            }
        }
        addr = b + sz;
    }
    Log("cells: no loaded scene image found in memory (%u MB scanned in %u ms)", (unsigned)(scanned >> 20), (unsigned)(GetTickCount() - t0));
    return false;
}

bool Loaded() { return g_loaded; }int CellCount() { return g_cells.size(); }
const CellInfo* GetCell(int i) { return i >= 0 && i < g_cells.size() ? &g_cells[i] : nullptr; }
int PortalCount() { return g_portals.size(); }
const PortalInfo* GetPortal(int i) { return i >= 0 && i < g_portals.size() ? &g_portals[i] : nullptr; }
int LeafCount() { return g_leaves.size(); }
const LeafBox* GetLeaf(int i) { return i >= 0 && i < g_leaves.size() ? &g_leaves[i] : nullptr; }

// ---- current mission scene name -----------------------------------------------------------
// Recorded by the gamefix cave at the mission loader (FUN_00428540): the info struct's scene
// name (+0x18) is transient, so copy it while the engine is opening the scene. The startup
// mission-info pass validates several scenes and does not necessarily include the running
// mission, so the auto scan below also tries every base mission letter.
static char g_sceneNames[32][64];
static int g_sceneCount;

void NoteScene(const char* name) {
    if (!name || !name[0]) return;
    char n[64];
    lstrcpynA(n, name, sizeof(n));
    char* dot = strchr(n, '.');
    if (dot) *dot = 0;   // scene names have no extension here, but be tolerant
    for (char* q = n; *q; q++) if (*q >= 'A' && *q <= 'Z') *q += 'a' - 'A';
    for (int i = 0; i < g_sceneCount; i++) if (!strcmp(g_sceneNames[i], n)) return;
    if (g_sceneCount >= 32) return;
    lstrcpynA(g_sceneNames[g_sceneCount++], n, sizeof(g_sceneNames[0]));
    LogV(1, "cells: mission loader opened scene '%s'", n);
}

// Auto identification. Primary: the loaded mission's own asset names ("missionw\decals\...")
// are numerous in memory and unique to the running mission, so vote over all readable
// non-image regions for "mission<letter>\". Fallback: per-frame candidate scan matching scene
// entity origins against live entity positions (weak: the runtime entity list is a small,
// dynamic subset). One open per member either way - the file manager does not survive rapid
// reopens of the same member.
static bool g_auto;
static bool g_autoOverlay = true;
static int g_autoIdx, g_autoCount;
static char g_autoCand[64][64];
static char g_voteName[16];

static bool VoteMissionFromMemory(int* bestCount) {
    *bestCount = 0;
    int votes[26] = {};
    size_t scanned = 0;
    DWORD t0 = GetTickCount();
    MEMORY_BASIC_INFORMATION mbi;
    uint8_t* addr = nullptr;
    while (VirtualQuery(addr, &mbi, sizeof(mbi))) {
        uint8_t* b = (uint8_t*)mbi.BaseAddress;
        size_t sz = mbi.RegionSize;
        const DWORD prot = mbi.Protect;
        bool readable = mbi.State == MEM_COMMIT && !(prot & (PAGE_NOACCESS | PAGE_GUARD)) &&
                        (prot & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY));
        if (readable && mbi.Type != MEM_IMAGE && sz >= 0x10000) {
            scanned += sz;
            for (size_t i = 0; i + 9 <= sz; ) {
                const uint8_t* p = (const uint8_t*)memchr(b + i, 'm', sz - i - 8);
                const uint8_t* q = (const uint8_t*)memchr(b + i, 'M', sz - i - 8);
                if (!p || (q && q < p)) p = q;
                if (!p) break;
                i = (size_t)(p - b);
                if (!_strnicmp((const char*)p, "mission", 7)) {
                    int ch = p[7];
                    if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
                    if (ch >= 'a' && ch <= 'y') {
                        // texture path (missione\...), excluding the "Missions\" folder, or
                        // archive name (MissionE.zip)
                        if (p[8] == '\\' && !(ch == 's' && !_strnicmp((const char*)p + 8, "\\mission", 8)))
                            votes[ch - 'a']++;
                        else if (p[8] == '.' && !_strnicmp((const char*)p + 9, "zip", 3))
                            votes[ch - 'a']++;
                    }
                    // zip member path: mission/missione.scn
                    if (p[7] == '/' && !_strnicmp((const char*)p + 8, "mission", 7)) {
                        int mc = p[15];
                        if (mc >= 'A' && mc <= 'Z') mc += 'a' - 'A';
                        if (mc >= 'a' && mc <= 'y') votes[mc - 'a']++;
                    }
                }
                i++;
            }
        }
        addr = b + sz;
    }
    int best = -1, bestN = 0, second = 0;
    for (int i = 0; i < 26; i++) {
        if (votes[i] > bestN) { second = bestN; bestN = votes[i]; best = i; }
        else if (votes[i] > second) second = votes[i];
    }
    char tbl[160];
    int o = 0;
    tbl[0] = 0;
    for (int i = 0; i < 26 && o < 140; i++) if (votes[i]) o += _snprintf(tbl + o, sizeof(tbl) - o, "%c=%d ", 'a' + i, votes[i]);
    Log("cells: mission-name votes (%u MB in %u ms): %s", (unsigned)(scanned >> 20), (unsigned)(GetTickCount() - t0), tbl);
    *bestCount = bestN;
    if (best < 0 || bestN < 5 || bestN < second * 2) return false;
    _snprintf(g_voteName, sizeof(g_voteName), "mission%c", 'a' + best);
    return true;
}

static void RequestAutoImpl(bool enableOverlay) {
    if (g_auto) return;
    if (!InMissionSession() || !HudSeenRecently()) {
        if (enableOverlay) Log("cells: not in an active mission - run qol_cells inside a mission");
        return;
    }
    g_autoOverlay = enableOverlay;
    int voteBest = 0;
    if (VoteMissionFromMemory(&voteBest)) {
        char member[MAX_PATH];
        _snprintf(member, sizeof(member), "%s.scn", g_voteName);
        Log("cells: memory strings point at %s - loading it", g_voteName);
        if (LoadFromManager(member)) { Log("cells: %s parsed (%d lights)", g_voteName, LightCount()); if (enableOverlay) OverlaySet(true); return; }
    }
    if (voteBest == 0) {
        if (enableOverlay) Log("cells: no mission asset names in memory - nothing to scan (run qol_cells inside a mission)");
        return;
    }
    g_autoIdx = 0; g_autoCount = 0;
    auto add = [&](const char* n) {
        for (int i = 0; i < g_autoCount; i++) if (!strcmp(g_autoCand[i], n)) return;
        if (g_autoCount < 64) lstrcpynA(g_autoCand[g_autoCount++], n, sizeof(g_autoCand[0]));
    };
    for (int i = 0; i < g_sceneCount; i++) add(g_sceneNames[i]);
    for (char ch = 'a'; ch <= 'y'; ch++) { char n[16]; _snprintf(n, sizeof(n), "mission%c", ch); add(n); }
    g_auto = g_autoCount > 0;
    Log("cells: scanning %d candidate scenes for the running mission", g_autoCount);
}
void RequestAuto() { RequestAutoImpl(true); }
void RequestAutoSilent() { RequestAutoImpl(false); }

static void AutoStep() {
    if (!g_auto) return;
    void* ses = CurrentSession();
    if (g_session && ses && ses != g_session) { g_auto = false; Log("cells: mission changed - scan stopped"); return; }
    if (g_autoIdx >= g_autoCount) { g_auto = false; ClearAll(); Log("cells: no candidate scene matched the running mission"); return; }
    const char* nm = g_autoCand[g_autoIdx++];
    char member[MAX_PATH];
    _snprintf(member, sizeof(member), "%s.scn", nm);
    if (!LoadFromManager(member)) return;
    const Vec<tags::EntityView>* es = tags::Entities(0, nullptr);
    int originMatches = 0;
    if (es && g_origins.size()) {
        for (auto& e : *es)
            for (int k = 0; k < g_origins.size(); k += 3) {
                float dx = e.pos[0] - g_origins[k], dy = e.pos[1] - g_origins[k + 1], dz = e.pos[2] - g_origins[k + 2];
                if (dx * dx + dy * dy + dz * dz <= 4.f) { originMatches++; break; }
            }
    }
    int doorMatches = 0;
    const Vec<tags::DoorPoint>* ds = tags::Doors();
    if (ds) for (auto& d : *ds)
        for (auto& p : g_portals) {
            if (!(p.bb[3] > p.bb[0] && p.bb[4] > p.bb[1] && p.bb[5] > p.bb[2])) continue;
            if (d.x >= p.bb[0] - 40 && d.x <= p.bb[3] + 40 && d.z >= p.bb[2] - 40 && d.z <= p.bb[5] + 40) { doorMatches++; break; }
        }
    Log("cells: candidate %s: %d entity origins, %d doors matched", nm, originMatches, doorMatches);
    if (originMatches >= 3) {
        g_auto = false;
        if (g_autoOverlay) OverlaySet(true);
        Log("cells: using scene %s (%d entity origins, %d doors, %d lights)", nm, originMatches, doorMatches, LightCount());
    }
}

// ---- live overlay -------------------------------------------------------------------------
// Renders the loaded portal boxes as 3D wireframe into a virtual-resolution ARGB buffer and
// stretches it over the output. Uses the same camera matrix/projection as nametags.
static bool g_overlay;
static bool g_allPortals;   // show every portal instead of only the current cell's neighbourhood
static Vec<uint32_t> g_px;

void OverlaySet(bool on) { g_overlay = on; }
bool OverlayOn() { return g_overlay; }
void OverlaySetAll(bool on) { g_allPortals = on; }
bool OverlayAll() { return g_allPortals; }

// Distinct colour per cell so neighbouring cells are told apart at a glance.
static uint32_t CellColor(int cell) {
    static const uint32_t pal[8] = {0xff00ff00, 0xffff8000, 0xff00ffff, 0xffff00ff,
                                   0xffffff00, 0xff8f8fff, 0xff40c0ff, 0xffff4040};
    return pal[((cell % 8) + 8) % 8];
}

static void Line(int vw, int vh, int x0, int y0, int x1, int y1, uint32_t c) {
    int dx = x1 - x0, dy = y1 - y0;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    int err = adx - ady;
    for (int guard = 0; guard < 20000; guard++) {
        if (x0 >= 0 && x0 < vw && y0 >= 0 && y0 < vh) {
            g_px[y0 * vw + x0] = c;
            if (x0 + 1 < vw) g_px[y0 * vw + x0 + 1] = c;
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -ady) { err -= ady; x0 += sx; }
        if (e2 < adx) { err += adx; y0 += sy; }
    }
}

// Liang-Barsky clip of a segment to [0,w-1]x[0,h-1]; false = fully outside.
static bool Clip2D(int* x0, int* y0, int* x1, int* y1, int w, int h) {
    float t0 = 0.f, t1 = 1.f;
    float dx = (float)(*x1 - *x0), dy = (float)(*y1 - *y0);
    float p[4] = {-dx, dx, -dy, dy};
    float q[4] = {(float)*x0, (float)(w - 1 - *x0), (float)*y0, (float)(h - 1 - *y0)};
    for (int i = 0; i < 4; i++) {
        if (p[i] == 0.f) { if (q[i] < 0.f) return false; continue; }
        float r = q[i] / p[i];
        if (p[i] < 0.f) { if (r > t1) return false; if (r > t0) t0 = r; }
        else { if (r < t0) return false; if (r < t1) t1 = r; }
    }
    int nx0 = (int)(*x0 + t0 * dx), ny0 = (int)(*y0 + t0 * dy);
    int nx1 = (int)(*x0 + t1 * dx), ny1 = (int)(*y0 + t1 * dy);
    *x0 = nx0; *y0 = ny0; *x1 = nx1; *y1 = ny1;
    return true;
}

// Project one axis-aligned box and rasterize its 12 edges; returns the edges drawn.
static int DrawBox(const float* mn, const float* mx, const float* M, float kx, float cx, float ky, float cy,
                   int hw, int hh, uint32_t col) {
    const float kNear = 8.f;
    float cs[8][3];
    bool front[8];
    for (int k = 0; k < 8; k++) {
        float x = (k & 1) ? mx[0] : mn[0], y = (k & 2) ? mx[1] : mn[1], z = (k & 4) ? mx[2] : mn[2];
        cs[k][0] = M[0] * x + M[3] * y + M[6] * z + M[9];
        cs[k][1] = M[1] * x + M[4] * y + M[7] * z + M[10];
        cs[k][2] = M[2] * x + M[5] * y + M[8] * z + M[11];
        front[k] = cs[k][2] > kNear;
    }
    int drawn = 0;
    for (int a = 0; a < 8; a++)
        for (int bit = 0; bit < 3; bit++) {
            int b = a ^ (1 << bit);
            if (b < a) continue;
            if (!front[a] && !front[b]) continue;
            float A[3] = {cs[a][0], cs[a][1], cs[a][2]}, B[3] = {cs[b][0], cs[b][1], cs[b][2]};
            if (!front[a]) {
                float t = (kNear - A[2]) / (B[2] - A[2]);
                for (int j = 0; j < 3; j++) A[j] += t * (B[j] - A[j]);
                A[2] = kNear;
            } else if (!front[b]) {
                float t = (kNear - B[2]) / (A[2] - B[2]);
                for (int j = 0; j < 3; j++) B[j] += t * (A[j] - B[j]);
                B[2] = kNear;
            }
            int x0 = (int)(A[0] * kx / A[2] + cx) >> 1, y0 = (int)(cy - A[1] * ky / A[2]) >> 1;
            int x1 = (int)(B[0] * kx / B[2] + cx) >> 1, y1 = (int)(cy - B[1] * ky / B[2]) >> 1;
            if (!Clip2D(&x0, &y0, &x1, &y1, hw, hh)) continue;
            Line(hw, hh, x0, y0, x1, y1, col);
            drawn++;
        }
    return drawn;
}

// Camera world position: -A^-1 * t where A is the view matrix's 3x3 (rows M0,M3,M6 /
// M1,M4,M7 / M2,M5,M8) and t = M9..11 - A is NOT a pure rotation (rows are scaled camera
// axes), so invert it properly.
static bool CameraWorldPos(const float* M, float* cam) {
    const float a00 = M[0], a01 = M[3], a02 = M[6];
    const float a10 = M[1], a11 = M[4], a12 = M[7];
    const float a20 = M[2], a21 = M[5], a22 = M[8];
    const float det = a00 * (a11 * a22 - a12 * a21) - a01 * (a10 * a22 - a12 * a20) + a02 * (a10 * a21 - a11 * a20);
    if (det > -1e-12f && det < 1e-12f) return false;
    const float inv = 1.0f / det;
    const float i00 = (a11 * a22 - a12 * a21) * inv, i01 = (a02 * a21 - a01 * a22) * inv, i02 = (a01 * a12 - a02 * a11) * inv;
    const float i10 = (a12 * a20 - a10 * a22) * inv, i11 = (a00 * a22 - a02 * a20) * inv, i12 = (a02 * a10 - a00 * a12) * inv;
    const float i20 = (a10 * a21 - a11 * a20) * inv, i21 = (a01 * a20 - a00 * a21) * inv, i22 = (a00 * a11 - a01 * a10) * inv;
    const float t0 = M[9], t1 = M[10], t2 = M[11];
    cam[0] = -(i00 * t0 + i01 * t1 + i02 * t2);
    cam[1] = -(i10 * t0 + i11 * t1 + i12 * t2);
    cam[2] = -(i20 * t0 + i21 * t1 + i22 * t2);
    return true;
}

// Which cell contains the camera: walk each solid's BSP from its root - front of a plane
// goes to node1, back to node2, and a leaf (plane == -1) names its cell (+0xc).
static int CurrentCell(const float* cam) {
    for (int s = 0; s < g_maxSolid; s++) {
        if (g_cellCount[s] <= 0 || g_nodeCount[s] <= 0) continue;
        int ni = 0;
        for (int guard = 0; guard < 100000; guard++) {
            if (ni < 0 || ni >= g_nodeCount[s]) break;
            const BspNode& nd = g_nodes[g_nodeBase[s] + ni];
            if (nd.plane == -1) {
                int cell = g_cellBase[s] + nd.cell;
                if (nd.cell >= 0 && nd.cell < g_cellCount[s] && cell < g_cells.size()) return cell;
                break;
            }
            const BspPlane& pl = g_planes[g_planeBase[s] + nd.plane];
            float prod = cam[0] * pl.a + cam[1] * pl.b + cam[2] * pl.c + pl.d;
            ni = prod >= 0 ? nd.node1 : nd.node2;
        }
    }
    return -1;
}

// Fallback when the BSP walk lands outside/solid: cell root bounding boxes decide - the
// smallest box containing the point, else the nearest box. (Leaf boxes bound surface
// clusters, not room volume, which is why they were a poor fallback.)
static int CellByBounds(const float* cam, bool* inside) {
    int best = -1, nearIdx = -1;
    float bestVol = 1e30f, bestD = 1e30f;
    for (int i = 0; i < g_cells.size(); i++) {
        const CellInfo& c = g_cells[i];
        if (!(c.bb[3] > c.bb[0] && c.bb[4] > c.bb[1] && c.bb[5] > c.bb[2])) continue;
        bool in = cam[0] >= c.bb[0] && cam[0] <= c.bb[3] && cam[1] >= c.bb[1] && cam[1] <= c.bb[4] &&
                  cam[2] >= c.bb[2] && cam[2] <= c.bb[5];
        float vol = (c.bb[3] - c.bb[0]) * (c.bb[4] - c.bb[1]) * (c.bb[5] - c.bb[2]);
        if (in && vol < bestVol) { bestVol = vol; best = i; }
        float d2 = 0;
        for (int j = 0; j < 3; j++) {
            float v = cam[j], lo = c.bb[j], hi = c.bb[j + 3];
            float dd = v < lo ? lo - v : v > hi ? v - hi : 0.f;
            d2 += dd * dd;
        }
        if (d2 < bestD) { bestD = d2; nearIdx = i; }
    }
    *inside = best >= 0;
    return best >= 0 ? best : nearIdx;
}

int CellAt(const float p[3]) {
    if (!g_loaded || !p) return -1;
    void* ses = CurrentSession();
    if (g_session && ses && ses != g_session) return -1;
    float np[3] = {p[0], p[1] + 1.0f, p[2]};
    int c = CurrentCell(np);
    if (c < 0) {
        bool inside = false;
        c = CellByBounds(np, &inside);
        if (!inside) return -1;
    }
    return c;
}

bool IsSolid(int cell) {
    const CellInfo* ci = GetCell(cell);
    return !ci || ci->solid != 0;
}

bool InCellBounds(int cell, const float p[3]) {
    const CellInfo* ci = GetCell(cell);
    if (!ci || !p) return false;
    if (!(ci->bb[3] > ci->bb[0] && ci->bb[4] > ci->bb[1] && ci->bb[5] > ci->bb[2])) return false;
    return p[0] >= ci->bb[0] && p[0] <= ci->bb[3] &&
           p[1] >= ci->bb[1] && p[1] <= ci->bb[4] &&
           p[2] >= ci->bb[2] && p[2] <= ci->bb[5];
}

bool PortalAdjacent(int a, int b) {
    if (a < 0 || b < 0) return false;
    if (a == b) return true;
    for (int i = 0; i < g_portals.size(); i++) {
        const PortalInfo& pt = g_portals[i];
        if ((pt.cell == a && pt.nextCell == b) || (pt.cell == b && pt.nextCell == a)) return true;
    }
    return false;
}

void Frame() {
    AutoStep();   // background scene identification (one candidate per frame)
    if (!g_overlay || !g_loaded || !g_portals.size()) return;
    void* ses = CurrentSession();
    if (!ses) return;   // menus / mission end: never draw the world overlay
    if (g_session && ses != g_session) {
        Log("cells: mission changed - overlay off");
        g_overlay = false;
        ClearAll();
        return;
    }
    if (!HudSeenRecently()) return;   // pause/debrief screens stop the HUD; keep data, skip drawing
    {   // any prompt on the stack (pause menu, debrief, our own native screens) draws above us
        uint8_t* eng = QolEngine();
        uint8_t* mgr = eng && Readable(eng, 0x740) ? *(uint8_t**)(eng + 0x73c) : nullptr;
        if (mgr && Readable(mgr, 0x3c) && *(int*)(mgr + 0x38) > 0) return;
    }
    uint8_t* r = QolRenderer();
    if (!r || !Readable(r, 0x80)) return;
    uint8_t* mm = *(uint8_t**)(r + 0x7c);
    if (!mm || !Readable(mm, 0x5c)) return;
    const float* M = (const float*)(mm + 0x2c);
    float kx = *(float*)(r + 0x4c), cx = *(float*)(r + 0x44);
    float ky = *(float*)(r + 0x50), cy = *(float*)(r + 0x48);
    int vw = 800, vh = 600, ow = 800, oh = 600;
    if (g_qolApi) g_qolApi->getVirtualMode(&vw, &vh);
    if (g_qolApi) g_qolApi->getOutputSize(&ow, &oh);
    if (vw < 16 || vh < 16 || ow < 16 || oh < 16) return;
    int hw = vw / 2, hh = vh / 2;   // half-res raster: it is stretched to the output anyway
    if (hw < 8 || hh < 8) return;
    // Current cell: named every frame (the overlay buffer is only redrawn when the view
    // changes, but this text is a separate overlay quad).
    float cam[3];
    int curCell = -1;
    bool nearest = false;
    if (CameraWorldPos(M, cam)) {
        cam[1] += 1.0f;   // nudge up: a camera exactly on a floor plane can otherwise resolve to the cell below
        curCell = CurrentCell(cam);
        if (curCell < 0) {   // BSP landed outside/solid: fall back to the cell bounds
            bool inside = false;
            curCell = CellByBounds(cam, &inside);
            nearest = curCell >= 0 && !inside;
        }
    }
    {
        const CellInfo* c = curCell >= 0 ? GetCell(curCell) : nullptr;
        char nm[96];
        if (c) _snprintf(nm, sizeof(nm), "cell %d: %s%s", curCell, c->name[0] ? c->name : "?", nearest ? " (nearest)" : "");
        else _snprintf(nm, sizeof(nm), "cell ?  cam %.0f %.0f %.0f", cam[0], cam[1], cam[2]);
        int x, y;
        VirtToOut(vw / 2.0, 14, &x, &y);
        int fh = oh / 50;
        if (fh < 12) fh = 12;
        OverlayText(nm, 0x00ffff, fh, x, y, 1);
        static int lastNamed = -2;
        if (curCell != lastNamed) {
            lastNamed = curCell;
            LogV(1, "cells: current cell %d%s at %.0f %.0f %.0f", curCell, nearest ? " (nearest)" : "", cam[0], cam[1], cam[2]);
        }
    }
    // The overlay quad is re-added every frame, but the rasterization + upload only when the
    // view changed (camera, projection or size) - a still camera costs one draw, no upload.
    static float lastM[12];
    static float lastP[4];
    static int lastVW, lastVH, lastOW, lastOH, lastRasterDrawn;
    static bool haveFrame;
    bool same = haveFrame && vw == lastVW && vh == lastVH && ow == lastOW && oh == lastOH &&
                kx == lastP[0] && cx == lastP[1] && ky == lastP[2] && cy == lastP[3] &&
                !memcmp(M, lastM, sizeof(lastM));
    if (same) { if (lastRasterDrawn) OverlayImageTo(g_px.p, hw, hh, 0, 0, ow, oh, false); return; }
    memcpy(lastM, M, sizeof(lastM));
    lastP[0] = kx; lastP[1] = cx; lastP[2] = ky; lastP[3] = cy;
    lastVW = vw; lastVH = vh; lastOW = ow; lastOH = oh; haveFrame = true;
    g_px.resize(hw * hh);
    if (!g_px.p) return;
    memset(g_px.p, 0, sizeof(uint32_t) * hw * hh);
    int drawn = 0;
    for (int i = 0; i < g_portals.size(); i++) {
        const PortalInfo& p = g_portals[i];
        if (!(p.bb[3] > p.bb[0] && p.bb[4] > p.bb[1] && p.bb[5] > p.bb[2])) continue;   // sky portal: empty box
        float mn[3] = {p.bb[0], p.bb[1], p.bb[2]}, mx[3] = {p.bb[3], p.bb[4], p.bb[5]};
        // Only the current cell's own portals and the ones leading into it are drawn by
        // default; `qol_cells all` shows the whole map.
        bool related = curCell < 0 || p.cell == curCell || p.nextCell == curCell;
        if (!g_allPortals && !related) continue;
        drawn += DrawBox(mn, mx, M, kx, cx, ky, cy, hw, hh, CellColor(p.cell));
    }
    // The current cell's own leaf boxes (cyan), capped so a huge cell stays readable.
    if (curCell >= 0) {
        int shown = 0;
        for (int i = 0; i < g_leaves.size() && shown < 200; i++) {
            const LeafBox& lb = g_leaves[i];
            if (lb.cell != curCell) continue;
            shown++;
            drawn += DrawBox(&lb.bb[0], &lb.bb[3], M, kx, cx, ky, cy, hw, hh, 0xff00ffff);
        }
    }
    lastRasterDrawn = drawn;
    static int lastDrawn = -1;
    if (drawn != lastDrawn) { lastDrawn = drawn; LogV(2, "cells: overlay drawing %d portal edges", drawn); }
    if (drawn) OverlayImageTo(g_px.p, hw, hh, 0, 0, ow, oh, true);
}

int LightCount() { return (int)(g_lightPos.size() / 3); }
bool GetLight(int i, float* pos3, float* col3) {
    if (i < 0 || (size_t)(i * 3 + 2) >= g_lightPos.size()) return false;
    if (pos3) memcpy(pos3, &g_lightPos[(size_t)i * 3], 3 * sizeof(float));
    if (col3 && (size_t)(i * 3 + 2) < g_lightCol.size()) memcpy(col3, &g_lightCol[(size_t)i * 3], 3 * sizeof(float));
    return true;
}

} // namespace cells
