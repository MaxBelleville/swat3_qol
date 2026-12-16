// PHASE 0 SPIKE (throwaway probe, not shipped): answers three questions
// without changing any game behaviour (this code only reads memory /
// writes its own log):
//   1. Does UAL_EARLY make the Ultimate ASI Loader call our DllMain
//      BEFORE the exe entry point / engine init? (Snapshot taken in
//      DllMain: if the engine pointers are still null there, we ran early;
//      if they look exactly like the InitializeASI snapshot, we didn't.)
//   2. When does the normal-pass InitializeASI run relative to engine
//      init? (Same snapshot: engine pointer set? display globals already
//      copied from the exe immediates? main window already exists?)
//   3. Can the ASI resolve an export from our ddraw.dll renderer?
//      (calls the temporary Swat3d11SpikeProbe export added for this test)
// Log: plugins\SWAT3Spike.log (fallback: game root), one line per event.
// Raw Win32 only (kernel32) so the early DllMain path is safe under the
// loader lock: no CRT stdio, no windows, no threads, no LoadLibrary.
#include <windows.h>
#include <string.h>
#include "qolapi.h"   // ../../renderer/src (phase 1 API test)

static HMODULE g_module;
static HANDLE g_log = INVALID_HANDLE_VALUE;
static LONG g_seq;

// ---- tiny formatting helpers (no CRT) -------------------------------------
struct Buf {
    // NOTE: keep <= ~768: larger frames (>1 page) hit the known stack-probe
    // limitation of tools/rt.c (__alloca under-probes multi-page frames).
    char s[768]; int n;
    void Reset() { n = 0; s[0] = 0; }
    void Str(const char* t) { while (*t && n < (int)sizeof(s) - 1) s[n++] = *t++; s[n] = 0; }
    void Dec(DWORD v) { char tmp[16]; int k = 0; if (!v) { Str("0"); return; }
        while (v) { tmp[k++] = char('0' + v % 10); v /= 10; }
        while (k) { if (n < (int)sizeof(s) - 1) s[n++] = tmp[--k]; } s[n] = 0; }
    void Hex(DWORD v) { Str("0x"); for (int sh = 28; sh >= 0; sh -= 4) {
        int d = (v >> sh) & 0xf; if (n < (int)sizeof(s) - 1) s[n++] = "0123456789abcdef"[d]; } s[n] = 0; }
    void Ptr(const void* p) { Hex((DWORD)(uintptr_t)p); }
};

static void LogLine(const char* tag, const Buf& body) {
    if (g_log == INVALID_HANDLE_VALUE) {
        char path[MAX_PATH];
        DWORD len = GetModuleFileNameA(nullptr, path, MAX_PATH);
        char* sl = nullptr;
        for (DWORD i = 0; i < len; i++) if (path[i] == '\\') sl = path + i + 1;
        if (!sl) return;
        strcpy(sl, "plugins\\SWAT3Spike.log");
        g_log = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (g_log == INVALID_HANDLE_VALUE) {   // fallback: game root
            strcpy(sl, "SWAT3Spike.log");
            g_log = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (g_log == INVALID_HANDLE_VALUE) return;
        }
    }
    Buf b; b.Reset();
    b.Str("["); b.Dec((DWORD)InterlockedIncrement(&g_seq)); b.Str("] ");
    b.Str(tag); b.Str(" tick="); b.Dec(GetTickCount()); b.Str(" qpc64=");
    { LARGE_INTEGER q; QueryPerformanceCounter(&q); b.Dec((DWORD)q.QuadPart); }
    b.Str(" "); b.Str(body.s); b.Str("\r\n");
    DWORD w; WriteFile(g_log, b.s, b.n, &w, nullptr);
    FlushFileBuffers(g_log);
}

// Readable-or-zero DWORD read (exe image is always mapped; guard anyway).
static DWORD Rd32(DWORD addr) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery((void*)(uintptr_t)addr, &mbi, sizeof(mbi))) return 0xdead0001;
    if (mbi.State != MEM_COMMIT) return 0xdead0002;
    DWORD prot = mbi.Protect & 0xff;
    if (prot == PAGE_NOACCESS || prot == PAGE_EXECUTE) return 0xdead0003;
    return *(DWORD*)(uintptr_t)addr;
}

// Return-address chain (module+offset per frame). Decisive for WHEN we
// were called: an early DllMain sits under ntdll loader-init frames only;
// a normal-pass call sits under swat.exe frames (game code started).
static bool ReadableAt(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT) return false;
    DWORD prot = mbi.Protect & 0xff;
    return prot != PAGE_NOACCESS && prot != PAGE_EXECUTE &&
           (uintptr_t)p + n <= (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
}
static void StackWalk(Buf& b) {
    b.Str(" stack=[");
    void** fp = (void**)__builtin_frame_address(0);
    for (int i = 0; i < 14 && fp && ReadableAt(fp, 8); i++) {
        void* ret = fp[1];
        HMODULE m = nullptr;
        if (ret && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)ret, &m) && m) {
            char path[MAX_PATH];
            GetModuleFileNameA(m, path, MAX_PATH);
            const char* base = path; for (const char* p = path; *p; p++) if (*p == '\\') base = p + 1;
            b.Str(base); b.Str("+"); b.Hex((DWORD)((uintptr_t)ret - (uintptr_t)m));
        } else { b.Str("?+"); b.Hex((DWORD)(uintptr_t)ret); }
        b.Str(" ");
        void** next = (void**)*fp;
        if (next <= fp) break;
        fp = next;
    }
    b.Str("]");
}
static void Snapshot(const char* tag) {
    Buf b; b.Reset();
    DWORD engPtr = Rd32(0x6c0ddc);            // QoL QolEngine(): engine object ptr
    DWORD pEng = Rd32(0x6b0448);               // g_pEngine (Enhanced diagnostics)
    DWORD head0 = pEng && pEng < 0x7fff0000 ? Rd32(pEng) : 0;  // non-null once engine running
    b.Str("eng*6c0ddc="); b.Hex(engPtr);
    b.Str(" pEng*6b0448="); b.Hex(pEng);
    b.Str(" pEngHead0="); b.Hex(head0);
    b.Str(" dispW*6c0d68="); b.Dec(Rd32(0x6c0d68));
    b.Str(" dispH*6c0d6c="); b.Dec(Rd32(0x6c0d6c));
    b.Str(" immW*403491="); b.Dec(Rd32(0x403491));   // baked fallback immediates (engine copies these during init)
    b.Str(" immH*403496="); b.Dec(Rd32(0x403496));
    b.Str(" ddrawMod="); b.Ptr(GetModuleHandleA("ddraw.dll"));
    b.Str(" dsoundMod="); b.Ptr(GetModuleHandleA("dsound.dll"));
    b.Str(" winmmMod="); b.Ptr(GetModuleHandleA("winmm.dll"));
    b.Str(" exeBase="); b.Ptr(GetModuleHandleA(nullptr));
    { LARGE_INTEGER f; QueryPerformanceFrequency(&f); b.Str(" qpcFreq="); b.Dec((DWORD)f.QuadPart); }
    StackWalk(b);
    LogLine(tag, b);
}

static HWND g_foundWin;
static DWORD g_pid;
static BOOL CALLBACK EnumWin(HWND h, LPARAM) {
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    if (pid == g_pid && IsWindowVisible(h)) { g_foundWin = h; return FALSE; }
    return TRUE;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = h;
        DisableThreadLibraryCalls(h);
        Snapshot("DllMain");
    }
    return TRUE;
}

static const QolRendererApi* g_apiForCb;
static void OnSpikeWindow(HWND h) {
    Buf b; b.Reset();
    b.Str("hwnd="); b.Ptr(h);
    char cls[64]; GetClassNameA(h, cls, sizeof(cls));
    b.Str(" class="); b.Str(cls);
    if (g_apiForCb) { b.Str(" apiWindow="); b.Ptr(g_apiForCb->window()); }
    LogLine("onWindow callback", b);
}
static void OnSpikePresent() {
    static volatile LONG frames;
    LONG n = InterlockedIncrement(&frames);
    if (n == 1 || n % 300 == 0) {
        Buf b; b.Reset();
        b.Str("present frame="); b.Dec((DWORD)n);
        if (g_apiForCb) { double sc = 0, ox = 0, oy = 0; g_apiForCb->getMapping(&sc, &ox, &oy);
            b.Str(" scaleX1000="); b.Dec((DWORD)(sc * 1000)); }
        LogLine("present callback", b);
    }
}

extern "C" void __cdecl InitializeASI() {
    static LONG started;
    if (InterlockedExchange(&started, 1)) return;
    Snapshot("InitializeASI");
    Buf b; b.Reset();
    // UAL_EARLY resource linked into this module?
    HRSRC r = FindResourceA(g_module, "UAL_EARLY", (LPCSTR)(uintptr_t)10 /*RT_RCDATA*/);
    b.Str("UAL_EARLY resource="); b.Ptr(r);
    // Is the main window up yet?
    g_pid = GetCurrentProcessId(); g_foundWin = nullptr;
    EnumWindows(EnumWin, 0);
    b.Str(" visibleWinThisProc="); b.Ptr(g_foundWin);
    if (g_foundWin) { char cls[64]; GetClassNameA(g_foundWin, cls, sizeof(cls));
        b.Str(" class="); b.Str(cls); }
    // Loader marker export on winmm.dll?
    HMODULE winmm = GetModuleHandleA("winmm.dll");
    b.Str(" IsUltimateASILoader="); b.Ptr(winmm ? (void*)GetProcAddress(winmm, "IsUltimateASILoader") : nullptr);
    LogLine("InitializeASI-probes", b);
    // Phase-1 renderer API test: resolve the table, register the window
    // callback (fires from the frontend's SetCooperativeLevel path) and a
    // present counter. NOTE: registering onWindow suppresses the legacy
    // in-renderer HooksInstall for this run (by design — proves dispatch).
    typedef const QolRendererApi* (WINAPI *GetApiFn)(void);
    HMODULE dd = GetModuleHandleA("ddraw.dll");
    GetApiFn getApi = dd ? (GetApiFn)GetProcAddress(dd, "Swat3d11GetRendererApi") : nullptr;
    const QolRendererApi* api = getApi ? getApi() : nullptr;
    Buf b2; b2.Reset();
    b2.Str("api="); b2.Ptr((void*)api);
    if (api) {
        b2.Str(" version="); b2.Dec(api->version);
        double sc = 0, ox = 0, oy = 0; api->getMapping(&sc, &ox, &oy);
        b2.Str(" mappingScaleX1000="); b2.Dec((DWORD)(sc * 1000));
        b2.Str(" windowNow="); b2.Ptr(api->window());
    }
    LogLine("InitializeASI-api", b2);
    if (api) {
        g_apiForCb = api;
        api->onWindow(OnSpikeWindow);
        api->setPresentCallback(OnSpikePresent);
    }
}
