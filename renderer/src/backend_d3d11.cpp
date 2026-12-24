// Direct3D 11 backend. One vertex layout (DirectX 6 screen-space vertices), one vertex shader and
// one "uber" pixel shader that emulates the two texture stages, alpha test, specular and fog the
// game uses, driven by a constant buffer. Pipeline objects (blend, depth, raster, sampler states)
// are cached. The picture is rendered at output resolution into its own render target (optionally
// multisampled), then copied to the swap chain with black bars where the aspect ratio differs.
#define INITGUID
#include "backend.h"
#include "symbols.h"   // SwatEnginePtr (shared SWAT address registry)
#define D3DCOLORVALUE_DEFINED          // already defined by the Direct3D 6 headers
#include <d3d11.h>
#include <dxgi.h>
#include <d3dcompiler.h>
#include <math.h>
#include <stdio.h>
#include "shader_src.h"
#include "smaa_luts.h"
#include "shader_blob.h"
#include "lut.h"

namespace be {

struct Tex { ID3D11Texture2D* tex; ID3D11ShaderResourceView* srv; int w, h; bool mips; };

// ---- lock: the game thread and the window thread may both call in ------------------------------
static CritSec& Lk() { static CritSec* c = new CritSec(); return *c; }
#define LOCKED Guard _g(Lk())

// ---- device objects ---------------------------------------------------------------------------
static HWND g_hwnd;
static bool g_ready = false, g_initFailed = false;
static ID3D11Device* g_dev;
static ID3D11DeviceContext* g_ctx;
static IDXGISwapChain* g_swap;
static bool g_flipModel = false;
static ID3D11RenderTargetView* g_bbRTV;          // swap chain buffer
static int g_outW, g_outH;                       // swap chain size
static int g_msaa = 1;

static ID3D11Texture2D* g_rt;                    // the game's picture, at output scale
static ID3D11RenderTargetView* g_rtv;
static ID3D11Texture2D* g_rtResolve;             // non-MSAA copy (== g_rt without MSAA)
static ID3D11ShaderResourceView* g_rtSRV;
static ID3D11Texture2D* g_ds;
static ID3D11DepthStencilView* g_dsv;
static ID3D11Texture2D* g_staging;               // CPU read-back
static ID3D11Texture2D* g_uiTex;                 // native-fit UI target: depth-off HUD/menu draws land here, composited in Present after Tier2/grade - post effects stay scene-only
static ID3D11RenderTargetView* g_uiRTV;
static ID3D11ShaderResourceView* g_uiSRV;
static int g_uiW, g_uiH;
static int g_rtW, g_rtH;
static bool g_rtDirty = true;                    // MSAA target changed since the last resolve
static uint32_t g_gen = 0;                       // counts changes to the picture (for read-back caching)

static int g_vw = 640, g_vh = 480;               // the game's resolution
static double g_scale = 1, g_offX = 0, g_offY = 0;
static double g_fitScale = 1, g_fitOffX = 0, g_fitOffY = 0;   // virtual->output fit (present rect + input mapping); g_scale = fit * RenderScale (render-target space)

static ID3D11VertexShader* g_vs;
static ID3D11PixelShader* g_ps;
static ID3D11InputLayout* g_layout;
static ID3D11Buffer* g_cb;
static ID3D11Buffer* g_vb; static UINT g_vbSize, g_vbPos;
static ID3D11Buffer* g_ib; static UINT g_ibSize, g_ibPos;
static void (*g_presentCb)();

// ambient occlusion
static bool g_compiled;                          // shaders compiled here (the built-in ones have no distance output)
static bool g_aoOk;                              // everything for ambient occlusion is ready
static bool g_depthOk;                           // the distance buffer exists (AO or god rays)
static ID3D11Texture2D* g_lin; static ID3D11RenderTargetView* g_linRTV; static ID3D11ShaderResourceView* g_linSRV;
static ID3D11Texture2D* g_aoT; static ID3D11RenderTargetView* g_aoRTV; static ID3D11ShaderResourceView* g_aoSRV;
static int g_aoW, g_aoH;                             // AO target size (half resolution when AOHalfRes=1)
static ID3D11VertexShader* g_vsFull; static ID3D11PixelShader* g_psAO; static ID3D11PixelShader* g_psAOApply;
// Tier 2 scene post passes (compiled from shader_src.h when built-in shaders are off)
static ID3D11VertexShader* g_vsTier2;
static ID3D11PixelShader* g_psBright, *g_psBlurH, *g_psBlurV, *g_psDown, *g_psUp, *g_psFxaa;
static ID3D11Texture2D* g_bBrightTex, *g_bBlurATex, *g_bBlurBTex;
static ID3D11RenderTargetView* g_bBrightRTV, *g_bBlurARTV, *g_bBlurBRTV;
static ID3D11ShaderResourceView* g_bBrightSRV, *g_bBlurASRV, *g_bBlurBSRV;
// coarser bloom levels: [0] = blur accumulation, [1] = horizontal blur scratch
static ID3D11Texture2D* g_bL1Tex[2], *g_bL2Tex[2];
static ID3D11RenderTargetView* g_bL1RTV[2], *g_bL2RTV[2];
static ID3D11ShaderResourceView* g_bL1SRV[2], *g_bL2SRV[2];
static ID3D11Texture2D* g_fxTex;
static ID3D11RenderTargetView* g_fxRTV;
static ID3D11ShaderResourceView* g_fxSRV;
static int g_bloomW, g_bloomH, g_bloom1W, g_bloom1H, g_bloom2W, g_bloom2H;
// colour LUT for the present grading (created once; resolution independent)
static ID3D11Texture3D* g_lutTex;
static ID3D11ShaderResourceView* g_lutSRV;
static bool LutActive() { return g_lutSRV && g_cfg.lutStrength > 0; }
// SMAA (Tier 2 antialiasing): edge and blending-weight intermediates at render resolution,
// the area/search lookup tables, and one constant buffer with the inverse viewport size.
static ID3D11PixelShader *g_psSmaaEdge, *g_psSmaaBlend, *g_psSmaaNeighbor;
static ID3D11Texture2D *g_smaaEdgeTex, *g_smaaWeightTex, *g_smaaAreaTex, *g_smaaSearchTex;
static ID3D11RenderTargetView *g_smaaEdgeRTV, *g_smaaWeightRTV;
static ID3D11ShaderResourceView *g_smaaEdgeSRV, *g_smaaWeightSRV, *g_smaaAreaSRV, *g_smaaSearchSRV;
static ID3D11Buffer* g_smaaCB;
static bool g_fxActive = false;   // in-mission only (set per BeginScene from frontend); Tier1/2 effects gate on this
// One-frame draw sequence trace (qol_drawtrace): compact runs of draw state, written to
// qoldrawtrace.txt in the game folder. Used to locate the opaque/transparent split.
static bool g_traceDraws;
static char g_traceBuf[262144];
static int g_traceLen;
static char g_traceLast[160];
static int g_traceRuns;
void SetDrawTrace(bool on) { g_traceDraws = on; g_traceLen = 0; g_traceRuns = 0; g_traceLast[0] = 0; if (on) Log("draw trace: recording the next frame"); }
void SetEffectsActive(bool on) { g_fxActive = on; }
static bool FxaaActive() { return g_fxActive && g_cfg.fxaa && g_vsTier2 && g_psFxaa && g_fxRTV && g_cfg.renderScale >= 100; }
static bool BloomActive() { return g_fxActive && g_cfg.bloom && g_vsTier2 && g_psBright && g_psBlurH && g_psBlurV && g_psDown && g_psUp && g_bBlurBRTV && g_bL1RTV[1] && g_bL2RTV[0]; }
static bool SmaaActive() { return g_fxActive && g_cfg.smaa && g_vsTier2 && g_psSmaaEdge && g_psSmaaBlend && g_psSmaaNeighbor && g_smaaEdgeRTV && g_smaaWeightRTV && g_smaaAreaSRV && g_smaaSearchSRV && g_fxRTV && g_cfg.renderScale >= 100; }
bool BloomActiveNow() { return BloomActive(); }
bool FxaaActiveNow() { return FxaaActive(); }
bool SmaaActiveNow() { return SmaaActive(); }
static ID3D11Buffer* g_aoCB;
static bool g_aoDone, g_aoDepth;                 // this frame: applied / some solid 3D drawn
static bool g_aoCovered;                         // this frame: a see-through layer over the whole screen (flashbang)
static float g_proj[4];                          // focal x, y, centre x, y in game pixels (0 = unknown)

// player flashlight (per-pixel term; set per frame from the game's light object)
static float g_flPos[3], g_flCol[3], g_flRange, g_flInner;   // inner = startrange (+0x58), 0 for the player flashlight
static bool g_flOn;
static bool g_flMuzzle;   // current light is the one-frame muzzle light: lightmap path only (see shader)
static float g_flCam[3], g_flBasis[9];           // camera world pos + columns of the inverse view matrix (see qol.cpp)

struct Vtx { float x, y, z, w; uint32_t dif, spec; float u0, v0, u1, v1; float ft[3]; };

// ---- Direct3D 6 state as the game set it -------------------------------------------------------
struct Stage {
    uint32_t colorop = D3DTOP_DISABLE, carg1 = D3DTA_TEXTURE, carg2 = D3DTA_CURRENT;
    uint32_t alphaop = D3DTOP_DISABLE, aarg1 = D3DTA_TEXTURE, aarg2 = D3DTA_CURRENT;
    uint32_t texcoord = 0, addrU = D3DTADDRESS_WRAP, addrV = D3DTADDRESS_WRAP;
    uint32_t mag = D3DTFG_POINT, min = D3DTFN_POINT, mip = D3DTFP_NONE;
    Tex* tex = nullptr; bool keyed = false;
};
struct GameState {
    uint32_t zenable = 1, zwrite = 1, zfunc = D3DCMP_LESSEQUAL;
    uint32_t blend = 0, src = D3DBLEND_ONE, dst = D3DBLEND_ZERO;
    uint32_t atest = 0, afunc = D3DCMP_ALWAYS, aref = 0;
    uint32_t colorkey = 0, cull = D3DCULL_CCW, fill = D3DFILL_SOLID, zbias = 0;
    uint32_t fog = 0, fogmode = 0, fogcolor = 0; float fogstart = 0, fogend = 1, fogdensity = 1;
    uint32_t specular = 0, tfactor = 0xffffffff;
    Stage st[2];
    int vpX = 0, vpY = 0, vpW = 640, vpH = 480;
};
static GameState g_gs;

// ---- pipeline description and caches ------------------------------------------------------------
struct CB {                                       // must match cbuffer Frame in shader_src.h
    float vp[4], fogColor[4], fogParams[4], tfactor[4];
    int s0[4], s0b[4], s1[4], s1b[4], misc[4];
    float tex[4];
    float flPos[4], flCol[4], flCam[4], flR[4], flU[4], flF[4], flProj[4];
    float grade[4];
    float tone[4];
    float lm[4];
    float post[4];
    float lut[4];
};
struct Smp { uint8_t addrU, addrV, filter, aniso; float bias; };   // filter: 0 point, 1 linear, 2 linear+mips, 3 aniso
struct Pipe {
    uint8_t blend, src, dst, zenable, zwrite, zfunc, cull, fill, uiAlpha; int bias;
    Smp smp[2];
    CB cb;
    ID3D11ShaderResourceView* srv[3];
};

template <class K, class V> struct Cache {
    struct E { K k; V* v; }; Vec<E> e;
    V* find(const K& k) { for (auto& x : e) if (!memcmp(&x.k, &k, sizeof(K))) return x.v; return nullptr; }
    void add(const K& k, V* v) { e.push({k, v}); }
    void clear() { for (auto& x : e) x.v->Release(); e.clear(); }
};
struct BlendKey { uint8_t on, src, dst, premul; };   // premul: 1 = premultiplied overlay, 2 = opaque AO distance, 4 = transparent AO distance
struct DepthKey { uint8_t en, write, func, pad; };
struct RastKey { uint8_t cull, fill, pad[2]; int bias; };
static Cache<BlendKey, ID3D11BlendState> g_blendCache;
static Cache<DepthKey, ID3D11DepthStencilState> g_depthCache;
static Cache<RastKey, ID3D11RasterizerState> g_rastCache;
static Cache<Smp, ID3D11SamplerState> g_smpCache;
static CB g_lastCB; static bool g_cbValid = false;

static D3D11_BLEND MapBlend(uint32_t b, bool alpha) {
    switch (b) {
    case D3DBLEND_ZERO: return D3D11_BLEND_ZERO;
    case D3DBLEND_ONE: return D3D11_BLEND_ONE;
    case D3DBLEND_SRCCOLOR: return alpha ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_SRC_COLOR;
    case D3DBLEND_INVSRCCOLOR: return alpha ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_INV_SRC_COLOR;
    case D3DBLEND_SRCALPHA: return D3D11_BLEND_SRC_ALPHA;
    case D3DBLEND_INVSRCALPHA: return D3D11_BLEND_INV_SRC_ALPHA;
    case D3DBLEND_DESTALPHA: return D3D11_BLEND_DEST_ALPHA;
    case D3DBLEND_INVDESTALPHA: return D3D11_BLEND_INV_DEST_ALPHA;
    case D3DBLEND_DESTCOLOR: return alpha ? D3D11_BLEND_DEST_ALPHA : D3D11_BLEND_DEST_COLOR;
    case D3DBLEND_INVDESTCOLOR: return alpha ? D3D11_BLEND_INV_DEST_ALPHA : D3D11_BLEND_INV_DEST_COLOR;
    case D3DBLEND_SRCALPHASAT: return alpha ? D3D11_BLEND_ONE : D3D11_BLEND_SRC_ALPHA_SAT;
    default: return D3D11_BLEND_ONE;
    }
}

static ID3D11BlendState* GetBlend(BlendKey k) {
    if (ID3D11BlendState* s = g_blendCache.find(k)) return s;
    D3D11_BLEND_DESC d = {};
    D3D11_RENDER_TARGET_BLEND_DESC& r = d.RenderTarget[0];
    r.BlendEnable = k.on;
    uint32_t src = k.src, dst = k.dst;
    if (src == D3DBLEND_BOTHSRCALPHA) { src = D3DBLEND_SRCALPHA; dst = D3DBLEND_INVSRCALPHA; }
    if (src == D3DBLEND_BOTHINVSRCALPHA) { src = D3DBLEND_INVSRCALPHA; dst = D3DBLEND_SRCALPHA; }
    if (k.premul == 1) { r.SrcBlend = D3D11_BLEND_ONE; r.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; }
    else { r.SrcBlend = MapBlend(src, false); r.DestBlend = MapBlend(dst, false); }
    r.BlendOp = D3D11_BLEND_OP_ADD;
    r.SrcBlendAlpha = D3D11_BLEND_ONE; r.DestBlendAlpha = D3D11_BLEND_ZERO; r.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    // destination alpha stays 1 (the game never reads it back; 1999 cards had no alpha in 16-bit);
    // premul 3 (UI pass) also writes alpha - the composite needs it as coverage
    r.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE |
        (k.premul == 3 ? D3D11_COLOR_WRITE_ENABLE_ALPHA : 0);
    // second target (distance, for ambient occlusion): only solid 3D drawing writes it
    d.IndependentBlendEnable = TRUE;
    d.RenderTarget[1].RenderTargetWriteMask = (k.premul == 2 || k.premul == 4) ? D3D11_COLOR_WRITE_ENABLE_RED : 0;
    ID3D11BlendState* s = nullptr;
    if (FAILED(g_dev->CreateBlendState(&d, &s))) { LogOnce("blendfail", "CreateBlendState failed (src %u dst %u)", k.src, k.dst); return nullptr; }
    g_blendCache.add(k, s);
    return s;
}
static ID3D11DepthStencilState* GetDepth(DepthKey k) {
    if (ID3D11DepthStencilState* s = g_depthCache.find(k)) return s;
    D3D11_DEPTH_STENCIL_DESC d = {};
    d.DepthEnable = k.en || k.write;
    d.DepthWriteMask = k.write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    d.DepthFunc = k.en ? (D3D11_COMPARISON_FUNC)(k.func >= 1 && k.func <= 8 ? k.func : D3D11_COMPARISON_LESS_EQUAL) : D3D11_COMPARISON_ALWAYS;
    ID3D11DepthStencilState* s = nullptr;
    if (FAILED(g_dev->CreateDepthStencilState(&d, &s))) { LogOnce("depthfail", "CreateDepthStencilState failed"); return nullptr; }
    g_depthCache.add(k, s);
    return s;
}
static ID3D11RasterizerState* GetRast(RastKey k) {
    if (ID3D11RasterizerState* s = g_rastCache.find(k)) return s;
    D3D11_RASTERIZER_DESC d = {};
    d.FillMode = k.fill == D3DFILL_WIREFRAME || k.fill == D3DFILL_POINT ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
    d.CullMode = k.cull == D3DCULL_CW ? D3D11_CULL_FRONT : k.cull == D3DCULL_CCW ? D3D11_CULL_BACK : D3D11_CULL_NONE;
    d.FrontCounterClockwise = FALSE;
    d.DepthBias = k.bias;
    d.DepthClipEnable = FALSE;            // see the vertex shader: the game draws some mirror geometry beyond z = 1
    d.MultisampleEnable = g_msaa > 1;
    ID3D11RasterizerState* s = nullptr;
    if (FAILED(g_dev->CreateRasterizerState(&d, &s))) { LogOnce("rastfail", "CreateRasterizerState failed"); return nullptr; }
    g_rastCache.add(k, s);
    return s;
}
static ID3D11SamplerState* GetSampler(Smp k) {
    if (ID3D11SamplerState* s = g_smpCache.find(k)) return s;
    D3D11_SAMPLER_DESC d = {};
    d.Filter = k.filter == 0 ? D3D11_FILTER_MIN_MAG_MIP_POINT : k.filter == 1 ? D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT
             : k.filter == 2 ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_ANISOTROPIC;
    auto addr = [](uint8_t a) { return a >= 1 && a <= 4 ? (D3D11_TEXTURE_ADDRESS_MODE)a : D3D11_TEXTURE_ADDRESS_WRAP; };
    d.AddressU = addr(k.addrU); d.AddressV = addr(k.addrV); d.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    d.MaxAnisotropy = k.filter == 3 ? k.aniso : 1;
    d.MipLODBias = k.bias;   // per-class bias (small textures / lightmaps can differ from the global)
    d.ComparisonFunc = D3D11_COMPARISON_NEVER;
    d.MinLOD = 0; d.MaxLOD = g_cfg.forceMip0 ? 0 : (k.filter >= 2 ? D3D11_FLOAT32_MAX : 0);
    ID3D11SamplerState* s = nullptr;
    if (FAILED(g_dev->CreateSamplerState(&d, &s))) { LogOnce("smpfail", "CreateSamplerState failed"); return nullptr; }
    g_smpCache.add(k, s);
    return s;
}

static void ApplyViewport(double x, double y, double w, double h) {
    D3D11_VIEWPORT v;
    v.TopLeftX = (float)(x * g_scale); v.TopLeftY = (float)(y * g_scale);
    v.Width = (float)(w * g_scale); v.Height = (float)(h * g_scale);
    v.MinDepth = 0; v.MaxDepth = 1;
    g_ctx->RSSetViewports(1, &v);
}

// Which AO distance buffer this draw writes: 2 = opaque-class, 4 = transparent-class
// (both replace-write the distance target; the class only records how the draw was tagged),
// 3 = UI, 0 = none. Shared with the draw trace. The game gives us no draw-group tag, so
// classification is by draw state, in order:
//   - depth-tested (zenable/zwrite set, func not ALWAYS): fills, clears and other
//     always-pass quads never count - their distance would corrupt the buffer.
//   - opaque-class: replace blending (blend off, or ONE/ZERO) with a depth test, or any
//     alpha-tested/colour-keyed draw (the shader discard keeps holes out of both targets).
//     Depth-write is NOT required: opaque meshes outside the solid group (zwrite off, or
//     zwrite-only which GetDepth tests LESS_EQUAL) count too, still depth-tested against
//     nearer geometry.
//   - transparent-class: remaining alpha-blended world draws (doors, glass), only when
//     AOTransparentDepth is on. Additive glows/flashes stay out (square-hole hazard).
static uint8_t AODistanceClass(const Pipe& p, bool* linOut) {
    uint8_t cls = 0;
    if (p.uiAlpha) cls = 3;
    else {
        bool ztest = (p.zenable || p.zwrite) && p.zfunc != D3DCMP_ALWAYS;
        bool replace = !p.blend || (p.src == D3DBLEND_ONE && p.dst == D3DBLEND_ZERO);
        bool alphaTested = p.cb.misc[0] != 0;
        bool additive = p.src == D3DBLEND_ONE && p.dst == D3DBLEND_ONE;
        bool alphaStyle = (p.src == D3DBLEND_SRCALPHA && p.dst == D3DBLEND_INVSRCALPHA) ||
                          (p.src == D3DBLEND_ONE && p.dst == D3DBLEND_INVSRCALPHA);
        if (ztest && p.fill != D3DFILL_WIREFRAME && (replace || alphaTested)) cls = 2;
        else if (ztest && p.fill != D3DFILL_WIREFRAME && !additive && alphaStyle && g_cfg.aoTransparentDepth) cls = 4;
    }
    if (linOut) *linOut = g_depthOk && (cls == 2 || cls == 4);   // the distance buffer got content
    return cls;
}

// Skip redundant state binds between consecutive draws: the game submits many
// small primitives with identical state. Reset once per frame (BeginScene),
// because the AO/present passes set some states directly at the end of a frame.
struct DrawStateCache {
    bool haveBk = false, haveDk = false, haveRk = false;
    BlendKey bk; DepthKey dk; RastKey rk;
    ID3D11SamplerState* smp[2] = {};
    ID3D11ShaderResourceView* srv[3] = {};
};
static DrawStateCache g_dsc;
static void ResetDrawStateCache() { g_dsc = DrawStateCache(); }

static void Apply(const Pipe& p) {
    bool lin = false;
    uint8_t pm = AODistanceClass(p, &lin);
    if (lin) g_aoDepth = true;
    BlendKey bk = {p.blend, p.src, p.dst, pm};
    if (g_cfg.debug && p.zenable && pm != 2) {   // identify non-opaque-class 3D draw states (once each)
        static uint32_t seen[64]; static int nSeen;
        uint32_t key = ((uint32_t)pm << 28) | ((uint32_t)p.src << 20) | ((uint32_t)p.dst << 12) |
                       ((uint32_t)p.cull << 8) | ((uint32_t)p.blend << 4) | (uint32_t)p.zwrite;
        bool dup = false;
        for (int i = 0; i < nSeen; i++) if (seen[i] == key) { dup = true; break; }
        if (!dup && nSeen < 64) {
            seen[nSeen++] = key;
            Log("ao transparent draw: src %d dst %d blend %d cull %d zw %d -> ao premul %d",
                p.src, p.dst, p.blend, p.cull, p.zwrite, pm);
        }
    }
    if (!g_dsc.haveBk || memcmp(&g_dsc.bk, &bk, sizeof(bk))) {
        g_ctx->OMSetBlendState(GetBlend(bk), nullptr, 0xffffffff);
        g_dsc.bk = bk; g_dsc.haveBk = true;
    }
    DepthKey dk = {p.zenable, p.zwrite, p.zfunc, 0};
    if (!g_dsc.haveDk || memcmp(&g_dsc.dk, &dk, sizeof(dk))) {
        g_ctx->OMSetDepthStencilState(GetDepth(dk), 0);
        g_dsc.dk = dk; g_dsc.haveDk = true;
    }
    RastKey rk = {p.cull, p.fill, {0, 0}, p.bias};
    if (!g_dsc.haveRk || memcmp(&g_dsc.rk, &rk, sizeof(rk))) {
        g_ctx->RSSetState(GetRast(rk));
        g_dsc.rk = rk; g_dsc.haveRk = true;
    }
    ID3D11SamplerState* ss[2] = {GetSampler(p.smp[0]), GetSampler(p.smp[1])};
    if (ss[0] != g_dsc.smp[0] || ss[1] != g_dsc.smp[1]) {
        g_ctx->PSSetSamplers(0, 2, ss);
        g_dsc.smp[0] = ss[0]; g_dsc.smp[1] = ss[1];
    }
    if (p.srv[0] != g_dsc.srv[0] || p.srv[1] != g_dsc.srv[1] || p.srv[2] != g_dsc.srv[2]) {
        g_ctx->PSSetShaderResources(0, 3, p.srv);
        g_dsc.srv[0] = p.srv[0]; g_dsc.srv[1] = p.srv[1]; g_dsc.srv[2] = p.srv[2];
    }
    if (!g_cbValid || memcmp(&g_lastCB, &p.cb, sizeof(CB))) {
        g_ctx->UpdateSubresource(g_cb, 0, nullptr, &p.cb, 0, 0);
        g_lastCB = p.cb; g_cbValid = true;
    }
}

static ID3D11ShaderResourceView* g_white;          // 1x1 opaque white for stages without a texture

static Smp StageSampler(const Stage& s, int stageIdx) {
    Smp k = {};
    k.addrU = (uint8_t)s.addrU; k.addrV = (uint8_t)s.addrV;
    // per-class LOD bias: lightmaps (stage 1) and small stage-0 textures (decals, sprites -
    // the ones that visibly smear at distance) can sharpen independently of the global bias
    k.bias = g_cfg.mipBias;
    if (stageIdx == 1) k.bias = g_cfg.mipBiasLightmap;
    else if (s.tex && (s.tex->w > s.tex->h ? s.tex->w : s.tex->h) <= 128) k.bias = g_cfg.mipBiasSmall;
    bool linear = s.mag != D3DTFG_POINT || s.min != D3DTFN_POINT;
    bool mips = s.tex && s.tex->mips && (s.mip != D3DTFP_NONE || g_cfg.mipmaps);
    k.filter = g_cfg.forcePoint ? 0 : (!linear ? 0 : mips ? 2 : 1);   // ForcePointFilter: nearest, no averaging at all
    if (!g_cfg.forcePoint && linear && mips && g_cfg.anisotropy > 1) { k.filter = 3; k.aniso = (uint8_t)g_cfg.anisotropy; }
    return k;
}

// The game's 3D state as a pipeline
static void GamePipe(Pipe& p) {    const GameState& g = g_gs;
    memset(&p, 0, sizeof(p));
    p.blend = (uint8_t)g.blend; p.src = (uint8_t)g.src; p.dst = (uint8_t)g.dst;
    p.zenable = (uint8_t)(g.zenable != 0); p.zwrite = (uint8_t)(g.zwrite != 0); p.zfunc = (uint8_t)g.zfunc;
    p.cull = (uint8_t)g.cull; p.fill = (uint8_t)g.fill;
    p.bias = -(int)(g.zbias * 336);
    CB& c = p.cb;
    c.vp[0] = (float)g.vpX; c.vp[1] = (float)g.vpY; c.vp[2] = (float)g.vpW; c.vp[3] = (float)g.vpH;
    c.fogColor[0] = ((g.fogcolor >> 16) & 255) / 255.f; c.fogColor[1] = ((g.fogcolor >> 8) & 255) / 255.f;
    c.fogColor[2] = (g.fogcolor & 255) / 255.f; c.fogColor[3] = 1;
    c.fogParams[0] = g.fogstart; c.fogParams[1] = g.fogend; c.fogParams[2] = g.fogdensity;
    c.tfactor[0] = ((g.tfactor >> 16) & 255) / 255.f; c.tfactor[1] = ((g.tfactor >> 8) & 255) / 255.f;
    c.tfactor[2] = (g.tfactor & 255) / 255.f; c.tfactor[3] = (g.tfactor >> 24) / 255.f;
    int* sa[2] = {c.s0, c.s1}; int* sb[2] = {c.s0b, c.s1b};
    bool keyedTex = false;
    for (int i = 0; i < 2; i++) {
        const Stage& s = g.st[i];
        uint32_t a[4] = {s.colorop, s.carg1, s.carg2, s.alphaop};
        uint32_t b[2] = {s.aarg1, s.aarg2};
        if (!s.tex) {
            // A stage without a texture reads opaque white, except that an alpha op that only
            // SELECTS the texture takes the diffuse alpha instead (how the 1999 drivers behaved).
            if (a[3] == D3DTOP_SELECTARG1 && (b[0] & 15) == D3DTA_TEXTURE) b[0] = (b[0] & ~15u) | D3DTA_DIFFUSE;
            if (a[3] == D3DTOP_SELECTARG2 && (b[1] & 15) == D3DTA_TEXTURE) b[1] = (b[1] & ~15u) | D3DTA_DIFFUSE;
        }
        sa[i][0] = (int)a[0]; sa[i][1] = (int)a[1]; sa[i][2] = (int)a[2]; sa[i][3] = (int)a[3];
        sb[i][0] = (int)b[0]; sb[i][1] = (int)b[1]; sb[i][2] = (int)(s.texcoord & 0xffff); sb[i][3] = 0;
        p.srv[i] = s.tex ? s.tex->srv : g_white;
        p.smp[i] = StageSampler(s, i);
        if (s.tex && s.keyed && (i == 0 || s.colorop != D3DTOP_DISABLE)) keyedTex = true;
    }
    if (g.st[0].colorop == D3DTOP_DISABLE) c.s1[0] = D3DTOP_DISABLE;
    if (g_cfg.argNoMultitex) { c.s1[0] = D3DTOP_DISABLE; c.s1[3] = D3DTOP_DISABLE; }   // -nomultitex: no stage-1 multiply at all
    // Lightmap (stage 1, modulated in): always sample it smoothly and clamped. Point
    // filtering shows the raw luxel grid, and wrapping bleeds across lightmap page borders.
    bool stage1Lightmap = g.st[1].tex && (g.st[1].colorop == 4 || g.st[1].colorop == 5 || g.st[1].colorop == 6);
    if (stage1Lightmap) {
        if (g_cfg.lightmapFilter) {
            p.smp[1].filter = g.st[1].tex->mips ? 3 : 1;   // aniso when mipmapped, else plain linear
            p.smp[1].aniso = (uint8_t)g_cfg.anisotropy;
            p.smp[1].addrU = p.smp[1].addrV = 3;          // clamp
        }
        c.tone[2] = g_cfg.lightmapSmooth ? 1.f : 0.f; // bicubic upsample of the lightmap in the shader
        c.tone[3] = g_cfg.lightmapBlur / 100.f;       // gaussian soften of the lightmap in the shader
        c.lm[0] = g_cfg.lightmapTonemap / 100.f;      // filmic curve on the lightmap product (lifts dark areas)
        c.lm[1] = g_cfg.lightmapDeband ? 1.f : 0.f;   // ordered deband noise scaled by the local lightmap step
        c.lm[2] = g_cfg.fogScale / 100.f;             // fog amount scale (1 = the game's fog, 0 = none)
    }
    // alpha test; colour keying (texels with the key are not drawn) works like an alpha test
    int af = g.atest ? (int)g.afunc : 0; float ref = (g.aref & 255) / 255.f;
    if (g.colorkey && keyedTex && (af == 0 || af == D3DCMP_ALWAYS)) { af = D3DCMP_GREATER; ref = 0.5f; }   // half: filtered edges stay clean
    if (af == D3DCMP_ALWAYS) af = 0;
    c.fogParams[3] = ref;
    c.misc[0] = af;
    c.misc[1] = !g.fog ? 0 : g.fogmode == D3DFOG_NONE ? 1 : g.fogmode == D3DFOG_EXP ? 2 : g.fogmode == D3DFOG_EXP2 ? 3 : 4;
    c.misc[2] = (g.specular ? 1 : 0) | (g_cfg.argMonoLMaps ? 1024 : 0);   // bit 1024: -monolmaps (monochrome lightmaps in PSMain)
    // flashlight: only on solid 3D draws (depth-tested, opaque), never on 2D/overlay pipes;
    // a debug view (flashlightView > 0) runs on every game draw so a gated-off pipe shows up as a blank view
    c.misc[3] = g_cfg.flashlightView;
    // Sharp-bilinear only where stage 0 is certainly the diffuse texture: stage 1 carries the
    // lightmap modulated in (same test the flashlight uses). Otherwise stage 0 could be the
    // lightmap itself and sharpening would make its shadow gradients blocky.
    c.tex[0] = (g_cfg.sharpBilinear && g.zenable && stage1Lightmap) ? g_cfg.sharpBilinearCap : 0.f;
    c.tex[2] = (g_cfg.sharpTexture && g.zenable) ? g_cfg.sharpTextureStrength / 100.f : 0.f;
    c.flPos[0] = g_flPos[0]; c.flPos[1] = g_flPos[1]; c.flPos[2] = g_flPos[2]; c.flPos[3] = g_flRange;
    c.flCol[0] = g_flCol[0]; c.flCol[1] = g_flCol[1]; c.flCol[2] = g_flCol[2];
    c.flCol[3] = (g_flOn && g_compiled && (g_cfg.flashlightView > 0 || (g.zenable && g.zwrite && !g.blend))) ? (g_flMuzzle ? 2.f : 1.f) : 0.f;
    c.flCam[0] = g_flCam[0]; c.flCam[1] = g_flCam[1]; c.flCam[2] = g_flCam[2]; c.flCam[3] = g_flInner;
    for (int i = 0; i < 3; i++) { c.flR[i] = g_flBasis[i]; c.flU[i] = g_flBasis[3 + i]; c.flF[i] = g_flBasis[6 + i]; }
    // flR.w: this draw carries its lighting in a stage-1 (lightmap) texture modulated in,
    // so the game's dynamic term sits on the lightmap texel grid, not in the diffuse
    c.flR[3] = (g.st[1].tex && (g.st[1].colorop == 4 || g.st[1].colorop == 5 || g.st[1].colorop == 6)) ? 1.f : 0.f;
    c.flU[3] = c.flF[3] = 0;
    c.flProj[0] = g_proj[0]; c.flProj[1] = g_proj[1]; c.flProj[2] = g_proj[2]; c.flProj[3] = g_proj[3];
}

// One-frame draw sequence trace (qol_drawtrace): appends a line whenever the draw state tuple
// changes, so the opaque/transparent pass structure shows up as a handful of runs.
static void TraceDraw(const Pipe& p, const Vtx* v, UINT nv) {
    if (!g_traceDraws || g_traceLen > (int)sizeof(g_traceBuf) - 200) return;
    float wmin = 1e9f, wmax = -1e9f, xmin = 1e9f, xmax = -1e9f, ymin = 1e9f, ymax = -1e9f;
    int damin = 255, damax = 0;
    for (UINT i = 0; i < nv && i < 4096; i++) {
        float ww = v[i].w > 1e-6f ? 1.f / v[i].w : 1e9f;
        if (ww < wmin) wmin = ww;
        if (ww > wmax) wmax = ww;
        if (v[i].x < xmin) xmin = v[i].x;
        if (v[i].x > xmax) xmax = v[i].x;
        if (v[i].y < ymin) ymin = v[i].y;
        if (v[i].y > ymax) ymax = v[i].y;
        int da = (int)((v[i].dif >> 24) & 255);
        if (da < damin) damin = da;
        if (da > damax) damax = da;
    }
    char line[300];
    Tex* tx = g_gs.st[0].tex;
    uint8_t ao = AODistanceClass(p, nullptr);
    _snprintf(line, sizeof(line), "blend %u src %u dst %u zw %u ze %u cull %u ao %u tex %dx%d s0 %d s1 %d da %d..%d w %.1f..%.1f xy %.0f..%.0f x %.0f..%.0f",
              p.blend, p.src, p.dst, p.zwrite, p.zenable, p.cull, ao, tx ? tx->w : 0, tx ? tx->h : 0,
              p.cb.s0[0], p.cb.s1[0], damin, damax, wmin, wmax, xmin, xmax, ymin, ymax);
    if (!strcmp(line, g_traceLast)) return;
    lstrcpynA(g_traceLast, line, sizeof(g_traceLast));
    g_traceRuns++;
    g_traceLen += _snprintf(g_traceBuf + g_traceLen, sizeof(g_traceBuf) - g_traceLen, "%4d  %s  verts %u\n", g_traceRuns, line, nv);
}
static void FlushDrawTrace() {
    if (!g_traceDraws) return;
    g_traceDraws = false;
    char path[MAX_PATH];
    _snprintf(path, sizeof(path), "%sqoldrawtrace.txt", g_dir);
    FILE* f = fopen(path, "w");
    if (f) { fwrite(g_traceBuf, 1, g_traceLen, f); fclose(f); Log("draw trace: %d runs written to %s", g_traceRuns, path); }
    else Log("draw trace: cannot write %s", path);
}

// Plain 2D drawing (blits, fills): texture or diffuse colour, no depth
static void Pipe2D(Pipe& p, Tex* t, bool blend, bool keyed, bool smooth) {
    memset(&p, 0, sizeof(p));
    p.blend = blend; p.src = D3DBLEND_SRCALPHA; p.dst = D3DBLEND_INVSRCALPHA;
    p.zfunc = D3DCMP_ALWAYS; p.cull = D3DCULL_NONE; p.fill = D3DFILL_SOLID;
    CB& c = p.cb;
    c.vp[0] = 0; c.vp[1] = 0; c.vp[2] = (float)g_vw; c.vp[3] = (float)g_vh;
    c.tfactor[0] = c.tfactor[1] = c.tfactor[2] = c.tfactor[3] = 1;
    int arg = t ? D3DTA_TEXTURE : D3DTA_DIFFUSE;
    c.s0[0] = t ? D3DTOP_MODULATE : D3DTOP_SELECTARG1; c.s0[1] = arg; c.s0[2] = D3DTA_DIFFUSE;
    c.s0[3] = t ? D3DTOP_MODULATE : D3DTOP_SELECTARG1; c.s0b[0] = arg; c.s0b[1] = D3DTA_DIFFUSE;
    c.s1[0] = D3DTOP_DISABLE; c.s1[3] = D3DTOP_DISABLE; c.s1b[2] = 1;
    c.misc[0] = keyed ? D3DCMP_GREATER : 0; c.fogParams[3] = 0;
    p.srv[0] = t ? t->srv : g_white; p.srv[1] = g_white;
    p.smp[0].addrU = p.smp[0].addrV = D3DTADDRESS_CLAMP; p.smp[0].filter = smooth ? 1 : 0;
    p.smp[0].bias = g_cfg.mipBias;   // 2D/present pipes keep the global bias (only game stages get per-class)
    p.smp[1] = p.smp[0];
}

// ---- geometry upload ---------------------------------------------------------------------------
static bool EnsureVB(UINT bytes) {
    if (g_vb && g_vbSize >= bytes) return true;
    if (g_vb) g_vb->Release();
    g_vbSize = 1 << 20; while (g_vbSize < bytes) g_vbSize *= 2;
    D3D11_BUFFER_DESC d = {g_vbSize, D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
    g_vbPos = g_vbSize;
    if (FAILED(g_dev->CreateBuffer(&d, nullptr, &g_vb))) { g_vb = nullptr; Log("geometry buffers failed"); return false; }
    return true;
}
static bool EnsureIB(UINT bytes) {
    if (g_ib && g_ibSize >= bytes) return true;
    if (g_ib) g_ib->Release();
    g_ibSize = 1 << 18; while (g_ibSize < bytes) g_ibSize *= 2;
    D3D11_BUFFER_DESC d = {g_ibSize, D3D11_USAGE_DYNAMIC, D3D11_BIND_INDEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
    g_ibPos = g_ibSize;
    if (FAILED(g_dev->CreateBuffer(&d, nullptr, &g_ib))) { g_ib = nullptr; Log("geometry buffers failed"); return false; }
    return true;
}
// Copies vertices into the ring buffer; returns the first vertex index or -1
static int PushVerts(const Vtx* v, UINT n) {
    UINT bytes = n * sizeof(Vtx);
    if (!EnsureVB(bytes)) return -1;
    D3D11_MAP mode = D3D11_MAP_WRITE_NO_OVERWRITE;
    if (g_vbPos + bytes > g_vbSize) { g_vbPos = 0; mode = D3D11_MAP_WRITE_DISCARD; }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(g_ctx->Map(g_vb, 0, mode, 0, &m))) return -1;
    memcpy((uint8_t*)m.pData + g_vbPos, v, bytes);
    g_ctx->Unmap(g_vb, 0);
    int first = (int)(g_vbPos / sizeof(Vtx));
    g_vbPos += bytes;
    g_vbPos = (g_vbPos + sizeof(Vtx) - 1) / sizeof(Vtx) * sizeof(Vtx);
    return first;
}
static int PushIndices(const uint16_t* idx, UINT n) {
    UINT bytes = n * 2;
    if (!EnsureIB(bytes + 4)) return -1;
    D3D11_MAP mode = D3D11_MAP_WRITE_NO_OVERWRITE;
    if (g_ibPos + bytes > g_ibSize) { g_ibPos = 0; mode = D3D11_MAP_WRITE_DISCARD; }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(g_ctx->Map(g_ib, 0, mode, 0, &m))) return -1;
    memcpy((uint8_t*)m.pData + g_ibPos, idx, bytes);
    g_ctx->Unmap(g_ib, 0);
    int first = (int)(g_ibPos / 2);
    g_ibPos += (bytes + 3) & ~3u;
    return first;
}

// DirectX 6 flexible vertex format -> our vertex
static Vec<Vtx> g_conv;
static const Vtx* ConvertVerts(uint32_t fvf, const void* src, uint32_t n) {
    g_conv.resize((int)n);
    const uint8_t* p = (const uint8_t*)src;
    uint32_t pos = fvf & D3DFVF_POSITION_MASK;
    int posFloats = pos == D3DFVF_XYZRHW ? 4 : pos == D3DFVF_XYZ ? 3 : pos == D3DFVF_XYZB1 ? 4 : pos == D3DFVF_XYZB2 ? 5
                  : pos == D3DFVF_XYZB3 ? 6 : pos == D3DFVF_XYZB4 ? 7 : pos == D3DFVF_XYZB5 ? 8 : 3;
    if (pos != D3DFVF_XYZRHW) LogOnce("fvf_nonTL", "note: non-pretransformed vertex format %08x drawn as screen coordinates", fvf);
    int ntex = (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
    int stride = posFloats * 4 + ((fvf & D3DFVF_NORMAL) ? 12 : 0) + ((fvf & D3DFVF_RESERVED1) ? 4 : 0)
               + ((fvf & D3DFVF_DIFFUSE) ? 4 : 0) + ((fvf & D3DFVF_SPECULAR) ? 4 : 0) + ntex * 8;
    for (uint32_t i = 0; i < n; i++, p += stride) {
        Vtx& v = g_conv[(int)i];
        const float* f = (const float*)p;
        v.x = f[0]; v.y = f[1]; v.z = f[2]; v.w = pos == D3DFVF_XYZRHW ? f[3] : 1.f;
        const uint8_t* q = p + posFloats * 4;
        if (fvf & D3DFVF_NORMAL) q += 12;
        if (fvf & D3DFVF_RESERVED1) q += 4;
        v.dif = 0xffffffff; v.spec = 0xff000000;
        if (fvf & D3DFVF_DIFFUSE) { v.dif = *(const uint32_t*)q; q += 4; }
        if (fvf & D3DFVF_SPECULAR) { v.spec = *(const uint32_t*)q; q += 4; }
        v.u0 = v.v0 = v.u1 = v.v1 = 0;
        v.ft[0] = v.ft[1] = v.ft[2] = 0;
        if (ntex >= 1) { v.u0 = ((const float*)q)[0]; v.v0 = ((const float*)q)[1]; }
        if (ntex >= 2) { v.u1 = ((const float*)q)[2]; v.v1 = ((const float*)q)[3]; }
        else { v.u1 = v.u0; v.v1 = v.v0; }
    }
    return g_conv.p;
}

static void BindGeometry() {
    UINT stride = sizeof(Vtx), off = 0;
    g_ctx->IASetVertexBuffers(0, 1, &g_vb, &stride, &off);
    g_ctx->IASetIndexBuffer(g_ib, DXGI_FORMAT_R16_UINT, 0);
    g_ctx->IASetInputLayout(g_layout);
    g_ctx->VSSetShader(g_vs, nullptr, 0);
    g_ctx->PSSetShader(g_ps, nullptr, 0);
    g_ctx->VSSetConstantBuffers(0, 1, &g_cb);
    g_ctx->PSSetConstantBuffers(0, 1, &g_cb);
}

static void BindGameTarget() {
    if (g_depthOk) {
        ID3D11RenderTargetView* t[2] = {g_rtv, g_linRTV};
        g_ctx->OMSetRenderTargets(2, t, g_dsv);
    }
    else g_ctx->OMSetRenderTargets(1, &g_rtv, g_dsv);
}

// Native-fit UI pass: depth-off draws (HUD, text, menus via Blit) go to
// the UI target at output-fit resolution and composite over the upscaled scene in Present,
// so game UI stays readable while 3D renders small. cb.vp is in virtual units either way;
// only the bound target + rasterizer viewport scale differ. The AO distance target stays
// bound as slot 1 (UI draws write-mask it off via their blend state, as on the game RT).
static bool UiActive() { return g_uiRTV != nullptr; }
static void BindUiTarget() {
    // The depth targets are render-target sized; binding them next to the fit-sized UI
    // texture as MRT is only valid when the sizes match (RenderScale=100). At other
    // scales the mismatched OMSetRenderTargets call is rejected and draws would land
    // in whatever target was bound before (the scene RT, at fit viewport - shrunk).
    // UI draws never write meaningful depth (write-masked / distWrite off), so binding
    // the UI target alone is fine, as in the no-depth-targets path.
    if (g_depthOk && g_uiW == g_rtW && g_uiH == g_rtH) {
        ID3D11RenderTargetView* t[2] = {g_uiRTV, g_linRTV};
        g_ctx->OMSetRenderTargets(2, t, nullptr);
    }
    else g_ctx->OMSetRenderTargets(1, &g_uiRTV, nullptr);
}
static void ApplyViewportFit(double x, double y, double w, double h) {
    D3D11_VIEWPORT v;
    v.TopLeftX = (float)(x * g_fitScale); v.TopLeftY = (float)(y * g_fitScale);
    v.Width = (float)(w * g_fitScale); v.Height = (float)(h * g_fitScale);
    v.MinDepth = 0; v.MaxDepth = 1;
    g_ctx->RSSetViewports(1, &v);
}

// A see-through layer over the whole 3D picture (the flashbang's white-out): shading the room
// after it would show through the white, so that frame goes without ambient occlusion.
static void NoteCover(const Vtx* v, UINT n, bool seeThrough) {
    if (!g_aoOk || !g_aoDepth || g_aoDone || !seeThrough || n > 64) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (UINT i = 0; i < n; i++) {
        if (v[i].x < x0) x0 = v[i].x; if (v[i].x > x1) x1 = v[i].x;
        if (v[i].y < y0) y0 = v[i].y; if (v[i].y > y1) y1 = v[i].y;
    }
    if (x1 - x0 >= g_vw * 0.9f && y1 - y0 >= g_vh * 0.9f) g_aoCovered = true;
}

// Per-vertex flashlight term as the GAME computes it (point light at its live
// pos/range/colour, evaluated at each vertex with the face normal): the pixel
// shader subtracts the interpolated value and adds the sharp per-pixel version.
static Vec<float> g_wtmp;
static int g_flTested, g_flHit;                  // debug counters: vertex-triangles checked / vertices found in range
static void FlashTerms(Vtx* verts, UINT nv, const uint16_t* idx, UINT ni, D3D11_PRIMITIVE_TOPOLOGY topo) {
    if (!g_flOn || !g_compiled) return;
    if (!(g_proj[0] > 1 && g_proj[1] > 1)) {
        LogOnce("flproj", "flashlight debug: game projection not set yet (kx %.1f ky %.1f) - per-pixel term cannot run", g_proj[0], g_proj[1]);
        return;
    }
    if (topo != D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST && topo != D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP) return;
    g_wtmp.resize((int)nv * 3);
    for (UINT i = 0; i < nv; i++) {
        float rhw = verts[i].w;
        float dist = rhw > 1e-6f ? 1.0f / rhw : 0;
        if (dist > 1e5f) dist = 1e5f;
        float vx = (verts[i].x + 0.5f - (float)g_gs.vpX - g_proj[2]) / g_proj[0] * dist;
        float vy = (g_proj[3] - (verts[i].y + 0.5f - (float)g_gs.vpY)) / g_proj[1] * dist;
        g_wtmp[i * 3 + 0] = g_flCam[0] + g_flBasis[0] * vx + g_flBasis[3] * vy + g_flBasis[6] * dist;
        g_wtmp[i * 3 + 1] = g_flCam[1] + g_flBasis[1] * vx + g_flBasis[4] * vy + g_flBasis[7] * dist;
        g_wtmp[i * 3 + 2] = g_flCam[2] + g_flBasis[2] * vx + g_flBasis[5] * vy + g_flBasis[8] * dist;
    }
    float rr2 = g_flRange * g_flRange;
    auto tri = [&](UINT a, UINT b, UINT c) {
        if (a >= nv || b >= nv || c >= nv) return;
        float* A = &g_wtmp[a * 3];
        float* B = &g_wtmp[b * 3];
        float* C = &g_wtmp[c * 3];
        float e1[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]};
        float e2[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]};
        float N[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
        float nl = sqrtf(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]);
        if (nl < 1e-9f) return;
        N[0] /= nl; N[1] /= nl; N[2] /= nl;
        float tc[3] = {g_flCam[0] - A[0], g_flCam[1] - A[1], g_flCam[2] - A[2]};
        if (N[0] * tc[0] + N[1] * tc[1] + N[2] * tc[2] < 0) { N[0] = -N[0]; N[1] = -N[1]; N[2] = -N[2]; }
        UINT ids[3] = {a, b, c};
        for (int k = 0; k < 3; k++) {
            float* W = &g_wtmp[ids[k] * 3];
            float L[3] = {g_flPos[0] - W[0], g_flPos[1] - W[1], g_flPos[2] - W[2]};
            float d2 = L[0] * L[0] + L[1] * L[1] + L[2] * L[2];
            g_flTested++;
            if (d2 >= rr2) continue;
            float dl = sqrtf(d2 + 1e-4f);
            float ndl = (N[0] * L[0] + N[1] * L[1] + N[2] * L[2]) / dl;
            if (ndl <= 0) continue;
            // game's attenuation (FUN_005712d0): full strength within the inner
            // radius, then 1-((d-inner)/(range-inner))^2, nothing below 0.01
            float att = 1.0f;
            if (dl > g_flInner) {
                float span = g_flRange - g_flInner; if (span <= 0) span = 1.0f;
                float t = dl - g_flInner;
                att = 1.0f - (t * t) / (span * span);
                if (att < 0.01f) continue;
            }
            verts[ids[k]].ft[0] = g_flCol[0] * att * ndl;
            verts[ids[k]].ft[1] = g_flCol[1] * att * ndl;
            verts[ids[k]].ft[2] = g_flCol[2] * att * ndl;
            g_flHit++;
            if (g_flHit == 1)
                Log("flashlight debug: a vertex is in range - world %.0f %.0f %.0f, %.1f from light pos %.0f %.0f %.0f (range %.1f), ft %.2f %.2f %.2f; cam pos %.0f %.0f %.0f, proj %.0f %.0f %.0f %.0f",
                    W[0], W[1], W[2], dl, g_flPos[0], g_flPos[1], g_flPos[2], g_flRange,
                    verts[ids[k]].ft[0], verts[ids[k]].ft[1], verts[ids[k]].ft[2],
                    g_flCam[0], g_flCam[1], g_flCam[2], g_proj[0], g_proj[1], g_proj[2], g_proj[3]);
        }
        if (g_flHit == 0 && g_flTested > 200000) {
            LogOnce("flmiss", "flashlight debug: checked 200k+ vertices and NONE is within range of the light (light pos %.0f %.0f %.0f range %.1f, cam %.0f %.0f %.0f, proj %.0f %.0f %.0f %.0f)",
                    g_flPos[0], g_flPos[1], g_flPos[2], g_flRange, g_flCam[0], g_flCam[1], g_flCam[2], g_proj[0], g_proj[1], g_proj[2], g_proj[3]);
        }
    };
    if (topo == D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST) {
        if (idx) { for (UINT i = 0; i + 2 < ni; i += 3) tri(idx[i], idx[i + 1], idx[i + 2]); }
        else { for (UINT i = 0; i + 2 < nv; i += 3) tri(i, i + 1, i + 2); }
    } else {
        if (idx) { for (UINT i = 0; i + 2 < ni; i++) tri(idx[i], idx[i + 1], idx[i + 2]); }
        else { for (UINT i = 0; i + 2 < nv; i++) tri(i, i + 1, i + 2); }
    }
}

// Draws a primitive list; fans become indexed triangle lists
static Vec<uint16_t> g_idxTmp;
static void Draw(uint32_t prim, const Vtx* v, UINT nv, const uint16_t* idx, UINT ni) {
    if (!nv) return;
    D3D11_PRIMITIVE_TOPOLOGY topo;
    switch (prim) {
    case D3DPT_POINTLIST: topo = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST; break;
    case D3DPT_LINELIST: topo = D3D11_PRIMITIVE_TOPOLOGY_LINELIST; break;
    case D3DPT_LINESTRIP: topo = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP; break;
    case D3DPT_TRIANGLELIST: topo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST; break;
    case D3DPT_TRIANGLESTRIP: topo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP; break;
    case D3DPT_TRIANGLEFAN: {
        UINT n = idx ? ni : nv;
        if (n < 3) return;
        g_idxTmp.resize((int)((n - 2) * 3));
        for (UINT i = 0; i + 2 < n; i++) {
            g_idxTmp[(int)(i * 3)] = idx ? idx[0] : 0;
            g_idxTmp[(int)(i * 3 + 1)] = idx ? idx[i + 1] : (uint16_t)(i + 1);
            g_idxTmp[(int)(i * 3 + 2)] = idx ? idx[i + 2] : (uint16_t)(i + 2);
        }
        idx = g_idxTmp.p; ni = (UINT)g_idxTmp.n;
        topo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        break;
    }
    default: return;
    }
    if (g_flOn && g_compiled && (g_cfg.flashlightView > 0 || (g_gs.zenable && g_gs.zwrite && !g_gs.blend)))
        FlashTerms((Vtx*)v, nv, idx, ni, topo);
    int first = PushVerts(v, nv);
    if (first < 0) return;
    BindGeometry();
    g_ctx->IASetPrimitiveTopology(topo);
    if (idx) {
        int fi = PushIndices(idx, ni);
        if (fi < 0) return;
        BindGeometry();
        g_ctx->DrawIndexed(ni, (UINT)fi, first);
    } else g_ctx->Draw(nv, (UINT)first);
    g_rtDirty = true; g_gen++;
}

// A screen-aligned quad in game pixels
static void DrawQuad(float x0, float y0, float x1, float y1, float z, uint32_t col, float u0, float v0, float u1, float v1) {
    Vtx q[4] = {{x0 - 0.5f, y0 - 0.5f, z, 1, col, 0xff000000, u0, v0, u0, v0}, {x1 - 0.5f, y0 - 0.5f, z, 1, col, 0xff000000, u1, v0, u1, v0},
                {x1 - 0.5f, y1 - 0.5f, z, 1, col, 0xff000000, u1, v1, u1, v1}, {x0 - 0.5f, y1 - 0.5f, z, 1, col, 0xff000000, u0, v1, u0, v1}};
    uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
    Draw(D3DPT_TRIANGLELIST, q, 4, idx, 6);
}

// ---- render targets ----------------------------------------------------------------------------
static void RingRelease();
static void ReleaseTargets() {
    if (g_ctx) g_ctx->OMSetRenderTargets(0, nullptr, nullptr);
    if (g_rtSRV) { g_rtSRV->Release(); g_rtSRV = nullptr; }
    if (g_rtResolve && g_rtResolve != g_rt) g_rtResolve->Release();
    g_rtResolve = nullptr;
    if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; }
    if (g_rt) { g_rt->Release(); g_rt = nullptr; }
    if (g_dsv) { g_dsv->Release(); g_dsv = nullptr; }
    if (g_ds) { g_ds->Release(); g_ds = nullptr; }
    if (g_uiSRV) { g_uiSRV->Release(); g_uiSRV = nullptr; }
    if (g_uiRTV) { g_uiRTV->Release(); g_uiRTV = nullptr; }
    if (g_uiTex) { g_uiTex->Release(); g_uiTex = nullptr; }
    if (g_fxSRV) { g_fxSRV->Release(); g_fxSRV = nullptr; }
    if (g_fxRTV) { g_fxRTV->Release(); g_fxRTV = nullptr; }
    if (g_fxTex) { g_fxTex->Release(); g_fxTex = nullptr; }
    if (g_bBrightSRV) { g_bBrightSRV->Release(); g_bBrightSRV = nullptr; }
    if (g_bBrightRTV) { g_bBrightRTV->Release(); g_bBrightRTV = nullptr; }
    if (g_bBrightTex) { g_bBrightTex->Release(); g_bBrightTex = nullptr; }
    if (g_bBlurASRV) { g_bBlurASRV->Release(); g_bBlurASRV = nullptr; }
    if (g_bBlurARTV) { g_bBlurARTV->Release(); g_bBlurARTV = nullptr; }
    if (g_bBlurATex) { g_bBlurATex->Release(); g_bBlurATex = nullptr; }
    if (g_bBlurBSRV) { g_bBlurBSRV->Release(); g_bBlurBSRV = nullptr; }
    if (g_bBlurBRTV) { g_bBlurBRTV->Release(); g_bBlurBRTV = nullptr; }
    if (g_bBlurBTex) { g_bBlurBTex->Release(); g_bBlurBTex = nullptr; }
    for (int i = 0; i < 2; i++) {
        if (g_bL1SRV[i]) { g_bL1SRV[i]->Release(); g_bL1SRV[i] = nullptr; }
        if (g_bL1RTV[i]) { g_bL1RTV[i]->Release(); g_bL1RTV[i] = nullptr; }
        if (g_bL1Tex[i]) { g_bL1Tex[i]->Release(); g_bL1Tex[i] = nullptr; }
        if (g_bL2SRV[i]) { g_bL2SRV[i]->Release(); g_bL2SRV[i] = nullptr; }
        if (g_bL2RTV[i]) { g_bL2RTV[i]->Release(); g_bL2RTV[i] = nullptr; }
        if (g_bL2Tex[i]) { g_bL2Tex[i]->Release(); g_bL2Tex[i] = nullptr; }
    }
    if (g_staging) { g_staging->Release(); g_staging = nullptr; }
    if (g_smaaEdgeSRV) { g_smaaEdgeSRV->Release(); g_smaaEdgeSRV = nullptr; }
    if (g_smaaEdgeRTV) { g_smaaEdgeRTV->Release(); g_smaaEdgeRTV = nullptr; }
    if (g_smaaEdgeTex) { g_smaaEdgeTex->Release(); g_smaaEdgeTex = nullptr; }
    if (g_smaaWeightSRV) { g_smaaWeightSRV->Release(); g_smaaWeightSRV = nullptr; }
    if (g_smaaWeightRTV) { g_smaaWeightRTV->Release(); g_smaaWeightRTV = nullptr; }
    if (g_smaaWeightTex) { g_smaaWeightTex->Release(); g_smaaWeightTex = nullptr; }
    if (g_smaaAreaSRV) { g_smaaAreaSRV->Release(); g_smaaAreaSRV = nullptr; }
    if (g_smaaAreaTex) { g_smaaAreaTex->Release(); g_smaaAreaTex = nullptr; }
    if (g_smaaSearchSRV) { g_smaaSearchSRV->Release(); g_smaaSearchSRV = nullptr; }
    if (g_smaaSearchTex) { g_smaaSearchTex->Release(); g_smaaSearchTex = nullptr; }
    ID3D11View** views[4] = {(ID3D11View**)&g_linRTV, (ID3D11View**)&g_linSRV, (ID3D11View**)&g_aoRTV, (ID3D11View**)&g_aoSRV};
    for (auto v : views) if (*v) { (*v)->Release(); *v = nullptr; }
    if (g_lin) { g_lin->Release(); g_lin = nullptr; }
    if (g_aoT) { g_aoT->Release(); g_aoT = nullptr; }
    g_aoOk = false; g_depthOk = false; g_aoW = g_aoH = 0;
    RingRelease();
}

static void ComputeMapping() {
    double sx = (double)g_outW / g_vw, sy = (double)g_outH / g_vh;
    g_fitScale = sx < sy ? sx : sy;
    if (g_fitScale <= 0) g_fitScale = 1;
    double rs = g_cfg.renderScale / 100.0;
    if (rs < 0.25) rs = 0.25; if (rs > 2.0) rs = 2.0;
    g_scale = g_fitScale * rs;
    if (g_scale <= 0) g_scale = 1;
    g_rtW = (int)floor(g_vw * g_scale + 0.5); g_rtH = (int)floor(g_vh * g_scale + 0.5);
    if (g_rtW < 1) g_rtW = 1; if (g_rtH < 1) g_rtH = 1;
    g_offX = floor((g_outW - g_rtW) / 2.0); g_offY = floor((g_outH - g_rtH) / 2.0);
    g_fitOffX = floor((g_outW - g_vw * g_fitScale) / 2.0); g_fitOffY = floor((g_outH - g_vh * g_fitScale) / 2.0);
}

static void CreateAOTargets() {
    g_aoOk = false;
    g_depthOk = false;
    if (!g_cfg.ambientOcclusion || !g_compiled) return;
    if (g_msaa > 1) { LogOnce("aomsaa", "depth effects: not available with MSAA on - off"); return; }
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = g_rtW; d.Height = g_rtH; d.MipLevels = 1; d.ArraySize = 1; d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    d.Format = DXGI_FORMAT_R32_FLOAT;
    if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &g_lin)) || FAILED(g_dev->CreateRenderTargetView(g_lin, nullptr, &g_linRTV)) ||
        FAILED(g_dev->CreateShaderResourceView(g_lin, nullptr, &g_linSRV))) { Log("depth effects: distance buffer failed - off"); return; }
    float zero[4] = {0, 0, 0, 0};
    g_ctx->ClearRenderTargetView(g_linRTV, zero);
    g_depthOk = true;
    if (!g_cfg.ambientOcclusion || !g_psAO) return;   // god rays need only the depth buffer
    g_aoW = g_cfg.aoHalfRes ? (g_rtW + 1) / 2 : g_rtW;
    g_aoH = g_cfg.aoHalfRes ? (g_rtH + 1) / 2 : g_rtH;
    if (g_aoW < 1) g_aoW = 1; if (g_aoH < 1) g_aoH = 1;
    d.Width = (UINT)g_aoW; d.Height = (UINT)g_aoH;
    d.Format = DXGI_FORMAT_R8_UNORM;
    if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &g_aoT)) || FAILED(g_dev->CreateRenderTargetView(g_aoT, nullptr, &g_aoRTV)) ||
        FAILED(g_dev->CreateShaderResourceView(g_aoT, nullptr, &g_aoSRV))) { Log("ambient occlusion: buffer failed - off"); return; }
    g_aoOk = true;
}

static bool MakeRT(int w, int h, ID3D11Texture2D** tex, ID3D11RenderTargetView** rtv, ID3D11ShaderResourceView** srv) {
    *tex = nullptr; *rtv = nullptr; *srv = nullptr;
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = (UINT)w; d.Height = (UINT)h; d.MipLevels = 1; d.ArraySize = 1; d.SampleDesc.Count = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    bool ok = SUCCEEDED(g_dev->CreateTexture2D(&d, nullptr, tex)) && SUCCEEDED(g_dev->CreateRenderTargetView(*tex, nullptr, rtv)) && SUCCEEDED(g_dev->CreateShaderResourceView(*tex, nullptr, srv));
    if (!ok) {
        if (*srv) { (*srv)->Release(); *srv = nullptr; }
        if (*rtv) { (*rtv)->Release(); *rtv = nullptr; }
        if (*tex) { (*tex)->Release(); *tex = nullptr; }
    }
    return ok;
}

static void CreateLut() {
    if (g_lutSRV || !g_dev) return;
    int n = 0;
    uint8_t* data = nullptr;
    if (g_cfg.lutFile[0]) data = LutLoadCube(g_cfg.lutFile, &n);
    if (!data && g_cfg.lutPreset > 0) data = LutPresetData(g_cfg.lutPreset, &n);
    if (!data || n < 2) { delete[] data; return; }
    D3D11_TEXTURE3D_DESC d = {};
    d.Width = d.Height = d.Depth = (UINT)n;
    d.MipLevels = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sd = {data, (UINT)n * 4, (UINT)n * n * 4};
    HRESULT hr = g_dev->CreateTexture3D(&d, &sd, &g_lutTex);
    if (SUCCEEDED(hr)) hr = g_dev->CreateShaderResourceView(g_lutTex, nullptr, &g_lutSRV);
    delete[] data;
    if (FAILED(hr)) {
        Log("LUT upload failed %08lx - LUT grading off", hr);
        if (g_lutSRV) { g_lutSRV->Release(); g_lutSRV = nullptr; }
        if (g_lutTex) { g_lutTex->Release(); g_lutTex = nullptr; }
    } else Log("LUT grading active (%d^3, strength %d%%)", n, g_cfg.lutStrength);
}

static bool CreateTargets() {    ReleaseTargets();
    ComputeMapping();
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = g_rtW; d.Height = g_rtH; d.MipLevels = 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = g_msaa; d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_RENDER_TARGET | (g_msaa > 1 ? 0 : D3D11_BIND_SHADER_RESOURCE);
    HRESULT hr = g_dev->CreateTexture2D(&d, nullptr, &g_rt);
    if (FAILED(hr) && g_msaa > 1) {
        Log("MSAA render target failed (%08lx), disabling MSAA", hr);
        g_msaa = 1; d.SampleDesc.Count = 1; d.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
        g_rastCache.clear();
        hr = g_dev->CreateTexture2D(&d, nullptr, &g_rt);
    }
    if (FAILED(hr)) { Log("render target %dx%d failed %08lx", g_rtW, g_rtH, hr); return false; }
    if (FAILED(g_dev->CreateRenderTargetView(g_rt, nullptr, &g_rtv))) { Log("render target view failed"); return false; }
    if (g_msaa > 1) {
        D3D11_TEXTURE2D_DESC r = d; r.SampleDesc.Count = 1; r.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(g_dev->CreateTexture2D(&r, nullptr, &g_rtResolve))) { Log("resolve texture failed"); return false; }
    } else g_rtResolve = g_rt;
    if (FAILED(g_dev->CreateShaderResourceView(g_rtResolve, nullptr, &g_rtSRV))) { Log("render target shader view failed"); return false; }
    D3D11_TEXTURE2D_DESC z = d; z.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; z.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    hr = g_dev->CreateTexture2D(&z, nullptr, &g_ds);
    if (FAILED(hr)) { Log("depth buffer failed %08lx", hr); return false; }
    if (FAILED(g_dev->CreateDepthStencilView(g_ds, nullptr, &g_dsv))) { Log("depth view failed"); return false; }
    CreateAOTargets();
    {   // UI target at output-fit size so HUD/menus stay readable under upscaling - and
        // scene-only post effects (Tier2/grade/tone) never touch them at any scale
        g_uiW = (int)floor(g_vw * g_fitScale + 0.5); g_uiH = (int)floor(g_vh * g_fitScale + 0.5);
        if (g_uiW < 1) g_uiW = 1; if (g_uiH < 1) g_uiH = 1;
        D3D11_TEXTURE2D_DESC u = {};
        u.Width = g_uiW; u.Height = g_uiH; u.MipLevels = 1; u.ArraySize = 1; u.SampleDesc.Count = 1;
        u.Format = DXGI_FORMAT_B8G8R8A8_UNORM; u.Usage = D3D11_USAGE_DEFAULT; u.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        bool uiOk = SUCCEEDED(g_dev->CreateTexture2D(&u, nullptr, &g_uiTex)) && SUCCEEDED(g_dev->CreateRenderTargetView(g_uiTex, nullptr, &g_uiRTV)) && SUCCEEDED(g_dev->CreateShaderResourceView(g_uiTex, nullptr, &g_uiSRV));
        if (!uiOk) {
            Log("ui render target failed - UI will upscale with the scene");
            if (g_uiSRV) { g_uiSRV->Release(); g_uiSRV = nullptr; }
            if (g_uiRTV) { g_uiRTV->Release(); g_uiRTV = nullptr; }
            if (g_uiTex) { g_uiTex->Release(); g_uiTex = nullptr; }
        } else {
            float zero[4] = {0, 0, 0, 0};
            g_ctx->ClearRenderTargetView(g_uiRTV, zero);
        }
    }
    if (g_cfg.fxaa && g_psFxaa && g_cfg.renderScale >= 100) {
        if (!MakeRT(g_rtW, g_rtH, &g_fxTex, &g_fxRTV, &g_fxSRV)) Log("fxaa render target failed - FXAA off");
    }
    if (g_cfg.smaa && g_psSmaaEdge && g_psSmaaBlend && g_psSmaaNeighbor) {
        D3D11_TEXTURE2D_DESC s = {};
        s.Width = g_rtW; s.Height = g_rtH; s.MipLevels = 1; s.ArraySize = 1; s.SampleDesc.Count = 1;
        s.Usage = D3D11_USAGE_DEFAULT; s.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        s.Format = DXGI_FORMAT_R8G8_UNORM;
        bool ok = SUCCEEDED(g_dev->CreateTexture2D(&s, nullptr, &g_smaaEdgeTex)) &&
                  SUCCEEDED(g_dev->CreateRenderTargetView(g_smaaEdgeTex, nullptr, &g_smaaEdgeRTV)) &&
                  SUCCEEDED(g_dev->CreateShaderResourceView(g_smaaEdgeTex, nullptr, &g_smaaEdgeSRV)) &&
                  SUCCEEDED(g_dev->CreateTexture2D(&s, nullptr, &g_smaaWeightTex)) &&
                  SUCCEEDED(g_dev->CreateRenderTargetView(g_smaaWeightTex, nullptr, &g_smaaWeightRTV)) &&
                  SUCCEEDED(g_dev->CreateShaderResourceView(g_smaaWeightTex, nullptr, &g_smaaWeightSRV));
        if (!ok) Log("smaa render targets failed - SMAA off");
        D3D11_TEXTURE2D_DESC a = {};
        a.Width = 160; a.Height = 560; a.MipLevels = 1; a.ArraySize = 1; a.SampleDesc.Count = 1;
        a.Format = DXGI_FORMAT_R8G8_UNORM; a.Usage = D3D11_USAGE_IMMUTABLE; a.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA ad = {areaTexBytes, 160 * 2, 0};
        if (FAILED(g_dev->CreateTexture2D(&a, &ad, &g_smaaAreaTex)) ||
            FAILED(g_dev->CreateShaderResourceView(g_smaaAreaTex, nullptr, &g_smaaAreaSRV))) Log("smaa area texture failed");
        D3D11_TEXTURE2D_DESC se = a;
        se.Width = 64; se.Height = 16; se.Format = DXGI_FORMAT_R8_UNORM;
        D3D11_SUBRESOURCE_DATA sd = {searchTexBytes, 64, 0};
        if (FAILED(g_dev->CreateTexture2D(&se, &sd, &g_smaaSearchTex)) ||
            FAILED(g_dev->CreateShaderResourceView(g_smaaSearchTex, nullptr, &g_smaaSearchSRV))) Log("smaa search texture failed");
        if (!g_smaaCB) {
            D3D11_BUFFER_DESC cbd = {16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
            if (FAILED(g_dev->CreateBuffer(&cbd, nullptr, &g_smaaCB))) Log("smaa constant buffer failed");
        }
    }
    if (g_cfg.bloom && g_psBright && g_psBlurH && g_psBlurV && g_psDown && g_psUp) {
        g_bloomW = (g_rtW + 1) / 2; g_bloomH = (g_rtH + 1) / 2;
        g_bloom1W = (g_rtW + 3) / 4; g_bloom1H = (g_rtH + 3) / 4;
        g_bloom2W = (g_rtW + 7) / 8; g_bloom2H = (g_rtH + 7) / 8;
        if (g_bloomW < 1) g_bloomW = 1; if (g_bloomH < 1) g_bloomH = 1;
        if (g_bloom1W < 1) g_bloom1W = 1; if (g_bloom1H < 1) g_bloom1H = 1;
        if (g_bloom2W < 1) g_bloom2W = 1; if (g_bloom2H < 1) g_bloom2H = 1;
        bool ok = MakeRT(g_bloomW, g_bloomH, &g_bBrightTex, &g_bBrightRTV, &g_bBrightSRV) &&
                  MakeRT(g_bloomW, g_bloomH, &g_bBlurATex, &g_bBlurARTV, &g_bBlurASRV) &&
                  MakeRT(g_bloomW, g_bloomH, &g_bBlurBTex, &g_bBlurBRTV, &g_bBlurBSRV);
        for (int i = 0; i < 2 && ok; i++)
            ok = MakeRT(g_bloom1W, g_bloom1H, &g_bL1Tex[i], &g_bL1RTV[i], &g_bL1SRV[i]) &&
                 MakeRT(g_bloom2W, g_bloom2H, &g_bL2Tex[i], &g_bL2RTV[i], &g_bL2SRV[i]);
        if (!ok) {
            Log("bloom render targets failed - bloom off");
            if (g_bBrightSRV) { g_bBrightSRV->Release(); g_bBrightSRV = nullptr; }
            if (g_bBrightRTV) { g_bBrightRTV->Release(); g_bBrightRTV = nullptr; }
            if (g_bBrightTex) { g_bBrightTex->Release(); g_bBrightTex = nullptr; }
            if (g_bBlurASRV) { g_bBlurASRV->Release(); g_bBlurASRV = nullptr; }
            if (g_bBlurARTV) { g_bBlurARTV->Release(); g_bBlurARTV = nullptr; }
            if (g_bBlurATex) { g_bBlurATex->Release(); g_bBlurATex = nullptr; }
            if (g_bBlurBSRV) { g_bBlurBSRV->Release(); g_bBlurBSRV = nullptr; }
            if (g_bBlurBRTV) { g_bBlurBRTV->Release(); g_bBlurBRTV = nullptr; }
            if (g_bBlurBTex) { g_bBlurBTex->Release(); g_bBlurBTex = nullptr; }
            for (int i = 0; i < 2; i++) {
                if (g_bL1SRV[i]) { g_bL1SRV[i]->Release(); g_bL1SRV[i] = nullptr; }
                if (g_bL1RTV[i]) { g_bL1RTV[i]->Release(); g_bL1RTV[i] = nullptr; }
                if (g_bL1Tex[i]) { g_bL1Tex[i]->Release(); g_bL1Tex[i] = nullptr; }
                if (g_bL2SRV[i]) { g_bL2SRV[i]->Release(); g_bL2SRV[i] = nullptr; }
                if (g_bL2RTV[i]) { g_bL2RTV[i]->Release(); g_bL2RTV[i] = nullptr; }
                if (g_bL2Tex[i]) { g_bL2Tex[i]->Release(); g_bL2Tex[i] = nullptr; }
            }
        }
    }
    float black[4] = {0, 0, 0, 1};
    g_ctx->ClearRenderTargetView(g_rtv, black);
    g_ctx->ClearDepthStencilView(g_dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0);
    BindGameTarget();
    g_rtDirty = true; g_gen++;
    Log("virtual %dx%d -> render target %dx%d (fit %.3f, renderScale %d%%) on output %dx%d, ui target %dx%d", g_vw, g_vh, g_rtW, g_rtH, g_fitScale, g_cfg.renderScale, g_outW, g_outH, g_uiW, g_uiH);
    return true;
}

// ---- shaders ---------------------------------------------------------------------------------
static bool LoadShaders() {
    const void* vsCode = kVSBlob; SIZE_T vsLen = sizeof(kVSBlob);
    const void* psCode = kPSBlob; SIZE_T psLen = sizeof(kPSBlob);
    ID3DBlob* vsb = nullptr; ID3DBlob* psb = nullptr;
    const char* how = "built-in bytecode";
    if (!g_cfg.builtinShaders) {
        HMODULE dc = LoadLibraryA("d3dcompiler_47.dll");
        typedef HRESULT(WINAPI * CompileFn)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
        CompileFn compile = dc ? (CompileFn)GetProcAddress(dc, "D3DCompile") : nullptr;
        if (compile) {
            ID3DBlob* err = nullptr;
            HRESULT hr = compile(kShaderSrc, sizeof(kShaderSrc) - 1, "swat3d11", nullptr, nullptr, "VSMain", "vs_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vsb, &err);
            if (FAILED(hr)) { Log("vertex shader compile failed %08lx: %s", hr, err ? (const char*)err->GetBufferPointer() : ""); vsb = nullptr; }
            if (err) err->Release(); err = nullptr;
            hr = compile(kShaderSrc, sizeof(kShaderSrc) - 1, "swat3d11", nullptr, nullptr, "PSMain", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &psb, &err);
            if (FAILED(hr)) { Log("pixel shader compile failed %08lx: %s", hr, err ? (const char*)err->GetBufferPointer() : ""); psb = nullptr; }
            if (err) err->Release();
            if (vsb && psb) {
                vsCode = vsb->GetBufferPointer(); vsLen = vsb->GetBufferSize();
                psCode = psb->GetBufferPointer(); psLen = psb->GetBufferSize();
                how = "compiled with d3dcompiler_47";
                g_compiled = true;
            }
            if (g_compiled && g_cfg.ambientOcclusion) {
                const char* entry[3] = {"VSFull", "PSAO", "PSAOApply"};
                const char* prof[3] = {"vs_4_0", "ps_4_0", "ps_4_0"};
                ID3DBlob* b[3] = {};
                bool ok = true;
                for (int i = 0; i < 3 && ok; i++) {
                    ID3DBlob* e2 = nullptr;
                    if (FAILED(compile(kAOSrc, sizeof(kAOSrc) - 1, "swat3d11_ao", nullptr, nullptr, entry[i], prof[i], D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b[i], &e2))) {
                        Log("ambient occlusion shader failed: %s", e2 ? (const char*)e2->GetBufferPointer() : "");
                        ok = false;
                    }
                    if (e2) e2->Release();
                }
                if (ok && (FAILED(g_dev->CreateVertexShader(b[0]->GetBufferPointer(), b[0]->GetBufferSize(), nullptr, &g_vsFull)) ||
                           FAILED(g_dev->CreatePixelShader(b[1]->GetBufferPointer(), b[1]->GetBufferSize(), nullptr, &g_psAO)) ||
                           FAILED(g_dev->CreatePixelShader(b[2]->GetBufferPointer(), b[2]->GetBufferSize(), nullptr, &g_psAOApply)))) {
                    Log("ambient occlusion shaders could not be created"); g_psAO = nullptr;
                }
                for (auto x : b) if (x) x->Release();
                if (!ok) g_psAO = nullptr;
                D3D11_BUFFER_DESC cbd = {64, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
                if (g_psAO && FAILED(g_dev->CreateBuffer(&cbd, nullptr, &g_aoCB))) g_psAO = nullptr;
            }
            if (g_compiled && (g_cfg.bloom || g_cfg.fxaa)) {
                struct T2E { const char* entry; ID3D11PixelShader** out; };
                T2E es[] = {{"BloomBrightPS", &g_psBright}, {"BloomBlurHPS", &g_psBlurH}, {"BloomBlurVPS", &g_psBlurV}, {"BloomDownPS", &g_psDown}, {"BloomUpPS", &g_psUp}, {"FxaaPS", &g_psFxaa}};
                for (auto& e : es) {
                    ID3DBlob* b = nullptr; ID3DBlob* e2 = nullptr;
                    if (FAILED(compile(kShaderSrc, sizeof(kShaderSrc) - 1, "swat3d11", nullptr, nullptr, e.entry, "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e2))) {
                        Log("tier2 shader %s failed: %s", e.entry, e2 ? (const char*)e2->GetBufferPointer() : "");
                        *e.out = nullptr;
                    } else if (FAILED(g_dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, e.out))) {
                        Log("tier2 shader %s create failed", e.entry);
                        *e.out = nullptr;
                    }
                    if (b) b->Release();
                    if (e2) e2->Release();
                }
                {   // fullscreen-triangle VS for the passes (Draw()->BindGeometry would reset PS to g_ps)
                    ID3DBlob* b = nullptr; ID3DBlob* e2 = nullptr;
                    if (FAILED(compile(kShaderSrc, sizeof(kShaderSrc) - 1, "swat3d11", nullptr, nullptr, "VSFullUV", "vs_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e2)) ||
                        FAILED(g_dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &g_vsTier2))) {
                        Log("tier2 VSFullUV failed: %s", e2 ? (const char*)e2->GetBufferPointer() : "");
                        g_vsTier2 = nullptr;
                    }
                    if (b) b->Release();
                    if (e2) e2->Release();
                }
            }
            if (g_compiled && g_cfg.smaa) {
                struct S2E { const char* entry; ID3D11PixelShader** out; };
                S2E se[] = {{"PSEdge", &g_psSmaaEdge}, {"PSBlend", &g_psSmaaBlend}, {"PSNeighbor", &g_psSmaaNeighbor}};
                for (auto& e : se) {
                    ID3DBlob* b = nullptr; ID3DBlob* e2 = nullptr;
                    if (FAILED(compile(kSMAASrc, sizeof(kSMAASrc) - 1, "swat3d11_smaa", nullptr, nullptr, e.entry, "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e2))) {
                        Log("smaa shader %s failed: %s", e.entry, e2 ? (const char*)e2->GetBufferPointer() : "");
                        *e.out = nullptr;
                    } else if (FAILED(g_dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, e.out))) {
                        Log("smaa shader %s create failed", e.entry);
                        *e.out = nullptr;
                    }
                    if (b) b->Release();
                    if (e2) e2->Release();
                }
            }
        }
    }
    D3D11_INPUT_ELEMENT_DESC il[6] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_B8G8R8A8_UNORM, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 1, DXGI_FORMAT_B8G8R8A8_UNORM, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 4, DXGI_FORMAT_R32G32B32_FLOAT, 0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0}};
    HRESULT h1 = g_dev->CreateVertexShader(vsCode, vsLen, nullptr, &g_vs);
    HRESULT h2 = g_dev->CreatePixelShader(psCode, psLen, nullptr, &g_ps);
    HRESULT h3 = g_dev->CreateInputLayout(il, 6, vsCode, vsLen, &g_layout);
    if (vsb) vsb->Release(); if (psb) psb->Release();
    if (FAILED(h1) || FAILED(h2) || FAILED(h3)) { Log("shader creation failed (%s): %08lx %08lx %08lx", how, h1, h2, h3); return false; }
    Log("shaders ready (%s)", how);
    if (g_cfg.ambientOcclusion) {
        if (!g_compiled) Log("ambient occlusion: needs d3dcompiler_47.dll (and BuiltinShaders=0) - off");
        else if (g_psAO) Log("ambient occlusion: on (strength %d%%, radius %d, half-res %d, fade %d-%d, shadow tint %d%%%s)", g_cfg.aoStrength, g_cfg.aoRadius, g_cfg.aoHalfRes,
                             g_cfg.aoFadeStart, g_cfg.aoFadeEnd, g_cfg.aoShadowTint,
                             g_cfg.aoView ? ", SHOWING ONLY THE SHADING" : "");
    }
    return true;
}

// ---- window placement --------------------------------------------------------------------------
static void PlaceWindow() {
    HMONITOR mon = MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoA(mon, &mi);
    RECT m = mi.rcMonitor;
    LONG style = GetWindowLongA(g_hwnd, GWL_STYLE), ex = GetWindowLongA(g_hwnd, GWL_EXSTYLE);
    if (g_cfg.fullscreen) {
        if (g_cfg.borderlessWork) m = mi.rcWork;   // fill the work area: taskbar stays usable (snipping tool, alt-tab)
        SetWindowLongA(g_hwnd, GWL_STYLE, (style & ~(WS_OVERLAPPEDWINDOW | WS_DLGFRAME | WS_BORDER)) | WS_POPUP | WS_VISIBLE);
        SetWindowLongA(g_hwnd, GWL_EXSTYLE, ex & ~(WS_EX_TOPMOST | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_DLGMODALFRAME));
        BOOL ok = SetWindowPos(g_hwnd, HWND_NOTOPMOST, m.left, m.top, m.right - m.left, m.bottom - m.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE);
        RECT c; GetClientRect(g_hwnd, &c);
        Log("window -> monitor %ldx%ld at %ld,%ld (SetWindowPos %d, client now %ldx%ld)", m.right - m.left, m.bottom - m.top, m.left, m.top, ok, c.right, c.bottom);
    } else {
        LONG ns = (style & ~WS_POPUP) | WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_VISIBLE;
        SetWindowLongA(g_hwnd, GWL_STYLE, ns);
        SetWindowLongA(g_hwnd, GWL_EXSTYLE, ex & ~WS_EX_TOPMOST);
        RECT r = {0, 0, g_cfg.windowW, g_cfg.windowH};
        AdjustWindowRectEx(&r, ns, FALSE, ex & ~WS_EX_TOPMOST);
        int w = r.right - r.left, h = r.bottom - r.top;
        int x = m.left + ((m.right - m.left) - w) / 2, y = m.top + ((m.bottom - m.top) - h) / 2;
        if (y < m.top) y = m.top;
        SetWindowPos(g_hwnd, HWND_NOTOPMOST, x, y, w, h, SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE);
        Log("window %dx%d (client %dx%d)", w, h, g_cfg.windowW, g_cfg.windowH);
    }
}

// ---- init --------------------------------------------------------------------------------------
static bool InitDevice() {
    HMODULE d3d = LoadLibraryA("d3d11.dll");
    if (!d3d) { Log("cannot load d3d11.dll - DirectX 11 is not available on this system"); return false; }
    auto create = (PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN)GetProcAddress(d3d, "D3D11CreateDeviceAndSwapChain");
    if (!create) { Log("D3D11CreateDeviceAndSwapChain not found"); return false; }

    PlaceWindow();
    RECT c; GetClientRect(g_hwnd, &c);
    int cw = c.right > 0 ? c.right : 640, ch = c.bottom > 0 ? c.bottom : 480;
    g_outW = g_cfg.fullscreen && g_cfg.outputW > 0 ? g_cfg.outputW : cw;
    g_outH = g_cfg.fullscreen && g_cfg.outputH > 0 ? g_cfg.outputH : ch;

    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferDesc.Width = g_outW; sd.BufferDesc.Height = g_outH;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = g_hwnd; sd.Windowed = TRUE;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_10_0;
    // FLIP_SEQUENTIAL first: FLIP_DISCARD frames capture as black in Windows Graphics Capture
    // (Snipping Tool / OBS window capture) because discarded buffers are never readable back
    static const struct { DXGI_SWAP_EFFECT e; UINT buffers; const char* name; } effects[] = {
        {(DXGI_SWAP_EFFECT)3 /* FLIP_SEQUENTIAL */, 2, "flip-sequential"}, {(DXGI_SWAP_EFFECT)4 /* FLIP_DISCARD */, 2, "flip-discard"},
        {DXGI_SWAP_EFFECT_DISCARD, 1, "bitblt"}};
    HRESULT hr = E_FAIL; const char* how = "";
    for (auto& e : effects) {
        sd.SwapEffect = e.e; sd.BufferCount = e.buffers;
        hr = create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 3, D3D11_SDK_VERSION, &sd, &g_swap, &g_dev, &got, &g_ctx);
        if (SUCCEEDED(hr)) { how = e.name; g_flipModel = e.e != DXGI_SWAP_EFFECT_DISCARD; break; }
    }
    if (FAILED(hr)) { Log("Direct3D 11 device creation failed %08lx (a DirectX 10 class graphics card is required)", hr); return false; }

    IDXGIDevice* xd = nullptr; IDXGIAdapter* ad = nullptr; IDXGIFactory* f = nullptr;
    if (SUCCEEDED(g_dev->QueryInterface(IID_IDXGIDevice, (void**)&xd)) && SUCCEEDED(xd->GetAdapter(&ad))) {
        DXGI_ADAPTER_DESC desc; char name[128] = "";
        if (SUCCEEDED(ad->GetDesc(&desc))) WideCharToMultiByte(CP_ACP, 0, desc.Description, -1, name, sizeof(name), nullptr, nullptr);
        Log("Adapter: %s", name);
        if (SUCCEEDED(ad->GetParent(IID_IDXGIFactory, (void**)&f))) { f->MakeWindowAssociation(g_hwnd, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES); f->Release(); }
        ad->Release();
    }
    if (xd) xd->Release();

    g_msaa = 1;
    if (g_cfg.msaa > 1) {
        UINT q = 0;
        if (SUCCEEDED(g_dev->CheckMultisampleQualityLevels(DXGI_FORMAT_B8G8R8A8_UNORM, g_cfg.msaa, &q)) && q > 0) g_msaa = g_cfg.msaa;
        else Log("MSAA x%d not supported", g_cfg.msaa);
    }
    ID3D11Texture2D* bb = nullptr;
    if (FAILED(g_swap->GetBuffer(0, IID_ID3D11Texture2D, (void**)&bb))) { Log("swap chain buffer unavailable"); return false; }
    hr = g_dev->CreateRenderTargetView(bb, nullptr, &g_bbRTV);
    bb->Release();
    if (FAILED(hr)) { Log("swap chain view failed %08lx", hr); return false; }

    D3D11_BUFFER_DESC cbd = {(UINT)((sizeof(CB) + 15) & ~15), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    if (FAILED(g_dev->CreateBuffer(&cbd, nullptr, &g_cb))) { Log("constant buffer failed"); return false; }
    if (!EnsureVB(1) || !EnsureIB(4)) return false;
    if (!LoadShaders()) return false;
    {   // 1x1 white
        uint32_t w = 0xffffffff;
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = td.Height = td.MipLevels = td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA sdat = {&w, 4, 4};
        ID3D11Texture2D* t = nullptr;
        if (FAILED(g_dev->CreateTexture2D(&td, &sdat, &t)) || FAILED(g_dev->CreateShaderResourceView(t, nullptr, &g_white))) { Log("texture 1x1 failed"); return false; }
        t->Release();
    }
    Log("Direct3D 11 device created (feature level %x.%x, %s presentation), output %dx%d, vsync %d, msaa %d",
        (got >> 12) & 15, (got >> 8) & 15, how, g_outW, g_outH, g_cfg.vsync, g_msaa);
    CreateLut();
    return CreateTargets();
}

bool Init(HWND hwnd) {
    LOCKED;
    if (g_ready) return true;
    if (g_initFailed || !hwnd) return false;
    g_hwnd = hwnd;
    if (!InitDevice()) {
        g_initFailed = true;
        Log("ERROR: Direct3D 11 initialisation failed");
        MessageBoxA(hwnd, "The SWAT 3 Direct3D 11 renderer could not start.\n\nPlease send swat3d11.log (next to swat.exe).\n"
                          "To play in the meantime, put your previous ddraw.dll back.", "SWAT 3 renderer", MB_ICONERROR);
        return false;
    }
    g_ready = true;
    return true;
}
bool Ready() { return g_ready; }
HWND Window() { return g_hwnd; }
void Shutdown() {
    LOCKED;
    if (!g_ready) return;
    g_ready = false;
    ReleaseTargets();
    g_blendCache.clear(); g_depthCache.clear(); g_rastCache.clear(); g_smpCache.clear();
    if (g_ctx) g_ctx->ClearState();
}

void SetVirtualMode(int w, int h) {
    LOCKED;
    if (w <= 0 || h <= 0) return;
    if (w == g_vw && h == g_vh && g_rt) return;
    g_vw = w; g_vh = h;
    g_gs.vpX = 0; g_gs.vpY = 0; g_gs.vpW = w; g_gs.vpH = h;
    if (g_ready) CreateTargets();
}
void GetVirtualMode(int* w, int* h) { *w = g_vw; *h = g_vh; }
void GetOutputSize(int* w, int* h) { *w = g_outW; *h = g_outH; }
Mapping GetMapping() {
    LOCKED;
    Mapping m = {g_fitScale, g_fitOffX, g_fitOffY};   // input mapping is virtual->output, independent of RenderScale
    if (g_ready && !g_cfg.fullscreen) {
        // windowed: the swap chain is stretched to the window's client area
        RECT c; GetClientRect(g_hwnd, &c);
        if (c.right > 0 && c.bottom > 0) {
            double fx = (double)c.right / g_outW, fy = (double)c.bottom / g_outH;
            m.scale *= fx; m.offX *= fx; m.offY *= fy;
        }
    } else if (g_ready && g_cfg.outputW > 0) {
        RECT c; GetClientRect(g_hwnd, &c);
        if (c.right > 0 && c.bottom > 0 && g_outW > 0) {
            double fx = (double)c.right / g_outW, fy = (double)c.bottom / g_outH;
            m.scale *= fx; m.offX *= fx; m.offY *= fy;
        }
    }
    return m;
}

// ---- textures ----------------------------------------------------------------------------------
Tex* TexCreate(int w, int h, bool mipmaps) {
    LOCKED;
    if (!g_ready || w <= 0 || h <= 0) return nullptr;
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = w; d.Height = h; d.MipLevels = mipmaps ? 0 : 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | (mipmaps ? D3D11_BIND_RENDER_TARGET : 0);
    d.MiscFlags = mipmaps ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;
    Tex* t = new Tex();
    t->w = w; t->h = h; t->mips = mipmaps; t->tex = nullptr; t->srv = nullptr;
    HRESULT hr = g_dev->CreateTexture2D(&d, nullptr, &t->tex);
    if (FAILED(hr) && mipmaps) { d.MipLevels = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.MiscFlags = 0; t->mips = false; hr = g_dev->CreateTexture2D(&d, nullptr, &t->tex); }
    if (FAILED(hr) || FAILED(g_dev->CreateShaderResourceView(t->tex, nullptr, &t->srv))) {
        LogOnce("texfail", "texture %dx%d failed %08lx", w, h, hr);
        if (t->tex) t->tex->Release();
        delete t; return nullptr;
    }
    return t;
}
void TexUpload(Tex* t, const uint32_t* argb, int pitch) {
    LOCKED;
    if (!t || !g_ready) return;
    g_ctx->UpdateSubresource(t->tex, 0, nullptr, argb, pitch, 0);
    if (t->mips) g_ctx->GenerateMips(t->srv);
}
void TexDestroy(Tex* t) {
    LOCKED;
    if (!t) return;
    for (int i = 0; i < 2; i++) if (g_gs.st[i].tex == t) g_gs.st[i].tex = nullptr;
    if (g_ctx) { ID3D11ShaderResourceView* none[3] = {}; g_ctx->PSSetShaderResources(0, 3, none); }
    if (t->srv) t->srv->Release();
    if (t->tex) t->tex->Release();
    delete t;
}

// ---- Direct3D 6 state --------------------------------------------------------------------------
static float AsFloat(uint32_t v) { float f; memcpy(&f, &v, 4); return f; }
void SetRenderState6(uint32_t s, uint32_t v) {
    LOCKED;
    GameState& g = g_gs;
    switch (s) {
    case D3DRENDERSTATE_ZENABLE: g.zenable = v; break;
    case D3DRENDERSTATE_ZWRITEENABLE: g.zwrite = v; break;
    case D3DRENDERSTATE_ZFUNC: g.zfunc = v; break;
    case D3DRENDERSTATE_ALPHABLENDENABLE: g.blend = v; break;
    case D3DRENDERSTATE_SRCBLEND: g.src = v; break;
    case D3DRENDERSTATE_DESTBLEND: g.dst = v; break;
    case D3DRENDERSTATE_ALPHATESTENABLE: g.atest = v; break;
    case D3DRENDERSTATE_ALPHAFUNC: g.afunc = v; break;
    case D3DRENDERSTATE_ALPHAREF: g.aref = v; break;
    case D3DRENDERSTATE_COLORKEYENABLE: g.colorkey = v; break;
    case D3DRENDERSTATE_CULLMODE: g.cull = v; break;
    case D3DRENDERSTATE_FILLMODE: g.fill = v; break;
    case D3DRENDERSTATE_ZBIAS: g.zbias = v; break;
    case D3DRENDERSTATE_FOGENABLE: g.fog = v; break;
    case D3DRENDERSTATE_FOGTABLEMODE: g.fogmode = v; break;
    case D3DRENDERSTATE_FOGCOLOR: g.fogcolor = v; break;
    case D3DRENDERSTATE_FOGTABLESTART: g.fogstart = AsFloat(v); break;
    case D3DRENDERSTATE_FOGTABLEEND: g.fogend = AsFloat(v); break;
    case D3DRENDERSTATE_FOGTABLEDENSITY: g.fogdensity = AsFloat(v); break;
    case D3DRENDERSTATE_SPECULARENABLE: g.specular = v; break;
    case D3DRENDERSTATE_TEXTUREFACTOR: g.tfactor = v; break;
    default: break;
    }
}
void SetTextureStageState6(uint32_t stage, uint32_t type, uint32_t v) {
    LOCKED;
    if (stage >= 2) { if (type == D3DTSS_COLOROP && v != D3DTOP_DISABLE) LogOnce("stage2", "note: texture stage %u used - only two stages are drawn", stage); return; }
    Stage& s = g_gs.st[stage];
    switch (type) {
    case D3DTSS_COLOROP: s.colorop = v; break;
    case D3DTSS_COLORARG1: s.carg1 = v; break;
    case D3DTSS_COLORARG2: s.carg2 = v; break;
    case D3DTSS_ALPHAOP: s.alphaop = v; break;
    case D3DTSS_ALPHAARG1: s.aarg1 = v; break;
    case D3DTSS_ALPHAARG2: s.aarg2 = v; break;
    case D3DTSS_TEXCOORDINDEX: s.texcoord = v; break;
    case D3DTSS_ADDRESS: s.addrU = s.addrV = v; break;
    case D3DTSS_ADDRESSU: s.addrU = v; break;
    case D3DTSS_ADDRESSV: s.addrV = v; break;
    case D3DTSS_MAGFILTER: s.mag = v; break;
    case D3DTSS_MINFILTER: s.min = v; break;
    case D3DTSS_MIPFILTER: s.mip = v; break;
    default: break;
    }
}
void SetTexture(uint32_t stage, Tex* t, bool keyed) {
    LOCKED;
    if (stage < 2) { g_gs.st[stage].tex = t; g_gs.st[stage].keyed = keyed; }
}
void SetViewport(int x, int y, int w, int h, float, float) {
    LOCKED;
    g_gs.vpX = x; g_gs.vpY = y; g_gs.vpW = w > 0 ? w : 1; g_gs.vpH = h > 0 ? h : 1;
}

void BeginScene() { LOCKED; ResetDrawStateCache(); if (g_ready) BindGameTarget(); }
void EndScene() {}

void DrawPrimitiveTL(uint32_t prim, uint32_t fvf, const void* verts, uint32_t count) {
    LOCKED;
    if (!g_ready || !verts || !count) return;
    const Vtx* v = ConvertVerts(fvf, verts, count);
    Pipe p; GamePipe(p);
    TraceDraw(p, v, count);
    bool ui = UiActive() && ((!p.zenable && !p.zwrite) || !g_fxActive);   // menu-mode draws all go to the UI target (some prompt draws are depth-tested; at RS!=100 a split across targets shows as duplicated, mis-scaled elements)
    if (ui) p.uiAlpha = 1;
    Apply(p);
    NoteCover(v, count, p.blend || !p.zwrite);
    if (ui) { BindUiTarget(); ApplyViewportFit(g_gs.vpX, g_gs.vpY, g_gs.vpW, g_gs.vpH); }
    else { BindGameTarget(); ApplyViewport(g_gs.vpX, g_gs.vpY, g_gs.vpW, g_gs.vpH); }
    Draw(prim, v, count, nullptr, 0);
}
void DrawIndexedPrimitiveTL(uint32_t prim, uint32_t fvf, const void* verts, uint32_t nverts, const uint16_t* idx, uint32_t nidx) {
    LOCKED;
    if (!g_ready || !verts || !nverts || !idx || !nidx) return;
    const Vtx* v = ConvertVerts(fvf, verts, nverts);
    Pipe p; GamePipe(p);
    TraceDraw(p, v, nverts);
    bool ui = UiActive() && ((!p.zenable && !p.zwrite) || !g_fxActive);   // menu-mode draws all go to the UI target (some prompt draws are depth-tested; at RS!=100 a split across targets shows as duplicated, mis-scaled elements)
    if (ui) p.uiAlpha = 1;
    Apply(p);
    NoteCover(v, nverts, p.blend || !p.zwrite);
    if (ui) { BindUiTarget(); ApplyViewportFit(g_gs.vpX, g_gs.vpY, g_gs.vpW, g_gs.vpH); }
    else { BindGameTarget(); ApplyViewport(g_gs.vpX, g_gs.vpY, g_gs.vpW, g_gs.vpH); }
    Draw(prim, v, nverts, idx, nidx);
}

// Part of the screen cleared: a quad that writes colour and/or depth
static void ClearRect(const D3DRECT& r, uint32_t flags, uint32_t color, float z) {
    Pipe p; Pipe2D(p, nullptr, false, false, false);
    bool depth = (flags & D3DCLEAR_ZBUFFER) != 0;
    p.zenable = 0; p.zwrite = depth; p.zfunc = D3DCMP_ALWAYS;
    Apply(p);
    if (!(flags & D3DCLEAR_TARGET)) {   // depth only: no colour writes
        D3D11_BLEND_DESC d = {}; d.RenderTarget[0].RenderTargetWriteMask = 0;
        static ID3D11BlendState* noColor = nullptr;
        if (!noColor) g_dev->CreateBlendState(&d, &noColor);
        g_ctx->OMSetBlendState(noColor, nullptr, 0xffffffff);
    }
    DepthKey dk = {1, (uint8_t)depth, D3DCMP_ALWAYS, 0};
    g_ctx->OMSetDepthStencilState(GetDepth(dk), 0);
    BindGameTarget();
    ApplyViewport(0, 0, g_vw, g_vh);
    DrawQuad((float)r.x1, (float)r.y1, (float)r.x2, (float)r.y2, z, color | 0xff000000, 0, 0, 0, 0);
}

void Clear(uint32_t count, const D3DRECT* rects, uint32_t flags, uint32_t color, float z, uint32_t stencil) {
    LOCKED;
    if (!g_ready) return;
    D3DRECT full = {0, 0, g_vw, g_vh};
    if (!count || !rects) { count = 1; rects = &full; }
    for (uint32_t i = 0; i < count; i++) {
        const D3DRECT& r = rects[i];
        bool whole = r.x1 <= 0 && r.y1 <= 0 && r.x2 >= g_vw && r.y2 >= g_vh;
        if (whole) {
            if (flags & D3DCLEAR_TARGET) {
                float c[4] = {((color >> 16) & 255) / 255.f, ((color >> 8) & 255) / 255.f, (color & 255) / 255.f, 1};
                g_ctx->ClearRenderTargetView(g_rtv, c);
            }
            UINT df = ((flags & D3DCLEAR_ZBUFFER) ? D3D11_CLEAR_DEPTH : 0) | ((flags & D3DCLEAR_STENCIL) ? D3D11_CLEAR_STENCIL : 0);
            if (df) g_ctx->ClearDepthStencilView(g_dsv, df, z < 0 ? 0 : z > 1 ? 1 : z, (UINT8)stencil);
            if ((flags & D3DCLEAR_ZBUFFER) && g_depthOk) { float zero[4] = {0, 0, 0, 0}; g_ctx->ClearRenderTargetView(g_linRTV, zero); }
            g_rtDirty = true; g_gen++;
        } else if (r.x2 > r.x1 && r.y2 > r.y1) ClearRect(r, flags, color, z);
    }
}

// ---- 2D ----------------------------------------------------------------------------------------
void Blit(Tex* t, int texW, int texH, const RECT& src, const RECT& dst, bool blend) {
    LOCKED;
    if (!g_ready || !t) return;
    bool stretch = (src.right - src.left) != (dst.right - dst.left) || (src.bottom - src.top) != (dst.bottom - dst.top);
    bool smooth = g_cfg.smoothUI &&
        (stretch || g_scale != (double)(int)g_scale);
    // Transparent (colour key) texels have alpha 0. Scaled smoothly, edges get in-between alpha:
    // blend them, so outlines and letters keep their shape; unscaled, a plain cut-off is exact.
    bool ui = UiActive();   // frontend blits are menus/HUD/loading screens: native-fit target when upscaling
    Pipe p; Pipe2D(p, t, blend || smooth, true, smooth);
    p.cb.misc[0] = D3DCMP_GREATER; p.cb.fogParams[3] = smooth || blend ? 0.f : 0.5f;
    if (smooth) {                                       // output pixels per texel (in whichever target receives the blit)
        double useScale = ui ? g_fitScale : g_scale;
        double sw = src.right - src.left, dw = dst.right - dst.left;
        double k = sw > 0 ? useScale * dw / sw : useScale;
        if (k > 1.01) p.cb.misc[3] = (int)(k * 1000);
    }
    if (ui) p.uiAlpha = 1;
    Apply(p);
    if (ui) { BindUiTarget(); ApplyViewportFit(0, 0, g_vw, g_vh); }
    else { BindGameTarget(); ApplyViewport(0, 0, g_vw, g_vh); }
    if (blend && dst.right - dst.left >= g_vw * 0.9 && dst.bottom - dst.top >= g_vh * 0.9 && g_aoOk && g_aoDepth && !g_aoDone) g_aoCovered = true;
    float u0 = (float)src.left / texW, v0 = (float)src.top / texH, u1 = (float)src.right / texW, v1 = (float)src.bottom / texH;
    DrawQuad((float)dst.left, (float)dst.top, (float)dst.right, (float)dst.bottom, 0, 0xffffffff, u0, v0, u1, v1);
}

void Fill(const RECT* r, uint32_t argb) {
    LOCKED;
    if (!g_ready) return;
    if (!r || (r->left <= 0 && r->top <= 0 && r->right >= g_vw && r->bottom >= g_vh)) {
        float c[4] = {((argb >> 16) & 255) / 255.f, ((argb >> 8) & 255) / 255.f, (argb & 255) / 255.f, 1};
        g_ctx->ClearRenderTargetView(g_rtv, c);
        g_rtDirty = true; g_gen++;
        return;
    }
    Pipe p; Pipe2D(p, nullptr, false, false, false);
    if (UiActive()) p.uiAlpha = 1;
    Apply(p);
    if (UiActive()) { BindUiTarget(); ApplyViewportFit(0, 0, g_vw, g_vh); }
    else { BindGameTarget(); ApplyViewport(0, 0, g_vw, g_vh); }
    DrawQuad((float)r->left, (float)r->top, (float)r->right, (float)r->bottom, 0, argb | 0xff000000, 0, 0, 0, 0);
}

static void Resolve() {
    if (g_msaa > 1 && g_rtDirty) g_ctx->ResolveSubresource(g_rtResolve, 0, g_rt, 0, DXGI_FORMAT_B8G8R8A8_UNORM);
    g_rtDirty = false;
}

// Copies game pixels out of a mapped picture at output scale
static void CopyOut(const D3D11_MAPPED_SUBRESOURCE& m, const RECT& r, uint32_t* out, int pitch) {
    static Vec<int> xs;
    int w = r.right - r.left;
    xs.resize(w);
    for (int x = 0; x < w; x++) { int sx = (int)((r.left + x + 0.5) * g_scale); xs[x] = sx < 0 ? 0 : sx >= g_rtW ? g_rtW - 1 : sx; }
    bool direct = g_scale == 1.0;
    for (int y = r.top; y < r.bottom; y++) {
        int sy = direct ? y : (int)((y + 0.5) * g_scale); if (sy >= g_rtH) sy = g_rtH - 1; if (sy < 0) sy = 0;
        const uint32_t* row = (const uint32_t*)((const uint8_t*)m.pData + (size_t)sy * m.RowPitch);
        uint32_t* o = out + (size_t)(y - r.top) * pitch;
        if (direct) memcpy(o, row + r.left, (size_t)w * 4);
        else for (int x = 0; x < w; x++) o[x] = row[xs[x]];
    }
}

// Read-back without waiting: while the game keeps reading the screen, every present also copies
// the finished picture into one of two CPU-readable textures. A read then uses the newest copy
// (one frame old) instead of stopping until the graphics card has finished the current frame.
static Vec<uint32_t> g_cpuCopy; static uint32_t g_cpuGen = 0xffffffff;
static ID3D11Texture2D* g_ring[2]; static bool g_ringValid[2]; static int g_ringNext = 0, g_ringNewest = -1;
static DWORD g_lastRead = 0;
static ID3D11Texture2D* MakeStaging() {
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = g_rtW; d.Height = g_rtH; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* t = nullptr;
    if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &t))) return nullptr;
    return t;
}
static void RingRelease() {
    for (int i = 0; i < 2; i++) { if (g_ring[i]) g_ring[i]->Release(); g_ring[i] = nullptr; g_ringValid[i] = false; }
    g_ringNewest = -1;
}
static void RingCopy() {                    // called at present
    if (!g_lastRead || GetTickCount() - g_lastRead > 3000) { if (g_ring[0]) RingRelease(); return; }
    int i = g_ringNext;
    if (!g_ring[i]) g_ring[i] = MakeStaging();
    if (!g_ring[i]) return;
    Resolve();
    g_ctx->CopyResource(g_ring[i], g_rtResolve);
    g_ringValid[i] = true; g_ringNewest = i; g_ringNext ^= 1;
}

bool ReadBack(const RECT& r, uint32_t* out, int pitch, bool recentOk) {
    LOCKED;
    if (!g_ready || r.right <= r.left || r.bottom <= r.top) return false;
    g_lastRead = GetTickCount();
    D3D11_MAPPED_SUBRESOURCE m;
    if (recentOk && g_ringNewest >= 0 && g_ringValid[g_ringNewest]) {
        ID3D11Texture2D* t = g_ring[g_ringNewest];
        if (SUCCEEDED(g_ctx->Map(t, 0, D3D11_MAP_READ, 0, &m))) { CopyOut(m, r, out, pitch); g_ctx->Unmap(t, 0); return true; }
    }
    // The game may read the screen in hundreds of small pieces (popups save the picture behind
    // them): fetch the picture once and answer every piece from that copy until something is drawn.
    if (g_cpuGen != g_gen || g_cpuCopy.size() != g_rtW * g_rtH) {
        if (!g_staging) g_staging = MakeStaging();
        if (!g_staging) return false;
        Resolve();
        g_ctx->CopyResource(g_staging, g_rtResolve);
        if (FAILED(g_ctx->Map(g_staging, 0, D3D11_MAP_READ, 0, &m))) return false;
        g_cpuCopy.resize(g_rtW * g_rtH);
        for (int y = 0; y < g_rtH; y++) memcpy(g_cpuCopy.p + (size_t)y * g_rtW, (const uint8_t*)m.pData + (size_t)y * m.RowPitch, (size_t)g_rtW * 4);
        g_ctx->Unmap(g_staging, 0);
        g_cpuGen = g_gen;
    }
    D3D11_MAPPED_SUBRESOURCE c;
    c.pData = g_cpuCopy.p; c.RowPitch = g_rtW * 4; c.DepthPitch = 0;
    CopyOut(c, r, out, pitch);
    return true;
}

// ---- overlay (QoL text and menus, drawn at output resolution) ----------------------------------
struct OvQuad { Tex* t; int x, y, w, h; uint32_t color; float ca, sa; };
static Vec<OvQuad> g_ov;
void OverlayClear() { LOCKED; g_ov.clear(); }
void OverlayAdd(Tex* t, int x, int y, int w, int h) { OverlayAddColor(t, x, y, w, h, 0xffffffff); }
void OverlayAddColor(Tex* t, int x, int y, int w, int h, uint32_t argb) { LOCKED; if (t) g_ov.push({t, x, y, w, h, argb, 1.f, 0.f}); }
void OverlayAddQuad(Tex* t, int x, int y, int w, int h, float ca, float sa, uint32_t argb) { LOCKED; if (t) g_ov.push({t, x, y, w, h, argb, ca, sa}); }
void SetPresentCallback(void (*fn)()) { g_presentCb = fn; }
static struct { Tex* t; float x, y, w, h; int bright; } g_back;
void SetBackdrop(Tex* t, float x, float y, float w, float h, int brightness) { g_back = {t, x, y, w, h, brightness}; }

// ---- present -----------------------------------------------------------------------------------
static void ResizeIfNeeded() {
    if (g_cfg.fullscreen && g_cfg.outputW > 0) return;    // fixed output size, scaled by DXGI
    RECT c; GetClientRect(g_hwnd, &c);
    if (c.right <= 0 || c.bottom <= 0 || (c.right == g_outW && c.bottom == g_outH)) return;
    if (!g_cfg.fullscreen) return;                        // windowed: stretched, size stays
    g_ctx->OMSetRenderTargets(0, nullptr, nullptr);
    g_bbRTV->Release(); g_bbRTV = nullptr;
    if (FAILED(g_swap->ResizeBuffers(0, c.right, c.bottom, DXGI_FORMAT_UNKNOWN, 0))) { Log("swap chain resize failed"); }
    else { g_outW = c.right; g_outH = c.bottom; }
    ID3D11Texture2D* bb = nullptr;
    if (SUCCEEDED(g_swap->GetBuffer(0, IID_ID3D11Texture2D, (void**)&bb))) { g_dev->CreateRenderTargetView(bb, nullptr, &g_bbRTV); bb->Release(); }
    CreateTargets();
}

// One fullscreen scene pass into rtv (VSFullUV triangle + custom PS, AO-style direct Draw;
// Draw()/BindGeometry would reset the pixel shader to PSMain)
static void RunPass(ID3D11PixelShader* ps, ID3D11RenderTargetView* rtv, ID3D11ShaderResourceView* src, int w, int h,
                    float a = 0, float b = 0, float c = 0, ID3D11ShaderResourceView* src2 = nullptr) {
    // Unbind the previous target first: the source is usually that target's texture, and
    // D3D11 would silently unbind the SRV if it were still bound as an RTV.
    g_ctx->OMSetRenderTargets(0, nullptr, nullptr);
    Pipe p; Pipe2D(p, nullptr, false, false, true);
    p.srv[0] = src;
    p.srv[1] = src2 ? src2 : g_white;
    p.cb.post[0] = a; p.cb.post[1] = b; p.cb.post[2] = c;
    Apply(p);
    g_ctx->IASetInputLayout(nullptr);
    g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_ctx->VSSetShader(g_vsTier2, nullptr, 0);
    g_ctx->PSSetShader(ps, nullptr, 0);
    g_ctx->OMSetRenderTargets(1, &rtv, nullptr);
    D3D11_VIEWPORT v = {0, 0, (float)w, (float)h, 0, 1};
    g_ctx->RSSetViewports(1, &v);
    g_ctx->Draw(3, 0);
    g_cbValid = false;
}

// Waits until the next frame is due
static void LimitFrames() {
    static LARGE_INTEGER freq, next;
    if (g_cfg.fpsLimit <= 0) { next.QuadPart = 0; return; }
    if (!freq.QuadPart) {
        QueryPerformanceFrequency(&freq);
        typedef UINT(WINAPI * PeriodFn)(UINT);
        HMODULE mm = LoadLibraryA("winmm.dll");                 // 1 ms sleeps
        if (PeriodFn f = mm ? (PeriodFn)GetProcAddress(mm, "timeBeginPeriod") : nullptr) f(1);
    }
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    LONGLONG step = freq.QuadPart / g_cfg.fpsLimit;
    if (!next.QuadPart || now.QuadPart - next.QuadPart > step) next = now;
    while (now.QuadPart < next.QuadPart) {
        if ((next.QuadPart - now.QuadPart) * 1000 / freq.QuadPart >= 2) Sleep(1); else YieldProcessor();
        QueryPerformanceCounter(&now);
    }
    next.QuadPart += step;
}

void Present() {
    FlushDrawTrace();
    void (*cb)() = g_presentCb;
    if (cb) cb();                              // outside the lock: callbacks call back into us
    LimitFrames();
    LOCKED;
    if (!g_ready || !g_bbRTV) return;
    Resolve();
    // Tier 2 scene passes (before present/UI composite): SMAA or FXAA at native, then bloom chain
    ID3D11ShaderResourceView* sceneSRV = g_rtSRV;
    if (SmaaActive()) {
        float rt[4] = {1.f / g_rtW, 1.f / g_rtH, (float)g_rtW, (float)g_rtH};
        g_ctx->UpdateSubresource(g_smaaCB, 0, nullptr, rt, 0, 0);
        D3D11_VIEWPORT sv = {0, 0, (float)g_rtW, (float)g_rtH, 0, 1};
        g_ctx->RSSetViewports(1, &sv);
        g_ctx->IASetInputLayout(nullptr);
        g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        g_ctx->VSSetShader(g_vsTier2, nullptr, 0);
        g_ctx->PSSetConstantBuffers(0, 1, &g_smaaCB);
        static ID3D11BlendState* plainAA = nullptr;
        if (!plainAA) { D3D11_BLEND_DESC bd = {}; bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL; g_dev->CreateBlendState(&bd, &plainAA); }
        g_ctx->OMSetBlendState(plainAA, nullptr, 0xffffffff);
        ID3D11ShaderResourceView* none3[3] = {};
        struct SPass { ID3D11PixelShader* ps; ID3D11RenderTargetView* rtv; ID3D11ShaderResourceView* srv[3]; int n; };
        SPass passes[3] = {
            {g_psSmaaEdge, g_smaaEdgeRTV, {g_rtSRV, nullptr, nullptr}, 1},
            {g_psSmaaBlend, g_smaaWeightRTV, {g_smaaEdgeSRV, g_smaaAreaSRV, g_smaaSearchSRV}, 3},
            {g_psSmaaNeighbor, g_fxRTV, {g_rtSRV, g_smaaWeightSRV, nullptr}, 2},
        };
        for (auto& ps : passes) {
            g_ctx->OMSetRenderTargets(0, nullptr, nullptr);   // no RTV/SRV conflict: source may be the previous target
            g_ctx->PSSetShaderResources(0, 3, none3);
            g_ctx->PSSetShader(ps.ps, nullptr, 0);
            g_ctx->PSSetShaderResources(0, ps.n, ps.srv);
            g_ctx->OMSetRenderTargets(1, &ps.rtv, nullptr);
            g_ctx->Draw(3, 0);
        }
        g_ctx->PSSetShaderResources(0, 3, none3);
        sceneSRV = g_fxSRV;
    } else if (FxaaActive()) { RunPass(g_psFxaa, g_fxRTV, g_rtSRV, g_rtW, g_rtH); sceneSRV = g_fxSRV; }
    if (BloomActive()) {
        RunPass(g_psBright, g_bBrightRTV, sceneSRV, g_bloomW, g_bloomH, g_cfg.bloomThreshold, g_cfg.bloomKnee);
        RunPass(g_psDown, g_bL1RTV[0], g_bBrightSRV, g_bloom1W, g_bloom1H);
        RunPass(g_psBlurH, g_bL1RTV[1], g_bL1SRV[0], g_bloom1W, g_bloom1H);
        RunPass(g_psBlurV, g_bL1RTV[0], g_bL1SRV[1], g_bloom1W, g_bloom1H);
        RunPass(g_psDown, g_bL2RTV[0], g_bL1SRV[0], g_bloom2W, g_bloom2H);
        RunPass(g_psBlurH, g_bL2RTV[1], g_bL2SRV[0], g_bloom2W, g_bloom2H);
        RunPass(g_psBlurV, g_bL2RTV[0], g_bL2SRV[1], g_bloom2W, g_bloom2H);
        RunPass(g_psUp, g_bL1RTV[1], g_bL1SRV[0], g_bloom1W, g_bloom1H, 0, 0, g_cfg.bloomRadius, g_bL2SRV[0]);
        RunPass(g_psUp, g_bBlurBRTV, g_bBrightSRV, g_bloomW, g_bloomH, 0, 0, g_cfg.bloomRadius, g_bL1SRV[1]);
    }

    // the game's picture onto the swap chain, centred, with black bars
    g_ctx->OMSetRenderTargets(1, &g_bbRTV, nullptr);
    float black[4] = {0, 0, 0, 1};
    g_ctx->ClearRenderTargetView(g_bbRTV, black);
    D3D11_VIEWPORT v = {0, 0, (float)g_outW, (float)g_outH, 0, 1};
    g_ctx->RSSetViewports(1, &v);
    if (g_back.t) {   // ASI backdrop (redrawn main menu picture) behind the game's, output pixels
        Pipe b; Pipe2D(b, g_back.t, false, false, true);
        b.cb.vp[0] = 0; b.cb.vp[1] = 0; b.cb.vp[2] = (float)g_outW; b.cb.vp[3] = (float)g_outH;
        Apply(b);
        DrawQuad(g_back.x, g_back.y, g_back.x + g_back.w, g_back.y + g_back.h, 0, 0xff000000u | (uint32_t)g_back.bright * 0x10101u, 0, 0, 1, 1);
        g_back.t = nullptr;
    }
    Pipe p; Pipe2D(p, nullptr, false, false, false);
    // misc.z bits (present pipe only; GamePipe uses 0/1 for specular): 2 dither, 4 spatial upscale,
    // 8 native sharpen, 16 colour grade, 32 vignette, 64 bloom add, 4096 grain, 8192 gradient
    // noise, 16384 LUT grading (see PSMain)
    p.cb.misc[2] = (g_fxActive && g_cfg.dither ? 2 : 0) | (g_cfg.renderScale < 100 ? 4 : (g_fxActive && g_cfg.sharpen ? 8 : 0)) |
                    (g_fxActive && g_cfg.colorGrade ? 16 : 0) | (g_fxActive && g_cfg.vignette ? 32 : 0) | (BloomActive() ? 64 : 0) |
                    (g_fxActive && g_cfg.filmGrain ? 4096 : 0) | (g_fxActive && g_cfg.filmGrain && g_cfg.grainNoise ? 8192 : 0) |
                    (LutActive() ? 16384 : 0) |
                    (g_cfg.bloomView > 0 && BloomActive() ? 128 : 0) | (g_cfg.renderScale > 100 ? 512 : 0);
    p.srv[0] = sceneSRV;
    if (LutActive()) { p.srv[2] = g_lutSRV; p.smp[1].filter = 1; }   // trilinear LUT lookup
    p.cb.lut[0] = g_cfg.lutStrength / 100.f;
    if (g_fxActive && g_cfg.filmGrain) {
        p.cb.post[0] = g_cfg.grainSize;
        p.cb.post[1] = g_cfg.grainResponse;
        p.cb.post[2] = g_cfg.grainShadows ? 1.f : 0.f;
    }
    p.cb.tex[3] = g_cfg.renderScale / 100.f;   // supersample factor for the downsample kernel
    if (BloomActive()) {
        int mode = g_cfg.bloomView;
        p.srv[1] = mode == 2 ? g_bBrightSRV : mode == 3 ? g_bL1SRV[1] : g_bBlurBSRV;
        p.smp[1].filter = 1;
        p.cb.post[3] = g_cfg.bloomStrength;
    }
    p.cb.vp[2] = (float)g_outW; p.cb.vp[3] = (float)g_outH;
    p.cb.tex[1] = (float)g_cfg.upscaleKernel;   // spatial upscale kernel choice (RenderScale < 100)
    p.cb.grade[0] = g_cfg.gradeGamma;
    p.cb.grade[1] = g_cfg.gradeLift;
    p.cb.grade[2] = g_cfg.gradeGain;
    p.cb.grade[3] = g_cfg.sharpenStrength / 100.f;
    p.cb.lm[3] = (float)(GetTickCount() & 1023) * 0.013f;   // film-grain animation seed
    p.cb.tone[0] = g_cfg.exposure;
    p.cb.tone[1] = g_cfg.toneMap ? 1.f : 0.f;
    if (g_fxActive && (g_cfg.toneMap || g_cfg.exposure != 1.f)) p.cb.misc[2] |= 256;
    {
        static int lastMisc = -1; static float lastGrade[4];
        if (p.cb.misc[2] != lastMisc || memcmp(p.cb.grade, lastGrade, sizeof(lastGrade))) {
            lastMisc = p.cb.misc[2];
            memcpy(lastGrade, p.cb.grade, sizeof(lastGrade));
            Log("present: bits %x (sharpen %d), grade gamma %.2f lift %.2f gain %.2f sharpen %.2f",
                p.cb.misc[2], (p.cb.misc[2] & 8) ? 1 : 0, lastGrade[0], lastGrade[1], lastGrade[2], lastGrade[3]);
        }
    }
    p.cb.s0[0] = D3DTOP_SELECTARG1; p.cb.s0[1] = D3DTA_TEXTURE; p.cb.s0[3] = D3DTOP_SELECTARG1; p.cb.s0b[0] = D3DTA_TEXTURE;
    Apply(p);
    float x0 = (float)g_fitOffX, y0 = (float)g_fitOffY;
    DrawQuad(x0, y0, x0 + g_vw * g_fitScale, y0 + g_vh * g_fitScale, 0, 0xffffffff, 0, 0, 1, 1);
    if (UiActive()) {   // native-res game HUD/menus over the upscaled scene, then clear for next frame
        LogOnce("uicomp", "ui composite: virtual %dx%d fit %.3f scale %.3f ui %dx%d rt %dx%d out %dx%d fitOff %d,%d", g_vw, g_vh, g_fitScale, g_scale, g_uiW, g_uiH, g_rtW, g_rtH, g_outW, g_outH, (int)g_fitOffX, (int)g_fitOffY);
        Tex uit = {g_uiTex, g_uiSRV, g_uiW, g_uiH, false};   // Pipe2D with a texture: MODULATE (null texture would select diffuse=white)
        Pipe u; Pipe2D(u, &uit, true, false, false);
        u.cb.vp[2] = (float)g_outW; u.cb.vp[3] = (float)g_outH;
        Apply(u);
        g_ctx->OMSetBlendState(GetBlend(BlendKey{1, 0, 0, 1}), nullptr, 0xffffffff);   // premultiplied composite (UI rgb is premultiplied over transparent)
        DrawQuad(x0, y0, x0 + g_vw * g_fitScale, y0 + g_vh * g_fitScale, 0, 0xffffffff, 0, 0, 1, 1);
        float zero[4] = {0, 0, 0, 0};
        g_ctx->ClearRenderTargetView(g_uiRTV, zero);
    }
    // overlay quads (premultiplied alpha)
    if (g_ov.size()) {
        BlendKey bk = {1, 0, 0, 1};
        for (auto& q : g_ov) {
            Pipe o; Pipe2D(o, q.t, true, false, false);
            if (g_cfg.dither) o.cb.misc[2] = 2;   // dither movie overlays too (transcoded movies band badly)
            o.cb.vp[2] = (float)g_outW; o.cb.vp[3] = (float)g_outH;
            Apply(o);
            g_ctx->OMSetBlendState(GetBlend(bk), nullptr, 0xffffffff);
            if (q.sa == 0.f && q.ca == 1.f) {
                DrawQuad((float)q.x, (float)q.y, (float)(q.x + q.w), (float)(q.y + q.h), 0, q.color, 0, 0, 1, 1);
            } else {   // rotated quad around its centre
                Vtx v[4];
                float hw = q.w * 0.5f, hh = q.h * 0.5f;
                float mx = q.x + hw, my = q.y + hh;
                const float lx[4] = {-hw, hw, hw, -hw}, ly[4] = {-hh, -hh, hh, hh};
                const float uu[4] = {0, 1, 1, 0}, vv[4] = {0, 0, 1, 1};
                for (int k = 0; k < 4; k++) {
                    float rx = lx[k] * q.ca - ly[k] * q.sa, ry = lx[k] * q.sa + ly[k] * q.ca;
                    v[k] = Vtx{mx + rx - 0.5f, my + ry - 0.5f, 0, 1, q.color, 0xff000000, uu[k], vv[k], uu[k], vv[k]};
                }
                uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
                Draw(D3DPT_TRIANGLELIST, v, 4, idx, 6);
            }
        }
    }
    ID3D11ShaderResourceView* none[3] = {};
    g_ctx->PSSetShaderResources(0, 3, none);
    RingCopy();
    HRESULT hr = g_swap->Present(g_cfg.vsync ? 1 : 0, 0);
    if (FAILED(hr)) LogOnce("presentfail", "Present failed %08lx (reason %08lx)", hr, g_dev->GetDeviceRemovedReason());
    ResizeIfNeeded();
    g_aoDone = false; g_aoDepth = false; g_aoCovered = false;
    BindGameTarget();
}

// ---- ambient occlusion -------------------------------------------------------------------------
void SetProjection(float fx, float fy, float cx, float cy) {
    LOCKED;
    g_proj[0] = fx; g_proj[1] = fy; g_proj[2] = cx; g_proj[3] = cy;
}

void SetFlashlight(const float* pos, const float* col, float range, float inner, bool on, const float* camPos, const float* basis9, bool muzzle) {
    LOCKED;
    if (on && !g_compiled) LogOnce("flshade", "flashlight fix: needs shaders compiled from source (BuiltinShaders=1 disables it)");
    g_flOn = on;
    g_flMuzzle = on && muzzle;
    // camera basis is kept even with the light off: other per-draw diagnostics reconstruct
    // world positions with it (bigdraw world-centre identity)
    if (camPos) memcpy(g_flCam, camPos, sizeof(g_flCam));
    if (basis9) memcpy(g_flBasis, basis9, sizeof(g_flBasis));
    if (!on) return;
    if (pos) memcpy(g_flPos, pos, sizeof(g_flPos));
    if (col) memcpy(g_flCol, col, sizeof(g_flCol));
    g_flRange = range;
    g_flInner = inner;
    static int viewLogged = -1;
    if (g_cfg.flashlightView > 0 && g_cfg.flashlightView != viewLogged) {
        viewLogged = g_cfg.flashlightView;
        auto blen = [](int o) { return sqrtf(g_flBasis[o] * g_flBasis[o] + g_flBasis[o + 1] * g_flBasis[o + 1] + g_flBasis[o + 2] * g_flBasis[o + 2]); };
        Log("flashlight view %d: light pos %.1f %.1f %.1f range %.2f inner %.2f colour %.2f %.2f %.2f; cam %.1f %.1f %.1f (%.0f from light); proj %.0f %.0f %.0f %.0f; inv-basis lengths %.3f %.3f %.3f",
            g_cfg.flashlightView, g_flPos[0], g_flPos[1], g_flPos[2], g_flRange, g_flInner, g_flCol[0], g_flCol[1], g_flCol[2],
            g_flCam[0], g_flCam[1], g_flCam[2],
            sqrtf((g_flPos[0] - g_flCam[0]) * (g_flPos[0] - g_flCam[0]) + (g_flPos[1] - g_flCam[1]) * (g_flPos[1] - g_flCam[1]) + (g_flPos[2] - g_flCam[2]) * (g_flPos[2] - g_flCam[2])),
            g_proj[0], g_proj[1], g_proj[2], g_proj[3], blen(0), blen(3), blen(6));
    }
}

// True while a menu/pause prompt is on the engine's prompt stack: the world is
// frozen and the menu is drawn over it, so shading it with AO only disturbs the
// menu backdrop.
static bool MenuOnStack() {
    uint8_t* eng = SwatEnginePtr();
    if (!eng || !Readable(eng, 0x740)) return false;
    uint8_t* mgr = *(uint8_t**)(eng + 0x73c);
    return mgr && Readable(mgr, 0x3c) && *(int*)(mgr + 0x38) > 0;
}

// Called once the 3D world of a frame is drawn, before the HUD
void ApplyAO() {
    LOCKED;
    if (!g_fxActive || !g_ready || !g_aoOk || g_aoDone || !g_aoDepth || !(g_proj[0] > 1) || !(g_proj[1] > 1)) return;
    g_aoDone = true;
    if (MenuOnStack()) { LogOnce("aomenu", "ambient occlusion: left out while a menu is up"); return; }
    if (g_aoCovered) { LogOnce("aocover", "ambient occlusion: left out while the screen is covered (flashbang)"); return; }
    int aoW = g_aoW > 0 ? g_aoW : g_rtW, aoH = g_aoH > 0 ? g_aoH : g_rtH;
    int stepX = aoW > 0 ? (g_rtW + aoW - 1) / aoW : 1;
    int stepY = aoH > 0 ? (g_rtH + aoH - 1) / aoH : 1;
    int step = stepX > stepY ? stepX : stepY; if (step < 1) step = 1;
    float cb[16] = {(float)(g_proj[0] * g_scale), (float)(g_proj[1] * g_scale), (float)(g_proj[2] * g_scale), (float)(g_proj[3] * g_scale),
                    (float)g_cfg.aoRadius, g_cfg.aoView == 2 ? -1.f : g_cfg.aoStrength / 100.f, (float)g_rtW, (float)g_rtH,
                    (float)aoW, (float)aoH, (float)step, (float)g_cfg.aoFadeStart,
                    (float)g_cfg.aoFadeEnd, g_cfg.aoShadowTint / 100.f, 0, 0};
    g_ctx->UpdateSubresource(g_aoCB, 0, nullptr, cb, 0, 0);
    D3D11_VIEWPORT v = {0, 0, (float)g_rtW, (float)g_rtH, 0, 1};
    g_ctx->RSSetViewports(1, &v);
    RastKey rk = {D3DCULL_NONE, D3DFILL_SOLID, {0, 0}, 0};
    g_ctx->RSSetState(GetRast(rk));
    DepthKey dk = {0, 0, D3DCMP_ALWAYS, 0};
    g_ctx->OMSetDepthStencilState(GetDepth(dk), 0);
    g_ctx->IASetInputLayout(nullptr);
    g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_ctx->VSSetShader(g_vsFull, nullptr, 0);
    g_ctx->PSSetConstantBuffers(0, 1, &g_aoCB);
    ID3D11ShaderResourceView* none[3] = {};
    // 1: occlusion per pixel
    g_ctx->OMSetRenderTargets(1, &g_aoRTV, nullptr);
    BlendKey off = {0, D3DBLEND_ONE, D3DBLEND_ZERO, 0};
    static ID3D11BlendState* plain = nullptr;
    if (!plain) { D3D11_BLEND_DESC d = {}; d.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL; g_dev->CreateBlendState(&d, &plain); }
    (void)off;
    g_ctx->OMSetBlendState(plain, nullptr, 0xffffffff);
    ID3D11ShaderResourceView* s1[1] = {g_linSRV};
    g_ctx->PSSetShaderResources(0, 1, s1);
    { D3D11_VIEWPORT av = {0, 0, (float)aoW, (float)aoH, 0, 1}; g_ctx->RSSetViewports(1, &av); }   // compute pass at AO resolution
    g_ctx->PSSetShader(g_psAO, nullptr, 0);
    g_ctx->Draw(3, 0);
    // 2: smoothed, tinted into the picture
    g_ctx->PSSetShaderResources(0, 3, none);
    g_ctx->RSSetViewports(1, &v);
    g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
    static ID3D11BlendState* mul = nullptr;
    if (!mul) {
        D3D11_BLEND_DESC d = {};
        D3D11_RENDER_TARGET_BLEND_DESC& r = d.RenderTarget[0];
        r.BlendEnable = TRUE; r.SrcBlend = D3D11_BLEND_ZERO; r.DestBlend = D3D11_BLEND_SRC_COLOR; r.BlendOp = D3D11_BLEND_OP_ADD;
        r.SrcBlendAlpha = D3D11_BLEND_ZERO; r.DestBlendAlpha = D3D11_BLEND_ONE; r.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        r.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
        g_dev->CreateBlendState(&d, &mul);
    }
    g_ctx->OMSetBlendState(g_cfg.aoView ? plain : mul, nullptr, 0xffffffff);   // view only: the shading replaces the picture
    ID3D11ShaderResourceView* s2[2] = {g_aoSRV, g_linSRV};
    g_ctx->PSSetShaderResources(0, 2, s2);
    g_ctx->PSSetShader(g_psAOApply, nullptr, 0);
    g_ctx->Draw(3, 0);
    g_ctx->PSSetShaderResources(0, 3, none);
    g_cbValid = false;
    g_rtDirty = true; g_gen++;
    BindGameTarget();
    static bool logged;
    static int samples;
    static DWORD lastSample;
    if (!logged || (samples < 4 && GetTickCount() - lastSample > 15000)) {
        // what the distances look like (world units): the screen centre, read back once in a while
        logged = true; samples++; lastSample = GetTickCount();
        float dist = -1;
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = d.Height = 1; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_R32_FLOAT; d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ID3D11Texture2D* st = nullptr;
        if (SUCCEEDED(g_dev->CreateTexture2D(&d, nullptr, &st))) {
            D3D11_BOX b = {(UINT)(g_rtW / 2), (UINT)(g_rtH / 2), 0, (UINT)(g_rtW / 2 + 1), (UINT)(g_rtH / 2 + 1), 1};
            g_ctx->CopySubresourceRegion(st, 0, 0, 0, 0, g_lin, 0, &b);
            D3D11_MAPPED_SUBRESOURCE m;
            if (SUCCEEDED(g_ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) { dist = *(float*)m.pData; g_ctx->Unmap(st, 0); }
            st->Release();
        }
        Log("ambient occlusion: drawn (focal length %.0f, %dx%d, distance at the crosshair %.0f)", g_proj[0], g_rtW, g_rtH, dist);
    }
}


void TraceState() {
    if (!Tracing()) return;
    const GameState& g = g_gs;
    TraceLog("STATE z %u zwrite %u zfunc %u | blend %u src %u dst %u | atest %u afunc %u aref %u | colorkey %u | cull %u fill %u zbias %u",
             g.zenable, g.zwrite, g.zfunc, g.blend, g.src, g.dst, g.atest, g.afunc, g.aref, g.colorkey, g.cull, g.fill, g.zbias);
    TraceLog("STATE fog %u mode %u color %08x start %g end %g density %g | specular %u | tfactor %08x",
             g.fog, g.fogmode, g.fogcolor, g.fogstart, g.fogend, g.fogdensity, g.specular, g.tfactor);
    for (int i = 0; i < 2; i++) {
        const Stage& s = g.st[i];
        TraceLog("STATE stage %d: colorop %u (arg1 %u arg2 %u) alphaop %u (arg1 %u arg2 %u) texcoord %u addr %u/%u mag %u min %u mip %u | texture %s key %d",
                 i, s.colorop, s.carg1, s.carg2, s.alphaop, s.aarg1, s.aarg2, s.texcoord, s.addrU, s.addrV, s.mag, s.min, s.mip, s.tex ? "yes" : "none", s.keyed);
    }
    TraceLog("STATE viewport %d,%d %dx%d", g.vpX, g.vpY, g.vpW, g.vpH);
}

}  // namespace be
