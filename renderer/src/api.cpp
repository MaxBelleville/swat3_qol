// Renderer API implementation (see qolapi.h). Thin wrappers over the
// backend (backend_d3d11.cpp) plus the window-callback dispatch the
// frontend uses instead of calling HooksInstall directly.
#include "symbols.h"
#include "api.h"
#include "qolapi.h"
#include "backend.h"
#include "frontend.h"
#include "movieproxy.h"

static HWND g_window;
static void (*g_windowCb)(HWND);

static void ApiSetPresentCallback(void (*fn)()) { be::SetPresentCallback(fn); }
static void ApiOnWindow(void (*fn)(HWND)) {
    g_windowCb = fn;
    if (fn && g_window) fn(g_window);   // window already known: fire now
}
static HWND ApiWindow() { return g_window; }
static void* ApiTexCreate(int w, int h, int mipmaps) { return be::TexCreate(w, h, mipmaps != 0); }
static void ApiTexUpload(void* t, const uint32_t* argb, int pitchBytes) { be::TexUpload((be::Tex*)t, argb, pitchBytes); }
static void ApiTexDestroy(void* t) { be::TexDestroy((be::Tex*)t); }
static void ApiOverlayClear() { be::OverlayClear(); }
static void ApiOverlayAdd(void* t, int x, int y, int w, int h) { be::OverlayAdd((be::Tex*)t, x, y, w, h); }
static void ApiOverlayAddColor(void* t, int x, int y, int w, int h, uint32_t argb) { be::OverlayAddColor((be::Tex*)t, x, y, w, h, argb); }
static void ApiOverlayAddQuad(void* t, int x, int y, int w, int h, float ca, float sa, uint32_t argb) { be::OverlayAddQuad((be::Tex*)t, x, y, w, h, ca, sa, argb); }
static void ApiGetMapping(double* scale, double* offX, double* offY) {
    be::Mapping m = be::GetMapping();
    *scale = m.scale; *offX = m.offX; *offY = m.offY;
}
static void ApiSetProjection(float fx, float fy, float cx, float cy) { be::SetProjection(fx, fy, cx, cy); }
static void ApiApplyAO() { be::ApplyAO(); }
static void ApiSetFlashlight(const float* pos, const float* col, float range, float inner, int on, const float* camPos, const float* basis9, int muzzle) {
    be::SetFlashlight(pos, col, range, inner, on != 0, camPos, basis9, muzzle != 0);
}
static void ApiLightmap32SetEnabled(int on) { FrontLightmap32SetEnabled(on != 0); }
static int ApiReady() { return be::Ready() ? 1 : 0; }
static void ApiGetVirtualMode(int* w, int* h) { be::GetVirtualMode(w, h); }
static void ApiGetOutputSize(int* w, int* h) { be::GetOutputSize(w, h); }
static int ApiFxaaActiveNow() { return be::FxaaActiveNow() ? 1 : 0; }
static int ApiSmaaActiveNow() { return be::SmaaActiveNow() ? 1 : 0; }
static int ApiBloomActiveNow() { return be::BloomActiveNow() ? 1 : 0; }
static void ApiSetDrawTrace(int on) { be::SetDrawTrace(on != 0); }
static void (*g_beginSceneCb)();
static void ApiSetBeginSceneCallback(void (*fn)()) { g_beginSceneCb = fn; }
void RendererBeginScene() { if (g_beginSceneCb) g_beginSceneCb(); }

extern "C" volatile uint32_t g_lm32Bases[128];   // frontend.cpp
extern "C" volatile uint32_t g_lm32Count;
extern "C" volatile uint8_t g_lm32DstOn;
static uint32_t ApiLm32BasesAddr() { return (uint32_t)(uintptr_t)&g_lm32Bases; }
static uint32_t ApiLm32CountAddr() { return (uint32_t)(uintptr_t)&g_lm32Count; }
static uint32_t ApiLm32DstOnAddr() { return (uint32_t)(uintptr_t)&g_lm32DstOn; }

extern "C" volatile uint32_t g_tex32Bases[2048];   // frontend.cpp
extern "C" volatile uint32_t g_tex32Count;
static uint32_t ApiTex32BasesAddr() { return (uint32_t)(uintptr_t)&g_tex32Bases; }
static uint32_t ApiTex32CountAddr() { return (uint32_t)(uintptr_t)&g_tex32Count; }
static uint32_t ApiMenu32Flip(uint32_t bitsAddr) { return FrontMenu32Flip(bitsAddr); }
static uintptr_t ApiSurfaceScan(const void* block, int len) { return FrontScanForSurface(block, len); }
static int (__cdecl *g_blitCb)(void* src, int srcW, int srcH, const RECT* dst);
static void ApiSetBlitCallback(int (__cdecl *fn)(void* src, int srcW, int srcH, const RECT* dst)) { g_blitCb = fn; }
bool RendererOnBlit(void* src, int srcW, int srcH, const RECT& dst) { return g_blitCb && g_blitCb(src, srcW, srcH, &dst); }
static void ApiBlitTex(void* t, int texW, int texH, const RECT* src, const RECT* dst, int blend) {
    if (t && src && dst) be::Blit((be::Tex*)t, texW, texH, *src, *dst, blend != 0);
}
static void ApiSetBackdrop(void* t, float x, float y, float w, float h, int brightness) { be::SetBackdrop((be::Tex*)t, x, y, w, h, brightness); }

static const QolRendererApi g_api = {
    11,
    ApiSetPresentCallback,
    ApiOnWindow,
    ApiWindow,
    ApiTexCreate,
    ApiTexUpload,
    ApiTexDestroy,
    ApiOverlayClear,
    ApiOverlayAdd,
    ApiGetMapping,
    ApiSetProjection,
    ApiApplyAO,
    ApiSetFlashlight,
    ApiLightmap32SetEnabled,
    ApiReady,
    ApiGetVirtualMode,
    ApiGetOutputSize,
    ApiFxaaActiveNow,
    ApiSmaaActiveNow,
    ApiBloomActiveNow,
    ApiSetDrawTrace,
    ApiLm32BasesAddr,
    ApiLm32CountAddr,
    ApiLm32DstOnAddr,
    ApiSetBeginSceneCallback,
    ApiTex32BasesAddr,
    ApiTex32CountAddr,
    ApiMenu32Flip,
    ApiSurfaceScan,
    ApiOverlayAddColor,
    ApiOverlayAddQuad,
    nullptr,
    ApiSetBlitCallback,
    ApiBlitTex,
    ApiSetBackdrop,
};

extern "C" {
__declspec(dllexport) const QolRendererApi* WINAPI Swat3d11GetRendererApi() { return &g_api; }
__declspec(dllexport) void WINAPI Swat3d11OnWindow(void (*fn)(HWND)) { ApiOnWindow(fn); }
}

HWND RendererWindow() { return g_window; }

// ---- MovieFix (renderer-owned; needs no ASI) ---------------------------------
static bool MoviePatch(uintptr_t addr, const void* expect, const void* bytes, size_t n) {
    uint8_t* p = (uint8_t*)addr;
    if (!Readable(p, n)) return false;
    if (expect && memcmp(p, expect, n)) return false;
    DWORD old;
    if (!VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    if (n >= 5 && (((const uint8_t*)bytes)[0] == 0xe8 || ((const uint8_t*)bytes)[0] == 0xe9)) {   // payload first, opcode last (atomic)
        memcpy(p + 1, (const uint8_t*)bytes + 1, n - 1);
        __asm__ volatile("" ::: "memory");
        p[0] = ((const uint8_t*)bytes)[0];
    } else {
        memcpy(p, bytes, n);
    }
    VirtualProtect(p, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, n);
    return true;
}
static bool MovieBytes(uintptr_t addr, const void* expect, size_t n) { return Readable((void*)addr, n) && !memcmp((void*)addr, expect, n); }

// Opening a movie screen calls IMediaSeeking::SetTimeFormat and reports the
// result through the game's error handler at SWAT_FN_DX_ERROR_HANDLER. Modern Windows has no
// Indeo codec, so it always fails and the handler pops up an error box. Send
// that one report to a plain ret (SWAT_SITE_DX_ERROR_RET) instead; stack unchanged.
static void PatchMovieTimeFormat() {
    static const uint8_t orig[5] = {0xe8, 0x0b, 0xd0, 0xfd, 0xff};    // call SWAT_FN_DX_ERROR_HANDLER
    static const uint8_t patched[5] = {0xe8, 0xea, 0xd0, 0xfd, 0xff}; // call SWAT_SITE_DX_ERROR_RET (ret)
    static const uint8_t retb[1] = {0xc3};
    if (!MovieBytes(SWAT_SITE_MOVIE_TIMEFORMAT_PUSH, "\x50", 1) || !MovieBytes(SWAT_SITE_MOVIE_TIMEFORMAT_CALL, orig, 5) || !MovieBytes(SWAT_SITE_DX_ERROR_RET, retb, 1)) {
        Log("movie player: this swat.exe build is not recognised - error box left as is");
        return;
    }
    MoviePatch(SWAT_SITE_MOVIE_TIMEFORMAT_CALL, orig, patched, 5);
    Log("movie player: the DirectX error box for its time-format call is disabled (the Indeo codec these movies need is gone from modern Windows, so that call now always fails)");
}

static void* PatchIatMovie(HMODULE mod, const char* dll, const char* fn, void* hook) {
    uint8_t* base = (uint8_t*)mod;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name; d++) {
        if (_stricmp((const char*)(base + d->Name), dll)) continue;
        IMAGE_THUNK_DATA* names = (IMAGE_THUNK_DATA*)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA* addrs = (IMAGE_THUNK_DATA*)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            IMAGE_IMPORT_BY_NAME* ibn = (IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData);
            if (strcmp((const char*)ibn->Name, fn)) continue;
            void* old = (void*)addrs->u1.Function;
            DWORD prot;
            VirtualProtect(&addrs->u1.Function, sizeof(void*), PAGE_READWRITE, &prot);
            addrs->u1.Function = (uintptr_t)hook;
            VirtualProtect(&addrs->u1.Function, sizeof(void*), prot, &prot);
            Log("hooked %s!%s", dll, fn);
            return old;
        }
    }
    return nullptr;
}

void RendererInstallMovieFix() {
    if (g_cfg.movieFix) PatchMovieTimeFormat();
    void* old = PatchIatMovie(GetModuleHandleA(nullptr), "ole32.dll", "CoCreateInstance", (void*)MovieHookCoCreateInstance);
    if (old) g_realCoCreateInstance = (CoCreateInstanceFn)old;
}

void RendererNoteWindow(HWND hwnd) {
    if (!hwnd || g_window) return;   // first window wins
    g_window = hwnd;
    if (g_windowCb) { g_windowCb(hwnd); return; }
    LogOnce("nowindowcb", "renderer: no ASI window callback registered (SwatLastResortASI.asi missing?) - QoL features off");
}
