// ddraw.dll entry points. The game loads this instead of Windows' DirectDraw.
//
// Since phase 2 of the ASI rework this DLL is graphics only: the renderer
// (frontend + backend + API exports in api.cpp). All game patches and QoL
// features live in plugins\SwatLastResortASI.asi; the ASI's early init
// (Last Resort mount, menu resolution, ...) runs before the exe entry
// point, and its InitializeASI registers window/present callbacks here.
#include "common.h"
#include "api.h"
#include "frontend.h"
#include <ddraw.h>
#include <stdio.h>

// Log + config are only needed once the game actually creates DirectDraw;
// deferring them out of DllMain keeps the loader-lock window tiny.
static void RendererFirstInit() {
    static LONG done;
    if (InterlockedExchange(&done, 1)) return;
    LogInit();
    ConfigLoad();
    RendererInstallMovieFix();   // (marker file is written by the ASI copy only — see common.cpp)
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
    } else if (reason == DLL_PROCESS_DETACH) {
        Log("game closed");
    }
    return TRUE;
}

extern "C" {
__declspec(dllexport) HRESULT WINAPI DirectDrawCreate(GUID* guid, LPDIRECTDRAW* out, IUnknown*) {
    RendererFirstInit();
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
