// Renderer API implementation (see qolapi.h). Thin wrappers over the
// backend (backend_d3d11.cpp) plus the window-callback dispatch the
// frontend uses instead of calling HooksInstall directly.
#include "api.h"
#include "qolapi.h"
#include "backend.h"
#include "frontend.h"
#include "hooks.h"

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
static void ApiGetMapping(double* scale, double* offX, double* offY) {
    be::Mapping m = be::GetMapping();
    *scale = m.scale; *offX = m.offX; *offY = m.offY;
}
static void ApiSetProjection(float fx, float fy, float cx, float cy) { be::SetProjection(fx, fy, cx, cy); }
static void ApiApplyAO() { be::ApplyAO(); }
static void ApiSetFlashlight(const float* pos, const float* col, float range, float inner, int on, const float* camPos, const float* basis9) {
    be::SetFlashlight(pos, col, range, inner, on != 0, camPos, basis9);
}
static void ApiLightmap32SetEnabled(int on) { FrontLightmap32SetEnabled(on != 0); }

static const QolRendererApi g_api = {
    1,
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
};

extern "C" {
__declspec(dllexport) const QolRendererApi* WINAPI Swat3d11GetRendererApi() { return &g_api; }
__declspec(dllexport) void WINAPI Swat3d11OnWindow(void (*fn)(HWND)) { ApiOnWindow(fn); }
}

void RendererNoteWindow(HWND hwnd) {
    if (!hwnd || g_window) return;   // first window wins (HooksInstall guards the same way)
    g_window = hwnd;
    if (g_windowCb) { g_windowCb(hwnd); return; }
    HooksInstall(hwnd);              // phase-1 fallback: QoL still lives in the renderer
}
