// Enhanced diagnostics, ported: log fatal errors through the ASI log.
// The game fn at SWAT_FN_FATAL_ERROR (0x556e70) is FatalError(ctx, fmt, ...)
// — also called as _JoinLog by the join code with a log-object ctx. Our
// replacement formats with the game's own vsprintf, logs, then calls the
// ctx's OnFatalError (vtable slot +0x10) exactly as the original does.
// Before the engine exists (head0 null) it silently returns, like Enhanced.
#include "enhanced.h"
#include "crashdump.h"
#include <stdarg.h>
#include <string.h>

bool EnhancedHookEntry(uintptr_t at, const void* expect5, void* repl) {
    uint8_t* p = (uint8_t*)at;
    if (!Readable(p, 5) || memcmp(p, expect5, 5)) {
        Log("enhanced: entry at %08lx not recognised (bytes %02x %02x %02x %02x %02x) - hook skipped",
            (unsigned long)at, p ? p[0] : 0, p ? p[1] : 0, p ? p[2] : 0, p ? p[3] : 0, p ? p[4] : 0);
        return false;
    }
    DWORD old;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) { Log("enhanced: VirtualProtect failed at %08lx", (unsigned long)at); return false; }
    // Payload first, opcode last: a single-byte write is atomic on x86, so a
    // thread executing this entry mid-patch sees either the original bytes
    // or the complete jump - never a torn rel32 (which jumps into the heap;
    // that was the intermittent startup crash with network-thread hooks).
    *(int32_t*)(p + 1) = (int32_t)((uintptr_t)repl - (at + 5));
    __asm__ volatile("" ::: "memory");
    p[0] = 0xe9;
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    return true;
}

struct PatchErrorContext {
    void* vtable;
    typedef void(__thiscall * OnFatalErrorFn)(void*, const char*);
    void CallOnFatalError(const char* msg) { ((OnFatalErrorFn)((void***)vtable)[4])(this, msg); }
};

extern "C" void __cdecl EnhancedFatalError(void* ctx, const char* fmt, ...) {
    void* head = Readable((void*)SWAT_G_PENGINE, 4) ? *(void**)(uintptr_t)SWAT_G_PENGINE : nullptr;
    if (!head || !Readable(head, 4) || !*(void**)head) return;   // engine not running yet (Enhanced guard)
    char buf[3000];
    va_list args;
    va_start(args, fmt);
    typedef int(__cdecl * VsprintfFn)(char*, const char*, va_list);
    ((VsprintfFn)(uintptr_t)SWAT_FN_VSPRINTF)(buf, fmt, args);
    va_end(args);
    Log("FATAL: %s", buf);
    CrashDumpWrite(nullptr, "FATAL");   // engine fatals also leave a minidump (stack of the fatal caller)
    if (ctx && Readable(ctx, 0x10)) ((PatchErrorContext*)ctx)->CallOnFatalError(buf);
}

void EnhancedInstallDeferred() {
    EnhancedInstallManualMode();
    EnhancedInstallRadio();
    EnhancedInstallShootDistance();
    EnhancedInstallRandomMission();
    EnhancedInstallDoors();
    EnhancedInstallModCheck();
}

void EnhancedInstallDiagnostics() {
    if (!g_cfg.debug) { Log("enhanced diagnostics: skipped ([Debug] off)"); return; }
    static const uint8_t expect[5] = {0xb8, 0x70, 0x17, 0x00, 0x00};   // mov eax,0x1770 (swat_original.exe @0x556e70)
    if (EnhancedHookEntry(SWAT_FN_FATAL_ERROR, expect, (void*)&EnhancedFatalError))
        Log("enhanced diagnostics: fatal errors will be logged");
}
