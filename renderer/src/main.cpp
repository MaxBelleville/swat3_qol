// ddraw.dll entry points. The game loads this instead of Windows' DirectDraw.
#include "common.h"
#include "frontend.h"
#include "gamefix.h"
#include "gameconsole.h"
#include "backend.h"
#include <ddraw.h>
#include <stdio.h>

// ---- crash report into the log ------------------------------------------------------------------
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
    if (InterlockedExchange(&busy, 1)) return EXCEPTION_CONTINUE_SEARCH;   // never recurse into the handler
    EXCEPTION_RECORD* r = e->ExceptionRecord; CONTEXT* c = e->ContextRecord;
    DWORD code = r->ExceptionCode;
    // only real faults (access violation, illegal instruction, divide by zero, stack overflow...)
    if (code < 0xC0000000 || code == 0xE06D7363) { InterlockedExchange(&busy, 0); return EXCEPTION_CONTINUE_SEARCH; }
    {   // faults inside Windows / sound / driver code are usually expected and handled there:
        // do NOT log from here (logging can touch the heap while the faulting context is fragile)
        uintptr_t o; const char* m = ModuleOf(r->ExceptionAddress, &o);
        char exe[MAX_PATH]; GetModuleFileNameA(nullptr, exe, MAX_PATH);
        const char* en = strrchr(exe, '\\'); en = en ? en + 1 : exe;
        if (_stricmp(m, "ddraw.dll") && _stricmp(m, en)) { InterlockedExchange(&busy, 0); return EXCEPTION_CONTINUE_SEARCH; }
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
// Last chance: runs even when the game's own SEH swallowed the exception on the way.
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

// Independent of the log file: a plain marker file appended at each init step, so a crash
// between two log lines can still be located. Raw Win32 (no CRT) on purpose.
void QolMarker(const char* tag) {
    static bool first = true;
    char path[MAX_PATH];
    _snprintf(path, sizeof(path), "%sqol_marker.txt", g_dir);
    HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           first ? CREATE_ALWAYS : OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    first = false;
    if (h == INVALID_HANDLE_VALUE) return;
    SetFilePointer(h, 0, nullptr, FILE_END);
    DWORD n = 0;
    WriteFile(h, tag, (DWORD)strlen(tag), &n, nullptr);
    WriteFile(h, "\r\n", 2, &n, nullptr);
    CloseHandle(h);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        LogInit();
        QolMarker("dllmain: log ready");
        ConfigLoad();
        QolMarker("dllmain: config loaded");
        AddVectoredExceptionHandler(0, CrashFilter);
        SetUnhandledExceptionFilter(LastChanceFilter);
        QolMarker("dllmain: handlers installed");
        {   // Last Resort mounting is global: the master switch off always unmounts it
            // (vanilla means no mod mounts either), whatever [LastResort] says.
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
    } else if (reason == DLL_PROCESS_DETACH) {
        Log("game closed");
    }
    return TRUE;
}

extern "C" {
// PHASE 0 SPIKE (temporary, removed when the renderer API lands in phase 1):
// lets the probe ASI in asi/spike prove it can resolve+call a renderer export.
__declspec(dllexport) DWORD WINAPI Swat3d11SpikeProbe() { return 0x5350494Bu; }  // "SPIK"
__declspec(dllexport) HRESULT WINAPI DirectDrawCreate(GUID* guid, LPDIRECTDRAW* out, IUnknown*) {
    GameFixInstall();
    return FrontCreateDirectDraw(guid, (void**)out);
}
__declspec(dllexport) HRESULT WINAPI DirectDrawCreateEx(GUID*, void** out, REFIID, IUnknown*) {
    Log("DirectDrawCreateEx called (DirectX 7 interface) - not supported");
    if (out) *out = nullptr;
    return DDERR_UNSUPPORTED;
}
__declspec(dllexport) HRESULT WINAPI DirectDrawEnumerateA(LPDDENUMCALLBACKA cb, void* ctx) {
    if (cb) cb(nullptr, (char*)"Primary Display Driver", (char*)"display", ctx);
    return DD_OK;
}
__declspec(dllexport) HRESULT WINAPI DirectDrawEnumerateExA(LPDDENUMCALLBACKEXA cb, void* ctx, DWORD) {
    if (cb) cb(nullptr, (char*)"Primary Display Driver", (char*)"display", ctx, nullptr);
    return DD_OK;
}
__declspec(dllexport) HRESULT WINAPI DirectDrawCreateClipper(DWORD, LPDIRECTDRAWCLIPPER* out, IUnknown*) {
    Log("DirectDrawCreateClipper called - not supported");
    if (out) *out = nullptr;
    return DDERR_UNSUPPORTED;
}
}
