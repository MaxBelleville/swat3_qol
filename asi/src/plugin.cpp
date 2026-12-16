// SwatLastResortASI entry point. Loaded by the Ultimate ASI Loader
// (winmm.dll) from plugins\SwatLastResortASI.asi.
//
// Timing (proven in asi/spike): with the UAL_EARLY resource, DllMain runs
// during import init (before the exe entry point); InitializeASI runs at
// the game's GetStartupInfoA (CRT startup, still pre-engine). The three
// must-be-first jobs (Last Resort mount, menu resolution, skip-intro)
// therefore run in EarlyInit() from DllMain; everything else runs in
// InitializeASI. If a loader without early support loads us, EarlyInit
// runs from InitializeASI instead (still pre-engine) via the once-guard.
#include "symbols.h"
#include "common.h"
#include "gamefix.h"
#include "gameconsole.h"
#include "hooks.h"
#include "qol.h"
#include "rag.h"
#include "enhanced.h"
#include "qolapi.h"
#include <stdio.h>

static HMODULE g_module;
static bool g_earlyDone;
static LONG g_started;

// ---- crash report into the ASI log (adapted from the old renderer main.cpp) --
static const char* ModuleOf(void* addr, uintptr_t* off) {
    static char name[MAX_PATH];
    HMODULE m = nullptr;
    *off = (uintptr_t)addr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)addr, &m) && m) {
        GetModuleFileNameA(m, name, MAX_PATH);
        *off = (uintptr_t)addr - (uintptr_t)m;
        const char* s = strrchr(name, '\\');
        return s ? s + 1 : name;
    }
    return "?";
}
static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* e) {
    static volatile LONG busy;
    if (InterlockedExchange(&busy, 1)) return EXCEPTION_CONTINUE_SEARCH;
    EXCEPTION_RECORD* r = e->ExceptionRecord; CONTEXT* c = e->ContextRecord;
    DWORD code = r->ExceptionCode;
    if (code < 0xC0000000 || code == 0xE06D7363) { InterlockedExchange(&busy, 0); return EXCEPTION_CONTINUE_SEARCH; }
    {   // faults inside Windows / sound / driver code are usually expected and handled there
        uintptr_t o; const char* m = ModuleOf(r->ExceptionAddress, &o);
        char exe[MAX_PATH]; GetModuleFileNameA(nullptr, exe, MAX_PATH);
        const char* en = strrchr(exe, '\\'); en = en ? en + 1 : exe;
        if (_stricmp(m, "ddraw.dll") && _stricmp(m, "SwatLastResortASI.asi") && _stricmp(m, en)) { InterlockedExchange(&busy, 0); return EXCEPTION_CONTINUE_SEARCH; }
    }
    uintptr_t off; const char* mod = ModuleOf(r->ExceptionAddress, &off);
    Log("=== CRASH: exception %08lx at %p (%s+%lx)", r->ExceptionCode, r->ExceptionAddress, mod, (unsigned long)off);
    if ((r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION || r->ExceptionCode == EXCEPTION_IN_PAGE_ERROR) && r->NumberParameters >= 2) {
        const char* kind = r->ExceptionInformation[0] == 1 ? "writing" : r->ExceptionInformation[0] == 8 ? "executing" : "reading";
        Log("    %s address %08lx", kind, (unsigned long)r->ExceptionInformation[1]);
    }
    Log("    eax=%08lx ebx=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx ebp=%08lx esp=%08lx", c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    uint32_t* sp = (uint32_t*)(uintptr_t)c->Esp;
    for (int i = 0; i < 48; i++) {
        if (!Readable(sp + i, 4)) break;
        uintptr_t o; const char* m = ModuleOf((void*)(uintptr_t)sp[i], &o);
        if (m[0] != '?') Log("    stack+%03x: %08lx %s+%lx", i * 4, (unsigned long)sp[i], m, (unsigned long)o);
    }
    InterlockedExchange(&busy, 0);
    return EXCEPTION_CONTINUE_SEARCH;
}
static LONG WINAPI LastChanceFilter(EXCEPTION_POINTERS* e) {
    static volatile LONG busy;
    if (InterlockedExchange(&busy, 1)) return EXCEPTION_CONTINUE_SEARCH;
    EXCEPTION_RECORD* r = e->ExceptionRecord; CONTEXT* c = e->ContextRecord;
    uintptr_t off; const char* mod = ModuleOf(r->ExceptionAddress, &off);
    Log("=== UNHANDLED: exception %08lx at %p (%s+%lx)", r->ExceptionCode, r->ExceptionAddress, mod, (unsigned long)off);
    if ((r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION || r->ExceptionCode == EXCEPTION_IN_PAGE_ERROR) && r->NumberParameters >= 2) {
        const char* kind = r->ExceptionInformation[0] == 1 ? "writing" : r->ExceptionInformation[0] == 8 ? "executing" : "reading";
        Log("    %s address %08lx", kind, (unsigned long)r->ExceptionInformation[1]);
    }
    Log("    eip=%08lx eax=%08lx ebx=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx ebp=%08lx esp=%08lx", c->Eip, c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    uint32_t* sp = (uint32_t*)(uintptr_t)c->Esp;
    for (int i = 0; i < 60; i++) {
        if (!Readable(sp + i, 4)) break;
        uintptr_t o; const char* m = ModuleOf((void*)(uintptr_t)sp[i], &o);
        if (m[0] != '?') Log("    stack+%03x: %08lx %s+%lx", i * 4, (unsigned long)sp[i], m, (unsigned long)o);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static void InstallCrashFilters() {
    AddVectoredExceptionHandler(0, CrashFilter);
    SetUnhandledExceptionFilter(LastChanceFilter);
}

// ---- early init: must land before the engine reads Swat.ini / swat.cfg ------
static void EarlyInit() {
    if (g_earlyDone) return;
    g_earlyDone = true;
    LogInit();
    if ((uintptr_t)GetModuleHandleA(nullptr) != SWAT_EXE_BASE) {
        Log("SwatLastResortASI: host is not SWAT 3 (exe base %p) - inactive", GetModuleHandleA(nullptr));
        return;
    }
    QolMarker("dllmain: log ready");
    ConfigLoad();
    QolMarker("dllmain: config loaded");
    InstallCrashFilters();
    QolMarker("dllmain: handlers installed");
    {   // Last Resort mounting is global: the master switch off always unmounts it
        int lrMode = !g_cfg.gameFixes ? 0 : (g_cfg.visualPatches ? g_cfg.lastResort : -1);
        if (lrMode >= 0) { ApplyLastResortMount(lrMode); QolMarker("dllmain: lastresort mount done"); }
    }
    if (g_cfg.gameFixes) {
        GameFixEarly();
        QolMarker("dllmain: early fixes done");
        if (g_cfg.debug) {
            ConsoleInstall();
            QolMarker("dllmain: console installed");
        } else QolMarker("dllmain: QoL console skipped (Debug off)");
    } else {
        GameFixRepairMenuCfg();
        QolMarker("dllmain: QoL disabled - early fixes and QoL console skipped");
    }
}

// ---- normal init --------------------------------------------------------------
static void AsiWindowCb(HWND h) { HooksInstall(h); }   // hooks.cpp (calls QolInstall)

extern "C" void __cdecl InitializeASI() {
    if (InterlockedExchange(&g_started, 1)) return;
    EarlyInit();
    if ((uintptr_t)GetModuleHandleA(nullptr) != SWAT_EXE_BASE) return;   // unsupported host (logged in EarlyInit)
    EnhancedInstallDiagnostics();   // first: fatal-error logging covers the rest of init
    // Renderer API (ddraw.dll is a static import, already loaded; its own
    // first-init runs at DirectDrawCreate, so registration calls here may
    // precede it — the API stores them and fires when things happen).
    HMODULE dd = GetModuleHandleA("ddraw.dll");
    typedef const QolRendererApi* (WINAPI *GetApiFn)(void);
    GetApiFn getApi = dd ? (GetApiFn)GetProcAddress(dd, "Swat3d11GetRendererApi") : nullptr;
    g_qolApi = getApi ? getApi() : nullptr;
    if (g_qolApi) Log("renderer API v%u resolved", g_qolApi->version);
    else Log("renderer API not found (system ddraw.dll?) - overlays/AO/flashlight-post disabled, game patches still active");
    RagdollInit();   // ragdoll config + skin hook (hit hook: GameFixInstall's PatchHitHooks)
    GameFixInstall();
    // Phase-4 feature hooks install lazily at the first present frame
    // (QolPresentFrame): installing them here (CRT startup, before the
    // engine objects exist) caused intermittent heap-exec crashes in
    // the first world ticks - the ddraw-era timing (DirectDrawCreate /
    // window) never did. See QolPresentFrame.
    if (g_qolApi) {
        g_qolApi->onWindow(AsiWindowCb);
        g_qolApi->setPresentCallback(QolPresentFrame);
        if (g_qolApi->version >= 5) g_qolApi->setBeginSceneCallback(QolBeginSceneFrame);
        else Log("renderer API v%u has no BeginScene callback - flashlight/yield/keybind poll disabled", g_qolApi->version);
    }
    Log("SwatLastResortASI init complete");
}

static bool LoadedByUltimateLoader() {
    HMODULE w = GetModuleHandleA("winmm.dll");
    return w && GetProcAddress(w, "IsUltimateASILoader") != nullptr;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = h;
        DisableThreadLibraryCalls(h);
        EarlyInit();   // UAL_EARLY path: runs before the exe entry point
        if (!LoadedByUltimateLoader()) InitializeASI();   // plain LoadLibrary loaders never call it
    } else if (reason == DLL_PROCESS_DETACH) {
        Log("game closed");
    }
    return TRUE;
}
