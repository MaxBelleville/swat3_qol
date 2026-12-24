// Renderer API shared with SWAT3QoL.asi (phase 1+). The ASI resolves
// Swat3d11GetRendererApi from ddraw.dll at InitializeASI time and calls
// through this table; every entry is a thin wrapper over the backend's
// be:: functions (backend.h) or the frontend's lightmap32 suspend.
// Bump `version` on any incompatible change to this struct.
#pragma once
#include <windows.h>
#include <stdint.h>

struct QolRendererApi {
    uint32_t version;   // 11 (v2: ready/getVirtualMode/getOutputSize; v3: effect-state + draw trace; v4: lm32 registry addrs; v5: beginScene callback; v6: tex32 registry addrs; v7: menu32 flip; v8: surface scan; v9: coloured overlay quad; v10: rotated overlay quad; v11: screen-blit callback + tex blit + backdrop)

    // Per-frame callback, invoked by the backend at present (before overlays
    // are composited). Replaces backend.h's be::SetPresentCallback.
    void (__cdecl *setPresentCallback)(void (*fn)());
    // Register for the game window (called immediately if already known).
    void (__cdecl *onWindow)(void (*fn)(HWND));
    HWND (__cdecl *window)();

    // Overlay texture plumbing (backend.h Tex*/Overlay*).
    void* (__cdecl *texCreate)(int w, int h, int mipmaps);
    void  (__cdecl *texUpload)(void* tex, const uint32_t* argb, int pitchBytes);
    void  (__cdecl *texDestroy)(void* tex);
    void  (__cdecl *overlayClear)();
    void  (__cdecl *overlayAdd)(void* tex, int x, int y, int w, int h);

    // Virtual->output mapping and the HUD-triggered post steps.
    void  (__cdecl *getMapping)(double* scale, double* offX, double* offY);
    void  (__cdecl *setProjection)(float fx, float fy, float cx, float cy);
    void  (__cdecl *applyAO)();
    void  (__cdecl *setFlashlight)(const float* pos, const float* col, float range, float inner, int on, const float* camPos, const float* basis9, int muzzle);
    // blmaps suspend/resume of the lightmap32 page flip (frontend.cpp).
    void  (__cdecl *lightmap32SetEnabled)(int on);
    // --- appended in v2 ---
    int   (__cdecl *ready)();   // backend device + swapchain exist
    void  (__cdecl *getVirtualMode)(int* w, int* h);
    void  (__cdecl *getOutputSize)(int* w, int* h);
    // --- appended in v3 ---
    int   (__cdecl *fxaaActiveNow)();
    int   (__cdecl *smaaActiveNow)();
    int   (__cdecl *bloomActiveNow)();
    void  (__cdecl *setDrawTrace)(int on);
    // --- appended in v4 --- lightmap32 page-registry addresses (defined in
    // the renderer's frontend.cpp; the ASI's converter caves read them).
    uint32_t (__cdecl *lm32BasesAddr)();
    uint32_t (__cdecl *lm32CountAddr)();
    uint32_t (__cdecl *lm32DstOnAddr)();
    // --- appended in v5 --- called by the frontend at BeginScene (3D scenes
    // only, never menus) before the scene draws: restores the ddraw-era
    // timing for flashlight/team-yield/keybind polling.
    void  (__cdecl *setBeginSceneCallback)(void (*fn)());
    // --- appended in v6 --- texture32 bases registry addresses (defined in
    // the renderer's frontend.cpp; tested by the ASI's texture converter
    // replacements to decide dword vs ushort writes per surface).
    uint32_t (__cdecl *tex32BasesAddr)();
    uint32_t (__cdecl *tex32CountAddr)();
    // --- appended in v7 --- flip a 16-bit surface to 8888 in place (frontend.cpp;
    // used by the ASI sprite loaders for Menu32Bit). Returns the new bits base or 0.
    uint32_t (__cdecl *menu32Flip)(uint32_t bitsAddr);
    // --- appended in v8 --- scan `block` (len bytes) for pointers to live frontend
    // surfaces; logs every match with its offset and returns the first matched
    // surface address (0 = none). Identity tool: maps exe texture objects to the
    // DDraw surfaces the renderer binds.
    uintptr_t (__cdecl *surfaceScan)(const void* block, int len);
    // --- appended in v9 --- overlay quad with a vertex colour (0xAARRGGBB, modulate
    // with the texture; the overlay pipe stays premultiplied-alpha).
    void  (__cdecl *overlayAddColor)(void* tex, int x, int y, int w, int h, uint32_t argb);
    // --- appended in v10 --- rotated overlay quad: (x,y,w,h) is the unrotated rect,
    // rotated around its centre by the unit vector (ca, sa) = (cos, sin) of the angle.
    void  (__cdecl *overlayAddQuad)(void* tex, int x, int y, int w, int h, float ca, float sa, uint32_t argb);
    // --- appended in v11 --- every frontend screen blit is offered to the ASI first
    // (src is the frontend surface, opaque; dst in game pixels). True = ASI drew instead.
    int   (__cdecl *onBlit)(void* src, int srcW, int srcH, const RECT* dst);
    void  (__cdecl *setBlitCallback)(int (__cdecl *fn)(void* src, int srcW, int srcH, const RECT* dst));
    // backend Blit at game pixels (the blit callback's way to draw instead of the game).
    void  (__cdecl *blitTex)(void* tex, int texW, int texH, const RECT* src, const RECT* dst, int blend);
    // This frame's backdrop picture behind the game's, at output pixels (redrawn main menu).
    void  (__cdecl *setBackdrop)(void* tex, float x, float y, float w, float h, int brightness);
};

// Resolved by the ASI via GetProcAddress; declared here for the renderer's
// own definitions (api.cpp adds dllexport). WINAPI so --kill-at strips the
// stdcall decoration to the plain export name.
#ifdef __cplusplus
extern "C" {
#endif
const QolRendererApi* WINAPI Swat3d11GetRendererApi();
void WINAPI Swat3d11OnWindow(void (*fn)(HWND));
#ifdef __cplusplus
}
#endif
