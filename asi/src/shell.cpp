// The game's menu screens: finding what can be clicked (so a controller can jump from option to
// option). Two kinds of buttons exist: the ones built into the old screens (main menu, map, gear),
// and the controls of prompt pages. Every one of them is in the game's list of live objects.
// Ported from upstream main's renderer shell.cpp scanning half, adapted to the ASI/renderer-API
// split (be:: calls go through g_qolApi). The redrawn-main-menu art half is a later stage.
#include "shell.h"
#include "qol.h"
#include "pad.h"
#include "symbols.h"
#include <math.h>
#include <stdio.h>

namespace shell {

static uint32_t U(const void* p, int off) { return *(const uint32_t*)((const uint8_t*)p + off); }
static const char* Str(const void* o, int off) {                 // a string pointer inside an object, or ""
    const char* s = (const char*)U(o, off);
    return s && Readable(s, 16) ? s : "";
}
static void VirtMode(int& w, int& h) {
    w = 800; h = 600;
    if (g_qolApi) g_qolApi->getVirtualMode(&w, &h);
    if (!w) w = 800;
    if (!h) h = 600;
}

// ---- main menu buttons -----------------------------------------------------------------------
// Known by where the game puts them. No two may share a place. (nx/ny/nw/nh are the redrawn
// main menu's positions, used by the later art stage; identification here is by x/y.)
struct MenuItem { int x, y; const char* label; int parent, nx, ny; int w, h; };
static const int kBarY = 512, kSubY = 474, kItemW = 150;
static const MenuItem kItems[] = {
    {278, 182, "MISSION", -1, 25, kBarY, kItemW, 34}, {256, 218, "CAREER", -1, 175, kBarY, kItemW, 34},
    {179, 253, "MULTIPLAYER", -1, 325, kBarY, kItemW, 34}, {73, 71, "OPTIONS", -1, 475, kBarY, kItemW, 34},
    {179, 289, "OVER & OUT", -1, 625, kBarY, kItemW, 34},
    {456, 146, "STANDARD", 0, 25, kSubY, kItemW, 29}, {455, 177, "CUSTOM", 0, 175, kSubY, kItemW, 29},
    {450, 208, "NEW", 1, 176, kSubY, kItemW, 29}, {441, 239, "RESTORE", 1, 326, kSubY, kItemW, 29},
    {428, 271, "LAN", 2, 324, kSubY, kItemW, 29}, {409, 302, "INTERNET", 2, 475, kSubY, kItemW, 29}, {385, 333, "SWAT3.COM", 2, 625, kSubY, kItemW, 29},
};
static const int kItemCount = sizeof(kItems) / sizeof(kItems[0]);
static bool g_itemUp[kItemCount];              // on screen now
static bool g_main;                            // the main menu is showing

static int g_curX = -1, g_curY = -1;

// ---- what can be clicked now -----------------------------------------------------------------
static Vec<Target> g_targets;
static DWORD g_scanTick;
static int g_prompts;
static Target g_openList;                      // head of the opened drop-down list (obj set)
static void* g_missionPage;                    // top page, when it is one of the pages shown in a mission

static bool Sane(const RECT& r) {
    int vw, vh; VirtMode(vw, vh);
    return r.left >= -2 && r.top >= -2 && r.right <= vw + 2 && r.bottom <= vh + 2 && r.right - r.left > 4 && r.bottom - r.top > 4;
}
static void Add(const RECT& r, void* obj, bool prompt, bool arrow) {
    if (!Sane(r)) return;
    for (auto& t : g_targets) if (!memcmp(&t.r, &r, sizeof(r))) return;
    Target t = {}; t.r = r; t.obj = obj; t.prompt = prompt; t.arrow = arrow;
    t.cx = (r.left + r.right) / 2; t.cy = (r.top + r.bottom) / 2; t.show = r;
    g_targets.push(t);
}
static bool HasCommand(void* o, const char* start) {              // does this control run a command that starts like this?
    if (!Readable(o, 0xec)) return false;
    size_t n = strlen(start);
    for (int off = 0x40; off < 0xec; off += 4) { const char* s = Str(o, off); if (*s && !strncmp(s, start, n)) return true; }
    return false;
}

static void ScanPrompt(uint8_t* p) {
    int n = (int)U(p, 0x38); void** c = (void**)U(p, 0x34);
    if (n <= 0 || n > 400 || !Readable(c, n * 4)) return;
    Vec<RECT> texts;
    // an opened drop-down list (+0x100 it is one, not a list that always shows; +0x110 open): only its lines count
    const char* list = nullptr;
    for (int i = 0; i < n; i++) if (Readable(c[i], 0x114) && U(c[i], 0) == SWAT_VT_PULLDOWN_WIDGET && U(c[i], 0x24) && U(c[i], 0x100) == 1 && U(c[i], 0x110) == 1) {
        list = Str(c[i], 0x8c);
        RECT r = *(RECT*)((uint8_t*)c[i] + 0x60);
        g_openList = {}; g_openList.r = g_openList.show = r; g_openList.cx = (r.left + r.right) / 2; g_openList.cy = (r.top + r.bottom) / 2; g_openList.obj = c[i];
    }
    for (int i = 0; i < n; i++) {
        uint8_t* o = (uint8_t*)c[i];
        if (!Readable(o, 0xec) || !U(o, 0x24)) continue;
        uint32_t vt = U(o, 0); RECT r = *(RECT*)(o + 0x60);
        if (vt == SWAT_VT_MENU_BUTTON) {                                    // the menu in a mission, "Are you sure?"
            const int* q = (const int*)(o + 0x28);
            if (o[0x9c]) { r = {q[0], q[1], q[0] + q[2], q[1] + q[3]}; Add(r, o, true, false); g_missionPage = p; }
            continue;
        }
        if (vt == SWAT_VT_TEXT_WIDGET) { texts.push(r); continue; }
        if (vt == SWAT_VT_SPRITE_WIDGET || vt == SWAT_VT_PULLDOWN_WIDGET || vt < 0x650000 || vt > 0x680000) continue;
        if (list && (vt != SWAT_VT_DROP_ITEM || strncmp(Str(o, 0x8c), list, strlen(list)))) continue;
        Add(r, o, true, (vt == SWAT_VT_PROMPT_BUTTON || vt == SWAT_VT_SEMAPHORE) && r.right - r.left <= 24 && r.bottom - r.top <= 24);
    }
    // a pair of small arrows next to each other is one option: left / right change it
    for (int i = 0; i < (int)g_targets.size(); i++) {
        Target& a = g_targets[i];
        if (!a.arrow || a.pair) continue;
        for (int j = 0; j < (int)g_targets.size(); j++) {
            Target& b = g_targets[j];
            if (j == i || !b.arrow || b.pair || abs(a.r.top - b.r.top) > 2) continue;
            int gap = b.r.left - a.r.right;
            if (gap < -3 || gap > 12) continue;
            a.pair = 1; b.pair = 2;                                // a = left arrow (kept), b = right arrow
            a.lx = a.cx; a.rx = b.cx;
            UnionRect(&a.show, &a.r, &b.r);
            for (auto& t : texts) if (t.top < a.show.bottom - 4 && t.bottom > a.show.top + 4 && t.left < a.show.left && t.right <= a.show.left + 4 && a.show.left - t.left < 560) a.show.left = t.left - 6;
            a.cx = a.rx;
            break;
        }
    }
    int k = 0;
    for (int i = 0; i < (int)g_targets.size(); i++) if (g_targets[i].pair != 2) g_targets[k++] = g_targets[i];
    g_targets.n = k;
}

static void Scan() {
    g_targets.n = 0; g_main = false; g_prompts = 0; g_missionPage = nullptr; g_openList.obj = nullptr;
    for (auto& u : g_itemUp) u = false;
    uint8_t* e = QolEngine();
    if (!e || !Readable(e + 0x73c, 4)) return;
    uint8_t* mgr = (uint8_t*)U(e, 0x73c);
    uint8_t* top = nullptr;
    if (Readable(mgr, 0x40)) {
        int n = (int)U(mgr, 0x38); void** p = (void**)U(mgr, 0x34);
        if (n > 0 && n < 64 && Readable(p, n * 4) && Readable(p[n - 1], 0x70)) { top = (uint8_t*)p[n - 1]; g_prompts = n; }
    }
    uint8_t* reg = Readable((void*)SWAT_G_UI_REGISTRY, 4) ? *(uint8_t**)SWAT_G_UI_REGISTRY : nullptr;
    if (top) ScanPrompt(top);
    if (ctx::InGame() || !Readable(reg, 12)) return;
    int n = (int)U(reg, 8); void** a = (void**)U(reg, 4);
    if (n <= 0 || n > 20000 || !Readable(a, n * 4)) return;
    for (int i = 0; i < n; i++) {
        uint8_t* o = (uint8_t*)a[i];
        if (!o || !Readable(o, 0xc0) || U(o, 0) != SWAT_VT_MENU_BUTTON) continue;
        int* q = (int*)(o + 0x28);                                 // x, y, w, h
        for (int m = 0; m < kItemCount; m++) {
            const MenuItem& it = kItems[m];
            bool orig = q[0] == it.x && q[1] == it.y && (q[2] > 160);
            if (!orig) continue;
            if (U(o, 0x24)) { g_itemUp[m] = true; if (m == 0) g_main = true; }
            break;
        }
        if (top || !U(o, 0x24) || !o[0x9c]) continue;
        if (!*Str(o, 0xa0)) continue;                              // no click sound: areas of the map, pictures
        RECT r = {q[0], q[1], q[0] + q[2], q[1] + q[3]};
        Add(r, o, false, false);
    }
    // the map: districts light up too, but the missions are the dots on them
    if (!top) {
        RECT dots = {}; int n2 = 0;
        auto dot = [](const Target& t) { return t.r.right - t.r.left <= 12 && t.r.bottom - t.r.top <= 12; };
        for (auto& t : g_targets) if (dot(t)) { UnionRect(&dots, &dots, &t.r); n2++; }
        for (auto& t : g_targets) { POINT c = {t.cx, t.cy}; t.drop = n2 >= 5 && !dot(t) && PtInRect(&dots, c); }
        int k = 0;
        for (int i = 0; i < (int)g_targets.size(); i++) if (!g_targets[i].drop) g_targets[k++] = g_targets[i];
        g_targets.n = k;
    }
    if (!g_main) for (auto& u : g_itemUp) u = false;
}
const Vec<Target>& Targets() {
    DWORD t = GetTickCount();
    if (t - g_scanTick >= 15) { g_scanTick = t; Scan(); }
    return g_targets;
}
bool PromptOpen() { Targets(); return g_prompts > 0; }

const Target* At(int x, int y) {                                   // the smallest one here
    const Target* best = nullptr; int area = 0;
    POINT p = {x, y};
    for (auto& t : Targets()) {
        RECT r = t.r; if (t.pair) { r = t.show; }
        if (!PtInRect(&r, p)) continue;
        int s = (r.right - r.left) * (r.bottom - r.top);
        if (!best || s < area) { best = &t; area = s; }
    }
    return best;
}
const Target* Nearest(int x, int y) {
    const Target* best = nullptr; double d0 = 0;
    for (auto& t : Targets()) { double dx = t.cx - x, dy = t.cy - y, d = dx * dx + dy * dy; if (!best || d < d0) { best = &t; d0 = d; } }
    return best;
}
const Target* Next(const Target& from, int dx, int dy) {
    const Target* best = nullptr; double s0 = 0;
    const RECT& f = from.show;
    for (auto& t : Targets()) {
        if (t.obj == from.obj) continue;
        const RECT& r = t.show;
        double ahead, side;                                        // gap in the direction, and how far off the line
        int fx = (f.left + f.right) / 2, fy = (f.top + f.bottom) / 2, tx = (r.left + r.right) / 2, ty = (r.top + r.bottom) / 2;
        if (dx) {
            if ((tx - fx) * dx <= 3) continue;
            ahead = dx > 0 ? r.left - f.right : f.left - r.right;
            side = r.top > f.bottom ? r.top - f.bottom : f.top > r.bottom ? f.top - r.bottom : 0;
            if (side == 0) side = abs(ty - fy) * 0.15; else side += 12;
        } else {
            if ((ty - fy) * dy <= 3) continue;
            ahead = dy > 0 ? r.top - f.bottom : f.top - r.bottom;
            side = r.left > f.right ? r.left - f.right : f.left > r.right ? f.left - r.right : 0;
            if (side == 0) side = abs(r.left - f.left) * 0.1; else side += 12;
        }
        if (ahead < -8 && side >= 12) continue;                    // on another line, not beside / above it
        if (ahead < -8) ahead = (dx ? abs(tx - fx) : abs(ty - fy)) + 20.0;          // overlapping
        double s = (ahead < 0 ? 0 : ahead) + side * 2.5;
        if (!best || s < s0) { best = &t; s0 = s; }
    }
    return best;
}
int ButtonCommand(const char* start) {
    const Target* t = At(g_curX, g_curY);
    if (!t || !t->prompt || !Readable(t->obj, 0xec)) return -1;
    size_t n = strlen(start);
    for (int off = 0x40; off < 0xec; off += 4) { const char* s = Str(t->obj, off); if (*s && !strncmp(s, start, n)) return atoi(s + n); }
    return -1;
}
void ShowOnlySprite(const char* prefix, const char* name) {
    uint8_t* e = QolEngine(); uint8_t* mgr = e ? (uint8_t*)U(e, 0x73c) : nullptr;
    if (!Readable(mgr, 0x40)) return;
    int n = (int)U(mgr, 0x38); void** p = (void**)U(mgr, 0x34);
    if (n <= 0 || n > 64 || !Readable(p, n * 4) || !Readable(p[n - 1], 0x70)) return;
    uint8_t* top = (uint8_t*)p[n - 1];
    int c = (int)U(top, 0x38); void** a = (void**)U(top, 0x34);
    if (c <= 0 || c > 400 || !Readable(a, c * 4)) return;
    size_t k = strlen(prefix);
    for (int i = 0; i < c; i++) {
        if (!Readable(a[i], 0x90) || U(a[i], 0) != SWAT_VT_SPRITE_WIDGET) continue;
        const char* s = Str(a[i], 0x8c);                           // the control's name
        if (!strncmp(s, prefix, k)) *(int*)((uint8_t*)a[i] + 0x24) = !strcmp(s, name);
    }
}
// What the B button clicks: the page's own cancel / return, or "Main" on the old screens
const Target* BackTarget() {
    Targets();
    if (g_openList.obj) return &g_openList;                        // close the list
    if (g_missionPage && g_targets.size() == 2) return &g_targets[1];               // No
    if (g_prompts) {
        for (auto& t : g_targets) if (t.prompt && HasCommand(t.obj, "swopt back")) return &t;
        for (auto& t : g_targets) if (t.prompt && Readable(t.obj, 0x90)) {          // by the control's name or its picture's
            char s[80]; _snprintf(s, sizeof(s), "%.38s %.38s", Str(t.obj, 0x8c), Str(t.obj, 0x84)); s[79] = 0; CharLowerA(s);
            if (strstr(s, "cancel") || strstr(s, "return") || strstr(s, "goodtogo")) return &t;
        }
        // never a "semaphore" button: those do something first (New Career: Select)
        for (auto& t : g_targets) if (t.prompt && U(t.obj, 0) == SWAT_VT_PROMPT_BUTTON && HasCommand(t.obj, "popprompts 1")) return &t;
        return nullptr;
    }
    if (g_main) {
        for (int m = 5; m < kItemCount; m++) if (g_itemUp[m])                       // close the open submenu
            for (auto& t : g_targets) { const MenuItem& p = kItems[kItems[m].parent]; if (t.r.left == p.nx && t.r.top == p.ny) return &t; if (t.r.left == p.x && t.r.top == p.y) return &t; }
        return nullptr;
    }
    for (auto& t : g_targets) if (!t.prompt && t.r.left == 532 && t.r.top == 476) return &t;
    return nullptr;
}
bool OnMainMenu() { Targets(); return g_main && !g_prompts; }
const Target* Submenu() {                                          // first entry of the open one
    if (!OnMainMenu()) return nullptr;
    for (int m = 5; m < kItemCount; m++) if (g_itemUp[m])
        for (auto& t : g_targets) if ((t.r.left == kItems[m].nx && t.r.top == kItems[m].ny) || (t.r.left == kItems[m].x && t.r.top == kItems[m].y)) return &t;
    return nullptr;
}
void* MissionPage() { Targets(); return g_missionPage; }
const Target* First(int x, int y) {
    if (MissionPage() && g_targets.size() > 1) return &g_targets[1];               // Resume; No
    if (!OnMainMenu()) return Nearest(x, y);
    return Nearest(kItems[0].x + 90, kItems[0].y);
}

void CursorPolled(int x, int y) { g_curX = x; g_curY = y; }

// ---- the frame around the chosen option ------------------------------------------------------
void DrawFocus() {
    if (!pad::HidePointer() || !g_qolApi) return;
    const Target* t = At(g_curX, g_curY);
    if (!t) return;
    static void *line, *glow;
    if (!line) {
        uint32_t c = 0xffffd628, g = 0x26261f06;                   // premultiplied
        line = g_qolApi->texCreate(1, 1, 0); if (line) g_qolApi->texUpload(line, &c, 4);
        glow = g_qolApi->texCreate(1, 1, 0); if (glow) g_qolApi->texUpload(glow, &g, 4);
    }
    if (!line || !glow) return;
    int x0, y0, x1, y1;
    VirtToOut(t->show.left - 2, t->show.top - 2, &x0, &y0); VirtToOut(t->show.right + 2, t->show.bottom + 2, &x1, &y1);
    double scale = 1, offX = 0, offY = 0; g_qolApi->getMapping(&scale, &offX, &offY);
    int k = (y1 - y0) > 0 ? (int)(scale * 1.3 + 0.5) : 1; if (k < 1) k = 1;
    g_qolApi->overlayAdd(glow, x0, y0, x1 - x0, y1 - y0);
    g_qolApi->overlayAdd(line, x0, y0, x1 - x0, k); g_qolApi->overlayAdd(line, x0, y1 - k, x1 - x0, k);
    g_qolApi->overlayAdd(line, x0, y0, k, y1 - y0); g_qolApi->overlayAdd(line, x1 - k, y0, k, y1 - y0);
}

}  // namespace shell
