// Opt-in function-entry tracer: INT3 + VEH + single-step re-arm.
//
// For each configured target the first byte is replaced by 0xCC. When the
// breakpoint fires, the VEH logs the hit (target, return address, tid, tick,
// registers, first stack args), restores the original byte, sets the trap
// flag and resumes. The single-step exception that follows re-arms 0xCC and
// clears the trap flag. No instruction-length decoding is needed, so any
// prologue works.
//
// Multi-thread note: between a hit and its re-arm another thread can enter
// the function untraced. That only loses hits, it never corrupts code.
//
// Configure in swat3d11.ini (or environment):
//   [Trace] Enabled=1 Addrs=402610,4059d0 MaxHits=100000
// Environment overrides at runtime: QOL_TRACE=1 QOL_TRACE_ADDRS=402610,4059d0
#include "common.h"
#include "symbols.h"
#include "trace.h"
#include "gameconsole.h"
#include "qol.h"
#include "trace_symbols.gen.h"
#include <stdio.h>

static const int kMaxTargets = 64;

struct TraceTarget {
    uintptr_t addr;
    unsigned char orig;
    unsigned char* page;   // page kept RWX while armed
    LONG hits;
};
static TraceTarget g_targets[kMaxTargets];
static int g_targetCount;
static CRITICAL_SECTION g_lock;
static HANDLE g_file = INVALID_HANDLE_VALUE;
static char g_filePath[MAX_PATH];
static LONG g_hits;
static LONG g_maxHits;
static LONG g_stop;
static DWORD g_tls;   // per-thread armed target index + 1
static int g_notify;  // [Trace] Notify: mirror hits into the game console
static int g_overlay; // [Trace] Overlay: on-screen hit list
static DWORD g_lastNotice[kMaxTargets];

// Hit notices queued from the exception handler (which must not call into
// game code) and drained by TracePumpNotices from the present callback.
struct HitNotice { uintptr_t target; uintptr_t from; LONG count; };
static HitNotice g_notices[64];
static volatile LONG g_noticeW, g_noticeR;

// On-screen list: one line per distinct target, count updated per hit.
struct HitLine { uintptr_t target; uintptr_t from; LONG count; DWORD tick; };
static HitLine g_lines[kMaxTargets];
static int g_lineCount;

// ---- hex formatting (no CRT formatting in exception context) --------------
static char* PutLit(char* p, const char* s) { while (*s) *p++ = *s++; return p; }
static char* PutHex(char* p, uintptr_t v, int digits) {
    static const char d[] = "0123456789ABCDEF";
    for (int i = digits - 1; i >= 0; i--) *p++ = d[(v >> (i * 4)) & 0xf];
    return p;
}
static char* PutReg(char* p, const char* tag, uintptr_t v) {
    p = PutLit(p, tag); *p++ = ' '; return PutHex(p, v, 8);
}
static uintptr_t StackAt(uintptr_t esp, int i) {
    uint32_t* q = (uint32_t*)(esp + 4 + i * 4);
    return Readable(q, 4) ? *q : 0;
}

// Heuristic caller chain: scan the stack above the immediate return address
// for values inside the swat.exe image. EBP is not a reliable frame pointer
// in this binary (0 valid chains in 3,089 sampled hits), so this is a best-
// effort hint list, deduplicated and excluding the immediate caller.
static int StackChain(uintptr_t esp, uintptr_t firstRet, uintptr_t* out, int max) {
    int n = 0;
    for (int i = 2; i < 160 && n < max; i++) {
        uintptr_t w = StackAt(esp, i);
        if (!w || w == firstRet) continue;
        if (w < SWAT_EXE_BASE || w >= SWAT_EXE_IMAGE_END) continue;
        bool dup = false;
        for (int j = 0; j < n; j++) if (out[j] == w) dup = true;
        if (!dup) out[n++] = w;
    }
    return n;
}

static void LogHit(int idx, uintptr_t target, CONTEXT* c) {
    if (g_file == INVALID_HANDLE_VALUE) return;
    char buf[1024];
    char* p = buf;
    p = PutLit(p, "T ");  p = PutHex(p, target, 8);
    p = PutLit(p, " R "); p = PutHex(p, StackAt(c->Esp, -1), 8);   // [esp] = return address
    uintptr_t chain[4];
    int nchain = StackChain(c->Esp, StackAt(c->Esp, -1), chain, 3);
    for (int i = 0; i < nchain; i++) {
        p = PutLit(p, " S"); *p++ = (char)('1' + i);
        *p++ = ' '; p = PutHex(p, chain[i], 8);
    }
    // X0..X2 = [ecx], [ecx+4], [ecx+8] when readable: for container entry
    // points this is (vtable, array, count). Y0..Y7 = array[0..7] (subscriber
    // objects), Z0..Z7 = their vtable pointers (class identity).
    uintptr_t x[3] = {0, 0, 0};
    if (Readable((void*)c->Ecx, 12)) {
        x[0] = *(uintptr_t*)c->Ecx;
        x[1] = *(uintptr_t*)(c->Ecx + 4);
        x[2] = *(uintptr_t*)(c->Ecx + 8);
    }
    for (int i = 0; i < 3; i++) {
        p = PutLit(p, " X"); *p++ = (char)('0' + i);
        *p++ = ' '; p = PutHex(p, x[i], 8);
    }
    uintptr_t y[8] = {0}, z[8] = {0};
    if (x[1]) {
        for (int k = 0; k < 8 && Readable((void*)(x[1] + k * 4), 4); k++) {
            y[k] = *(uintptr_t*)(x[1] + k * 4);
            if (y[k] && Readable((void*)y[k], 4)) z[k] = *(uintptr_t*)y[k];
        }
    }
    for (int i = 0; i < 8; i++) {
        p = PutLit(p, " Y"); *p++ = (char)('0' + i);
        *p++ = ' '; p = PutHex(p, y[i], 8);
    }
    for (int i = 0; i < 8; i++) {
        p = PutLit(p, " Z"); *p++ = (char)('0' + i);
        *p++ = ' '; p = PutHex(p, z[i], 8);
    }
    p = PutLit(p, " I "); p = PutHex(p, GetCurrentThreadId(), 4);
    p = PutLit(p, " K "); p = PutHex(p, GetTickCount(), 8);
    p = PutReg(p, " AX", c->Eax); p = PutReg(p, " BX", c->Ebx);
    p = PutReg(p, " CX", c->Ecx); p = PutReg(p, " DX", c->Edx);
    p = PutReg(p, " SI", c->Esi); p = PutReg(p, " DI", c->Edi);
    p = PutReg(p, " BP", c->Ebp); p = PutReg(p, " SP", c->Esp);
    for (int i = 0; i < 4; i++) {
        p = PutLit(p, " A"); *p++ = (char)('0' + i);
        *p++ = ' '; p = PutHex(p, StackAt(c->Esp, i), 8);
    }
    *p++ = '\n';
    EnterCriticalSection(&g_lock);
    DWORD written;
    WriteFile(g_file, buf, (DWORD)(p - buf), &written, nullptr);
    LeaveCriticalSection(&g_lock);
    // Queue a notice for the present callback (console and/or on-screen list),
    // throttled to one per target per second.
    if (g_notify || g_overlay) {
        DWORD now = GetTickCount();
        if (now - g_lastNotice[idx] >= 1000) {
            g_lastNotice[idx] = now;
            LONG w = g_noticeW;
            if (w - g_noticeR < 64) {
                HitNotice& n = g_notices[w & 63];
                n.target = target; n.from = StackAt(c->Esp, -1); n.count = g_hits;
                g_noticeW = w + 1;
            }
        }
    }
}

// Called from the present callback (safe game context): print queued trace
// hits into the game console and/or update the on-screen list.
void TracePumpNotices() {
    while (g_noticeR != g_noticeW) {
        HitNotice& n = g_notices[g_noticeR & 63];
        int found = -1;
        for (int i = 0; i < g_lineCount; i++) if (g_lines[i].target == n.target) { found = i; break; }
        if (found >= 0) {
            g_lines[found].count = n.count;
            g_lines[found].from = n.from;
            g_lines[found].tick = GetTickCount();
        } else if (g_lineCount < kMaxTargets) {
            g_lines[g_lineCount].target = n.target;
            g_lines[g_lineCount].from = n.from;
            g_lines[g_lineCount].count = n.count;
            g_lines[g_lineCount].tick = GetTickCount();
            g_lineCount++;
        }
        if (g_notify) {
            char msg[96];
            sprintf(msg, "TRACE %08lX <- %08lX (#%ld)", (unsigned long)n.target,
                    (unsigned long)n.from, (long)n.count);
            ConsoleNotice(msg);
        }
        g_noticeR = g_noticeR + 1;
    }
}

// Nearest registered function symbol for an address ("NAME" or "NAME+off"),
// or the raw address when nothing is registered. buf is always returned.
static const char* SymFor(uintptr_t va, char* buf, int n) {
    int lo = 0, hi = kTraceSymCount - 1, best = -1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (kTraceSyms[mid].addr <= va) { best = mid; lo = mid + 1; } else hi = mid - 1;
    }
    if (best < 0) { sprintf(buf, "%08lX", (unsigned long)va); return buf; }
    uintptr_t off = va - kTraceSyms[best].addr;
    if (off == 0) sprintf(buf, "%s", kTraceSyms[best].name);
    else sprintf(buf, "%s+%lX", kTraceSyms[best].name, (unsigned long)off);
    return buf;
}

const char* TraceSymName(uintptr_t va, char* buf, int n) { return SymFor(va, buf, n); }

// ---- all-function sampler (qol_fn_dump) --------------------------------
// Once per present frame (10 Hz cap) the live stack is scanned and every
// in-image return address is normalized to its nearest function symbol and
// recorded once, in first-seen order. Stale frames from recently returned
// calls linger on the stack, so this approximates "functions called this
// session" without hooking every function.
static uintptr_t g_fnSeen[8192];
static int g_fnCount;
static int g_fnCursor;   // first entry not yet reported by `qol_fn_dump recent`

static void FnNote(uintptr_t code) {
    if (code < SWAT_EXE_BASE || code >= SWAT_EXE_IMAGE_END) return;
    int lo = 0, hi = kTraceSymCount - 1, best = -1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (kTraceSyms[mid].addr <= code) { best = mid; lo = mid + 1; } else hi = mid - 1;
    }
    if (best < 0) return;
    uintptr_t start = kTraceSyms[best].addr;
    for (int i = 0; i < g_fnCount; i++) if (g_fnSeen[i] == start) return;
    if (g_fnCount < (int)(sizeof(g_fnSeen) / sizeof(g_fnSeen[0]))) g_fnSeen[g_fnCount++] = start;
}

void FnDumpRecord() {
    static DWORD last;
    DWORD now = GetTickCount();
    if (now - last < 100) return;
    last = now;
    uintptr_t esp;
    __asm__ volatile("movl %%esp, %0" : "=r"(esp));
    for (int i = 0; i < 0x200; i++) {
        uint32_t* q = (uint32_t*)(esp + i * 4);
        if (!Readable(q, 4)) break;
        FnNote(*q);
    }
}

int FnDumpCount() { return g_fnCount; }
uintptr_t FnDumpAt(int i) { return (i >= 0 && i < g_fnCount) ? g_fnSeen[i] : 0; }
int FnDumpCursor() { return g_fnCursor; }
void FnDumpSetCursor(int c) { g_fnCursor = c < 0 ? 0 : c > g_fnCount ? g_fnCount : c; }

// Overlay line colour by symbol family (hub / input / map / create /
// render / actor), so the systems behind live hits read at a glance. Lines
// with no hit in the last 2 s are dimmed to grey.
static COLORREF FamilyColor(const char* name, bool fresh) {
    COLORREF c = RGB(230, 230, 230);
    if (strstr(name, "BROADCAST") || strstr(name, "VT4C") || strstr(name, "_HUB") ||
        strstr(name, "FRAME_UPDATE") || strstr(name, "FRAMEWORK"))
        c = RGB(80, 200, 255);       // hub / per-frame
    else if (strstr(name, "KEY_") || strstr(name, "_KEY") || strstr(name, "INPUT"))
        c = RGB(120, 255, 140);      // input
    else if (strstr(name, "MAP_") || strstr(name, "DATATABLE") || strstr(name, "GET_OR_CREATE"))
        c = RGB(200, 160, 255);      // map / data tables
    else if (strstr(name, "CREATE_OBJ") || strstr(name, "MAKE_"))
        c = RGB(255, 200, 120);      // object creation
    else if (strstr(name, "TEXTURE") || strstr(name, "SURFACE") || strstr(name, "RENDER") ||
             strstr(name, "DRAW"))
        c = RGB(255, 140, 180);      // render / textures
    else if (strstr(name, "ACTOR") || strstr(name, "OFC_") || strstr(name, "OFFICER"))
        c = RGB(255, 220, 120);      // actors / officers
    if (!fresh) c = RGB(GetRValue(c) / 2, GetGValue(c) / 2, GetBValue(c) / 2);
    return c;
}

// On-screen hit list, drawn from the present callback. Anchored bottom-right
// (bottom-left is covered by the game console). Each line is coloured
// by the target's family and shows the tick delta (ms) since its last hit,
// so lines that are still live stand out from accumulated stale ones.
void TraceDrawOverlay() {
    if (!g_overlay || !g_qolApi) return;
    int ow = 0, oh = 0;
    g_qolApi->getOutputSize(&ow, &oh);
    if (ow <= 0) ow = 800;
    if (oh <= 0) oh = 600;
    int cx = ow > 380 ? ow - 190 : ow / 2;   // x is the text centre
    DWORD now = GetTickCount();
    for (int i = 0; i < g_lineCount && i < 16; i++) {
        char msg[160], tb[64], rb[64];
        DWORD age = now - g_lines[i].tick;
        sprintf(msg, "%s < %s x%ld +%lums", SymFor(g_lines[i].target, tb, sizeof(tb)),
                SymFor(g_lines[i].from, rb, sizeof(rb)), (long)g_lines[i].count,
                (unsigned long)age);
        COLORREF col = FamilyColor(tb, age < 2000);
        OverlayText(msg, col, 12, cx, oh - 24 - i * 13, 1);
    }
}

// arm=true writes 0xCC, arm=false restores the original first byte.
static void SetArmed(int i, bool arm) {
    TraceTarget& t = g_targets[i];
    if (!t.addr) return;
    unsigned char* at = (unsigned char*)t.addr;
    *at = arm ? 0xCC : t.orig;
    FlushInstructionCache(GetCurrentProcess(), at, 1);
}

static void DisarmAll() {
    for (int i = 0; i < g_targetCount; i++) SetArmed(i, false);
}

static LONG CALLBACK TraceVeh(EXCEPTION_POINTERS* e) {
    EXCEPTION_RECORD* r = e->ExceptionRecord;
    CONTEXT* c = e->ContextRecord;
    if (r->ExceptionCode == EXCEPTION_BREAKPOINT) {
        uintptr_t eip = (uintptr_t)c->Eip;
        if (!eip) return EXCEPTION_CONTINUE_SEARCH;
        for (int i = 0; i < g_targetCount; i++) {
            // Depending on the runtime EIP points at the INT3 or just past it.
            if (g_targets[i].addr != eip && g_targets[i].addr != eip - 1) continue;
            LONG hit = InterlockedIncrement(&g_hits);
            InterlockedIncrement(&g_targets[i].hits);
            if (hit <= g_maxHits) LogHit(i, g_targets[i].addr, c);
            if (hit >= g_maxHits && InterlockedExchange(&g_stop, 1) == 0) {
                DisarmAll();
                Log("trace: hit limit %ld reached - disarmed", (long)g_maxHits);
            }
            TlsSetValue(g_tls, (LPVOID)(uintptr_t)(i + 1));
            SetArmed(i, false);
            c->Eip = (DWORD)g_targets[i].addr;   // re-execute the original instruction
            c->EFlags |= 0x100;   // trap flag: single-step it
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (r->ExceptionCode == EXCEPTION_SINGLE_STEP) {
        int idx = (int)(uintptr_t)TlsGetValue(g_tls);
        if (idx) {
            TlsSetValue(g_tls, nullptr);
            c->EFlags &= ~0x100;
            if (!g_stop) SetArmed(idx - 1, true);
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static int ParseAddrs(char* list) {
    int n = 0;
    char* p = list;
    while (*p && n < kMaxTargets) {
        while (*p == ' ' || *p == ',' || *p == ';' || *p == '\t') p++;
        if (!*p) break;
        char* end = nullptr;
        unsigned long v = strtoul(p, &end, 16);
        if (end == p) break;
        p = end;
        uintptr_t addr = (uintptr_t)v;
        if (addr < SWAT_EXE_BASE) addr += SWAT_EXE_BASE;   // treated as RVA
        bool dup = false;
        for (int i = 0; i < n; i++) if (g_targets[i].addr == addr) dup = true;
        if (dup || !Readable((void*)addr, 1)) {
            Log("trace: skip %08lx (duplicate or unreadable)", (unsigned long)addr);
            continue;
        }
        g_targets[n].addr = addr;
        g_targets[n].orig = *(unsigned char*)addr;
        g_targets[n].page = (unsigned char*)(addr & ~0xfff);
        g_targets[n].hits = 0;
        n++;
    }
    return n;
}

// Open the per-launch trace file on first use (install or qol_trace arm).
static bool OpenTraceFile() {
    if (g_file != INVALID_HANDLE_VALUE) return true;
    SYSTEMTIME st; GetLocalTime(&st);
    sprintf(g_filePath, "%splugins\\ASITrace-%02d%02d%02d.log", g_dir, st.wHour, st.wMinute, st.wSecond);
    for (int i = 1; i < 10 && GetFileAttributesA(g_filePath) != INVALID_FILE_ATTRIBUTES; i++)
        sprintf(g_filePath, "%splugins\\ASITrace-%02d%02d%02d_%d.log", g_dir, st.wHour, st.wMinute, st.wSecond, i);
    g_file = CreateFileA(g_filePath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                         nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_file == INVALID_HANDLE_VALUE) {
        Log("trace: cannot open %s (error %lu)", g_filePath, GetLastError());
        return false;
    }
    char hdr[96]; char* p = hdr;
    p = PutLit(p, "trace: install base ");
    p = PutHex(p, (uintptr_t)GetModuleHandleA(nullptr), 8);
    p = PutLit(p, "\n");
    DWORD written;
    WriteFile(g_file, hdr, (DWORD)(p - hdr), &written, nullptr);
    return true;
}

static bool ArmSlot(int i) {
    DWORD old;
    if (!VirtualProtect(g_targets[i].page, 0x1000, PAGE_EXECUTE_READWRITE, &old)) return false;
    SetArmed(i, true);
    return true;
}

// ---- live control (qol_trace console command) -------------------------
bool TraceArm(uintptr_t addr) {
    if (addr < SWAT_EXE_BASE) addr += SWAT_EXE_BASE;   // RVA convenience
    for (int i = 0; i < g_targetCount; i++) if (g_targets[i].addr == addr) return true;
    if (g_targetCount >= kMaxTargets || !Readable((void*)addr, 1)) return false;
    if (!OpenTraceFile()) return false;
    int i = g_targetCount;
    g_targets[i].addr = addr;
    g_targets[i].orig = *(unsigned char*)addr;
    g_targets[i].page = (unsigned char*)(addr & ~0xfff);
    g_targets[i].hits = 0;
    if (!ArmSlot(i)) { g_targets[i].addr = 0; return false; }
    g_targetCount++;
    Log("trace: armed %08lx live", (unsigned long)addr);
    return true;
}

bool TraceDisarm(uintptr_t addr) {
    if (addr < SWAT_EXE_BASE) addr += SWAT_EXE_BASE;
    for (int i = 0; i < g_targetCount; i++) {
        if (g_targets[i].addr != addr) continue;
        SetArmed(i, false);
        g_targets[i].addr = 0;   // retired slot; matching skips zero addresses
        Log("trace: disarmed %08lx live", (unsigned long)addr);
        return true;
    }
    return false;
}

void TraceDisarmAll() {
    for (int i = 0; i < g_targetCount; i++) {
        if (!g_targets[i].addr) continue;
        SetArmed(i, false);
        g_targets[i].addr = 0;
    }
}

int TraceList(uintptr_t* addrs, LONG* hits, int max) {
    int n = 0;
    for (int i = 0; i < g_targetCount && n < max; i++) {
        if (!g_targets[i].addr) continue;
        addrs[n] = g_targets[i].addr;
        hits[n] = g_targets[i].hits;
        n++;
    }
    return n;
}

void TraceInstall() {
    int enabled = IniInt("Trace", "Enabled", 0);
    const char* env = getenv("QOL_TRACE");
    if (env && *env && *env != '0') enabled = 1;

    InitializeCriticalSection(&g_lock);
    g_tls = TlsAlloc();
    if (g_tls == TLS_OUT_OF_INDEXES) { Log("trace: TlsAlloc failed - inactive"); return; }
    AddVectoredExceptionHandler(1, TraceVeh);
    g_maxHits = IniInt("Trace", "MaxHits", 100000);
    if (g_maxHits <= 0) g_maxHits = 100000;
    g_notify = IniInt("Trace", "Notify", 0);
    g_overlay = IniInt("Trace", "Overlay", 0);

    if (!enabled) { Log("trace: idle - arm targets with qol_trace in the console"); return; }

    char list[512];
    IniStr("Trace", "Addrs", "", list, sizeof(list));
    const char* envl = getenv("QOL_TRACE_ADDRS");
    if (envl && *envl) { strncpy(list, envl, sizeof(list) - 1); list[sizeof(list) - 1] = 0; }
    g_targetCount = ParseAddrs(list);
    if (g_targetCount <= 0) { Log("trace: enabled but no valid Addrs - inactive"); return; }

    if (!OpenTraceFile()) return;
    for (int i = 0; i < g_targetCount; i++) ArmSlot(i);
    Log("trace: installed %d targets -> %s (max %ld hits)", g_targetCount, g_filePath, (long)g_maxHits);
}
