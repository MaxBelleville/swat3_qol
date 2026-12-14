// HLSL for the D3D11 backend: one vertex shader for DirectX 6 screen-space vertices and one "uber"
// pixel shader emulating two texture stages, alpha test, specular and fog.
#pragma once
static const char kShaderSrc[] = R"HLSL(
cbuffer Frame : register(b0) {
    float4 g_vp;         // viewport x, y, width, height (render-target pixels)
    float4 g_fogColor;
    float4 g_fogParams;  // start, end, density, alpha reference (0..1)
    float4 g_tfactor;
    int4   g_s0;         // stage 0: colour op, colour arg1, colour arg2, alpha op
    int4   g_s0b;        //          alpha arg1, alpha arg2, texcoord index, unused
    int4   g_s1;         // stage 1, same layout
    int4   g_s1b;
    int4   g_misc;       // alpha test func (0 = off, else D3DCMP 1..8), fog mode (0 off, 1 vertex, 2 exp, 3 exp2, 4 linear), specular add,
                         // sharp scaling of stage 0 (output pixels per texel x 1000, 0 = off)
    float4 g_flPos;      // player flashlight: world pos xyz, range
    float4 g_flCol;      // flashlight colour rgb, enabled (0/1)
    float4 g_flCam;      // camera world pos xyz (world reconstruction + normal flip), w = light inner radius
    float4 g_flR, g_flU, g_flF;  // camera right/up/forward axes in world space
    float4 g_flProj;     // focal x, y, centre x, y in game pixels
    float4 g_grade;      // present grade: gamma, lift, gain, sharpen strength
    float4 g_tone;       // present tone: exposure, filmic curve on (0/1), -, -
};
Texture2D    g_t0 : register(t0);
Texture2D    g_t1 : register(t1);
SamplerState g_smp0 : register(s0);
SamplerState g_smp1 : register(s1);

struct VSIn  { float4 pos : POSITION; float4 dif : COLOR0; float4 spec : COLOR1; float2 uv0 : TEXCOORD0; float2 uv1 : TEXCOORD1; float3 ft : TEXCOORD4; };
struct VSOut { float4 pos : SV_Position; float4 dif : COLOR0; float4 spec : COLOR1; float2 uv0 : TEXCOORD0; float2 uv1 : TEXCOORD1; float lin : TEXCOORD2; float3 world : TEXCOORD3; float3 ft : TEXCOORD4; };
// second output: distance from the camera (for ambient occlusion); written only by solid 3D drawing
struct PSOut { float4 c : SV_Target0; float lin : SV_Target1; };

// Vertices arrive in DirectX 6 screen space: x, y in pixels (pixel centres on integers), z the
// depth value, w the reciprocal of the homogeneous w.
// 1999 hardware rasterised these exactly where they are: no clipping against the near/far planes
// (depth saturates) and no rejection of a negative w. SWAT 3 relies on that: mirror reflections
// are drawn with z slightly above 1 and negative reciprocal w. So only the magnitude of w is used
// (it weights the perspective-correct interpolation), and depth clipping is off (depth clamps).
VSOut VSMain(VSIn i) {
    VSOut o;
    float w = 1.0;
    float rhw = abs(i.pos.w);
    if (rhw > 0.0000001) w = 1.0 / rhw;
    float x = (i.pos.x + 0.5 - g_vp.x) / g_vp.z * 2.0 - 1.0;
    float y = 1.0 - (i.pos.y + 0.5 - g_vp.y) / g_vp.w * 2.0;
    o.pos = float4(x * w, y * w, i.pos.z * w, w);
    o.dif = i.dif;
    o.spec = i.spec;
    o.uv0 = i.uv0;
    o.uv1 = i.uv1;
    o.lin = w;            // interpolated in perspective, this is the true distance at each pixel
    // world position of this vertex (for the per-pixel flashlight term)
    float3 wp = float3(0, 0, 0);
    if (g_flProj.x > 1.0 && g_flProj.y > 1.0) {
        float vx = (i.pos.x + 0.5 - g_vp.x - g_flProj.z) / g_flProj.x * w;
        float vy = (g_flProj.w - (i.pos.y + 0.5 - g_vp.y)) / g_flProj.y * w;
        wp = g_flCam.xyz + g_flR.xyz * vx + g_flU.xyz * vy + g_flF.xyz * w;
    }
    o.world = wp;
    o.ft = i.ft;          // game's own per-vertex flashlight term (computed on the CPU), for subtraction
    return o;
}

float4 PickArg(int a, float4 cur, float4 tex, float4 dif, float4 spec) {
    int sel = a & 15;
    float4 v = dif;
    if (sel == 1) v = cur;
    else if (sel == 2) v = tex;
    else if (sel == 3) v = g_tfactor;
    else if (sel == 4) v = spec;
    if ((a & 16) != 0) v = float4(1.0, 1.0, 1.0, 1.0) - v;
    if ((a & 32) != 0) v = v.aaaa;
    return v;
}

float4 Combine(int op, float4 a1, float4 a2, float4 cur, float4 tex, float4 dif) {
    float4 r = a1;
    if (op == 3) r = a2;
    else if (op == 4) r = a1 * a2;
    else if (op == 5) r = a1 * a2 * 2.0;
    else if (op == 6) r = a1 * a2 * 4.0;
    else if (op == 7) r = a1 + a2;
    else if (op == 8) r = a1 + a2 - 0.5;
    else if (op == 9) r = (a1 + a2 - 0.5) * 2.0;
    else if (op == 10) r = a1 - a2;
    else if (op == 11) r = a1 + a2 - a1 * a2;
    else if (op == 12) r = lerp(a2, a1, dif.a);
    else if (op == 13) r = lerp(a2, a1, tex.a);
    else if (op == 14) r = lerp(a2, a1, g_tfactor.a);
    else if (op == 15) r = a1 + a2 * (1.0 - tex.a);
    else if (op == 16) r = lerp(a2, a1, cur.a);
    return saturate(r);
}

// The game's flashlight term at a world point (evaluator FUN_005712d0 + pure
// normal term): attenuation is full strength within the inner radius
// (g_flCam.w, 0 for the player flashlight), then 1-((d-inner)/(range-inner))^2,
// nothing below 0.01. (Diffuse path: props/actors.)
float3 FlashAt(float3 P, float3 N) {
    float3 L = g_flPos.xyz - P;
    float d2 = dot(L, L);
    float rr = g_flPos.w;
    if (d2 >= rr * rr) return float3(0, 0, 0);
    float d = sqrt(d2);
    float att = 1.0;
    if (d > g_flCam.w) {
        float span = rr - g_flCam.w; if (span <= 0.0) span = 1.0;
        float t = d - g_flCam.w;
        att = 1.0 - (t * t) / (span * span);
        if (att < 0.01) att = 0.0;
    }
    float ndl = max(dot(N, L * rsqrt(d2 + 1e-4)), 0.0);
    return g_flCol.rgb * (att * ndl);
}

// Runtime lightmap dynamic term (FUN_0057fd50, called by FUN_0057f910): per sample the
// game adds colour*255*max(0, 1-d^2/range^2) to the texel - NO normal term and NO inner
// radius (those are only in the editor builder's wrapper FUN_00565260). Samples are
// written 1:1 as page texels, so this is also the term to use for the sharp per-pixel
// replacement on lightmap (BSP) surfaces.
float3 FlashAtLM(float3 P) {
    float3 L = g_flPos.xyz - P;
    float d2 = dot(L, L);
    float rr = g_flPos.w;
    if (d2 >= rr * rr) return float3(0, 0, 0);
    return g_flCol.rgb * (1.0 - d2 / (rr * rr));
}

// "Sharp bilinear": each texel is drawn as a crisp block; only the one output pixel where two
// texels meet is blended. Scaled 2D art and text keep even, sharp shapes at any scale.
float2 SharpUV(Texture2D t, float2 uv, float k) {
    float w, h;
    t.GetDimensions(w, h);
    float2 size = float2(w, h);
    float2 texel = uv * size;
    float2 fl = floor(texel);
    float2 cd = (texel - fl) - 0.5;
    float range = 0.5 - 0.5 / k;
    float2 f = (cd - clamp(cd, -range, range)) * k + 0.5;
    return (fl + f) / size;
}

// FSR1-style spatial upscale for the final present (misc.z 3/4): edge-clamped Catmull-Rom
// bicubic (4x4 taps, clamped to the surrounding 2x2 min/max to prevent ringing fringes)
// plus an RCAS-lite unsharp against the bilinear sample. Single-frame: no temporal history.
float CubicW(float t, int i) {
    float t2 = t * t, t3 = t2 * t;
    if (i == 0) return -0.5 * t3 + t2 - 0.5 * t;
    if (i == 1) return 1.5 * t3 - 2.5 * t2 + 1.0;
    if (i == 2) return -1.5 * t3 + 2.0 * t2 + 0.5 * t;
    return 0.5 * t3 - 0.5 * t2;
}
float4 UpscaleSample(Texture2D t, SamplerState s, float2 uv) {
    float tw, th;
    t.GetDimensions(tw, th);
    float2 size = float2(tw, th);
    float2 p = uv * size - 0.5;
    float2 ip = floor(p);
    float2 f = p - ip;
    float3 col = 0.0;
    float3 mn = float3(1e9, 1e9, 1e9), mx = float3(-1e9, -1e9, -1e9);
    [unroll] for (int y = -1; y <= 2; y++)
        [unroll] for (int x = -1; x <= 2; x++) {
            int2 cc = clamp(int2(ip) + int2(x, y), int2(0, 0), int2(size) - 1);
            float3 tap = t.Load(int3(cc, 0)).rgb;
            col += tap * (CubicW(f.x, x + 1) * CubicW(f.y, y + 1));
            if (x >= 0 && x <= 1 && y >= 0 && y <= 1) { mn = min(mn, tap); mx = max(mx, tap); }
        }
    col = clamp(col, mn, mx);
    float4 bilin = t.Sample(s, uv);
    col += 0.35 * (col - bilin.rgb);   // RCAS-lite sharpen
    return float4(saturate(col), bilin.a);
}

// CAS-lite sharpen for native-scale present (misc.z bit 8): unsharp against a 2-ring
// neighbourhood (weights sum to 1), clamped to the neighbourhood range widened a little
// (the tight clamp cancelled most of the effect on magnified, bilinear-smoothed textures).
float4 SharpenSample(Texture2D t, float2 uv) {
    float tw, th;
    t.GetDimensions(tw, th);
    int2 c = int2(uv * float2(tw, th));
    int2 lim = int2(tw, th) - 1;
    float4 ctr = t.Load(int3(c, 0));
    float3 avg = 0.0;
    float3 mn = ctr.rgb, mx = ctr.rgb;
    [unroll] for (int k = 0; k < 8; k++) {
        int2 o = (k == 0) ? int2(1, 0) : (k == 1) ? int2(-1, 0) : (k == 2) ? int2(0, 1) : (k == 3) ? int2(0, -1) :
                 (k == 4) ? int2(2, 0) : (k == 5) ? int2(-2, 0) : (k == 6) ? int2(0, 2) : int2(0, -2);
        float3 tap = t.Load(int3(clamp(c + o, int2(0, 0), lim), 0)).rgb;
        avg += tap * (k < 4 ? 0.15 : 0.10);
        mn = min(mn, tap); mx = max(mx, tap);
    }
    float k = g_grade.w > 0 ? g_grade.w : 0.35;
    float3 col = clamp(ctr.rgb + k * (ctr.rgb - avg), mn - 0.04, mx + 0.04);
    return float4(saturate(col), ctr.a);
}

// ---- Tier 2 scene passes (fullscreen triangle via VSFullUV; separate PS entries) --------------
// Bloom: conservative bright pass (smoothstep threshold - LDR 565-era images halo easily)
// + separable 9-tap gaussian blur at half res. FXAA-style single-pass AA (directional edge
// blend; no SMAA lookup tables): neighbours' luma range gates it, blend along the edge.
struct FullOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
FullOut VSFullUV(uint id : SV_VertexID) {
    float2 uv = float2((id << 1) & 2, id & 2);
    FullOut o;
    o.pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
    o.uv = uv;
    return o;
}
float4 BloomBrightPS(FullOut i) : SV_Target {
    float3 c = g_t0.Sample(g_smp0, i.uv).rgb;
    float lum = dot(c, float3(0.299, 0.587, 0.114));
    return float4(c * smoothstep(0.35, 0.65, lum), 1.0);
}
float4 BloomBlurCommon(FullOut i, float2 dir) {
    float tw, th;
    g_t0.GetDimensions(tw, th);
    int2 c = int2(i.uv * float2(tw, th));
    float3 col = g_t0.Load(int3(c, 0)).rgb * 0.227027;
    [unroll] for (int k = 1; k <= 4; k++) {
        float w = (k == 1) ? 0.1945946 : (k == 2) ? 0.1216216 : (k == 3) ? 0.05405406 : 0.02402403;
        int2 o = int2(dir * float(k));
        col += (g_t0.Load(int3(clamp(c + o, int2(0, 0), int2(tw, th) - 1), 0)).rgb +
                g_t0.Load(int3(clamp(c - o, int2(0, 0), int2(tw, th) - 1), 0)).rgb) * w;
    }
    return float4(col, 1.0);
}
float4 BloomBlurHPS(FullOut i) : SV_Target { return BloomBlurCommon(i, float2(1, 0)); }
float4 BloomBlurVPS(FullOut i) : SV_Target { return BloomBlurCommon(i, float2(0, 1)); }

float4 FxaaPS(FullOut i) : SV_Target {
    float tw, th;
    g_t0.GetDimensions(tw, th);
    float2 size = float2(tw, th);
    int2 c = int2(i.uv * size);
    float3 ctr = g_t0.Sample(g_smp0, i.uv).rgb;
    float3 nNW = g_t0.Load(int3(clamp(c + int2(-1, -1), int2(0, 0), int2(size) - 1), 0)).rgb;
    float3 nNE = g_t0.Load(int3(clamp(c + int2(1, -1), int2(0, 0), int2(size) - 1), 0)).rgb;
    float3 nSW = g_t0.Load(int3(clamp(c + int2(-1, 1), int2(0, 0), int2(size) - 1), 0)).rgb;
    float3 nSE = g_t0.Load(int3(clamp(c + int2(1, 1), int2(0, 0), int2(size) - 1), 0)).rgb;
    float lM = dot(ctr, float3(0.299, 0.587, 0.114));
    float lNW = dot(nNW, float3(0.299, 0.587, 0.114)), lNE = dot(nNE, float3(0.299, 0.587, 0.114));
    float lSW = dot(nSW, float3(0.299, 0.587, 0.114)), lSE = dot(nSE, float3(0.299, 0.587, 0.114));
    float mn = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float mx = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    float range = mx - mn;
    if (range < 0.0625) return float4(ctr, 1.0);
    float gx = (lNE + lSE) - (lNW + lSW);
    float gy = (lSW + lSE) - (lNW + lNE);
    float2 dir = float2(-gy, gx);
    float len = length(dir);
    if (len < 1e-5) return float4(ctr, 1.0);
    dir /= len;
    float2 stepv = dir / size;
    float3 eAvg = (g_t0.Sample(g_smp0, i.uv + stepv * 0.5).rgb + g_t0.Sample(g_smp0, i.uv - stepv * 0.5).rgb) * 0.5;
    float sub = clamp(range * 4.0, 0.0, 1.0) * 0.5;
    float3 res = lerp(ctr, eAvg, sub);
    float3 mn3 = min(ctr, min(min(nNW, nNE), min(nSW, nSE)));
    float3 mx3 = max(ctr, max(max(nNW, nNE), max(nSW, nSE)));
    return float4(saturate(clamp(res, mn3, mx3)), 1.0);
}

// Filmic tone curve (ACES approximation) for the fake-HDR present.
float3 ACESFilm(float3 x) {
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

PSOut PSMain(VSOut i) {
    float2 c0 = i.uv0;
    if (g_s0b.z == 1) c0 = i.uv1;
    float2 c1 = i.uv1;
    if (g_s1b.z == 0) c1 = i.uv0;
    if (g_misc.w > 1000) c0 = SharpUV(g_t0, c0, g_misc.w / 1000.0);
    float4 t0;
    if (g_misc.z & 4) t0 = UpscaleSample(g_t0, g_smp0, c0);
    else if (g_misc.z & 8) t0 = SharpenSample(g_t0, c0);
    else t0 = g_t0.Sample(g_smp0, c0);
    float4 t1 = g_t1.Sample(g_smp1, c1);
    float4 dif = i.dif;
    float4 spec = i.spec;
    float4 cur = dif;

    if (g_s0.x != 1) {
        float4 c = Combine(g_s0.x, PickArg(g_s0.y, cur, t0, dif, spec), PickArg(g_s0.z, cur, t0, dif, spec), cur, t0, dif);
        float4 a = cur;
        if (g_s0.w != 1) a = Combine(g_s0.w, PickArg(g_s0b.x, cur, t0, dif, spec), PickArg(g_s0b.y, cur, t0, dif, spec), cur, t0, dif);
        cur = float4(c.rgb, a.a);
        if (g_s1.x != 1) {
            float4 c2 = Combine(g_s1.x, PickArg(g_s1.y, cur, t1, dif, spec), PickArg(g_s1.z, cur, t1, dif, spec), cur, t1, dif);
            float4 a2 = cur;
            if (g_s1.w != 1) a2 = Combine(g_s1.w, PickArg(g_s1b.x, cur, t1, dif, spec), PickArg(g_s1b.y, cur, t1, dif, spec), cur, t1, dif);
            cur = float4(c2.rgb, a2.a);
        }
    }

    int af = g_misc.x;
    if (af != 0) {
        float a8 = floor(cur.a * 255.0 + 0.5);
        float r8 = floor(g_fogParams.w * 255.0 + 0.5);
        bool keep = true;
        if (af == 1) keep = false;
        else if (af == 2) keep = a8 < r8;
        else if (af == 3) keep = a8 == r8;
        else if (af == 4) keep = a8 <= r8;
        else if (af == 5) keep = a8 > r8;
        else if (af == 6) keep = a8 != r8;
        else if (af == 7) keep = a8 >= r8;
        if (!keep) discard;
    }

    if (g_misc.z == 1) cur.rgb = saturate(cur.rgb + spec.rgb);   // 2 = final-present dither (below), not specular

    // Player flashlight evaluated per pixel: the game places a point light at the aim
    // hit point but only evaluates it at polygon vertices (props/actors, i.ft path) or
    // at lightmap texels (BSP walls, g_flR.w path - see FsGrid below), so on big walls
    // the pool is a blurry interpolation. Subtract the game's interpolated term and
    // add the sharp per-pixel term.
    int flView = (g_misc.w >= 0 && g_misc.w <= 7) ? g_misc.w : 0;   // debug view (GamePipe only; 2D pipes use 0 or >1000 there)
    if (g_flCol.w > 0.5) {
        float3 N = cross(ddx(i.world), ddy(i.world));
        float nl2 = dot(N, N);
        if (nl2 > 1e-9) {
            N = N * rsqrt(nl2);
            if (dot(N, g_flCam.xyz - i.world) < 0) N = -N;
            float3 Fs = FlashAt(i.world, N);
            float3 FsLM = FlashAtLM(i.world);   // sharp term for the lightmap path (no normal term)
            float difLum = max(dot(dif.rgb, float3(0.3333, 0.3333, 0.3333)), 0.05);
            // Two ways the game can carry the dynamic term:
            //  - diffuse path (props/actors): per-vertex term in dif, subtracted via i.ft (CPU).
            //  - lightmap path (BSP walls, g_flR.w set by the backend): the term is baked into
            //    the stage-1 lightmap texels at runtime, so the game term reaching this pixel is
            //    the bilinear interpolation of FlashAt at the texel centres. Recompute that grid
            //    term (FsGrid) and replace it with the per-pixel Fs inside the lightmap.
            bool lmPath = g_flR.w > 0.5;
            float3 FsGrid = FsLM;
            if (lmPath) {
                float tw, th;
                g_t1.GetDimensions(tw, th);
                float2 tsize = float2(max(tw, 1.0), max(th, 1.0));
                float2 tc = c1 * tsize - 0.5;
                float2 tb = floor(tc);
                float2 tf = tc - tb;
                float3 dWdx = ddx(i.world); float3 dWdy = ddy(i.world);
                float dudx = ddx(c1.x), dvdx = ddx(c1.y), dudy = ddy(c1.x), dvdy = ddy(c1.y);
                float det = dudx * dvdy - dudy * dvdx;
                if (abs(det) > 1e-12) {
                    FsGrid = float3(0, 0, 0);
                    float2 co[4] = {float2(0, 0), float2(1, 0), float2(0, 1), float2(1, 1)};
                    float cw[4] = {(1 - tf.x) * (1 - tf.y), tf.x * (1 - tf.y), (1 - tf.x) * tf.y, tf.x * tf.y};
                    [unroll] for (int k = 0; k < 4; k++) {
                        float2 duv = (tb + co[k] + 0.5) / tsize - c1;
                        float3 off = (dWdx * (dvdy * duv.x - dudy * duv.y) + dWdy * (-dvdx * duv.x + dudx * duv.y)) / det;
                        FsGrid += FlashAtLM(i.world + off) * cw[k];
                    }
                }
            }
            float3 Fold = lmPath ? FsGrid : i.ft;   // the game term being replaced
            float3 FsShow = lmPath ? FsLM : Fs;     // sharp term for the path in use
            if (flView == 1) cur.rgb = saturate(FsShow);                   // only the sharp per-pixel term
            else if (flView == 2) cur.rgb = saturate(Fold);                // only the term being subtracted
            else if (flView == 3) { float3 d = FsShow - Fold; cur.rgb = float3(saturate(d.r), 0, saturate(-d.r)); }
            else if (flView == 4) cur.rgb = saturate(cur.rgb / difLum);    // only the texture*lightmap scale
            else if (flView == 5) cur.rgb = saturate(dif.rgb);             // only the game's own per-vertex diffuse (all lights)
            else if (flView == 6) cur.rgb = saturate(spec.rgb);            // only the game's per-vertex specular colour
            else if (flView == 7) cur.rgb = saturate(t1.rgb);              // only the stage-1 (lightmap) texture
            else if (lmPath) {
                float3 lmNew = saturate(t1.rgb - FsGrid + FsLM);
                float3 ratio = min(lmNew / max(t1.rgb, float3(0.03, 0.03, 0.03)), float3(10, 10, 10));
                float3 add = (FsLM - FsGrid) * t0.rgb * dif.rgb;
                float3 wgt = saturate(t1.rgb / 0.03);   // 1 where the lightmap ratio is meaningful, 0 at black
                cur.rgb = saturate(lerp(cur.rgb + add, cur.rgb * ratio, wgt));
            }
            else cur.rgb = saturate(cur.rgb + (Fs - i.ft) * (cur.rgb / difLum));
        }
    }

    // final-present grade/vignette (misc.z bits 16/32; present quad only - overlays use bit 2 only):
    // saturation + contrast, then a multiplicative vignette centred on the picture (c0 is quad UV)
    if (g_misc.z & 64) cur.rgb = saturate(cur.rgb + g_t1.Sample(g_smp1, c0).rgb * 0.35);   // bloom add (scene only, before grade/UI composite)
    if (g_misc.z & 16) {
        float3 g = cur.rgb * g_grade.z + g_grade.y;            // gain + lift
        float gam = g_grade.x > 0.05 ? g_grade.x : 1.0;
        cur.rgb = saturate(pow(saturate(g), gam));             // gamma (1 = off)
        float lum = dot(cur.rgb, float3(0.299, 0.587, 0.114));
        cur.rgb = saturate(lerp(float3(lum, lum, lum), cur.rgb, 1.15));
        // mild contrast with a matching lift: never darker than the input
        // (slope 1.04 needs lift >= 0.02 at the darkest end)
        cur.rgb = saturate((cur.rgb - 0.5) * 1.04 + 0.5 + 0.02);
    }
    if (g_misc.z & 32) {
        // gentle vignette: 0.88 at the corners, 0.97 at the edge midpoints (was 0.65)
        float2 vc = c0 - 0.5;
        cur.rgb *= saturate(1.0 - 0.12 * dot(vc, vc) * 2.0);
    }
    if (g_misc.z & 256) {   // fake HDR: exposure + optional filmic curve (present only)
        float3 x = cur.rgb * g_tone.x;
        if (g_tone.y != 0.0) x = ACESFilm(x);
        cur.rgb = saturate(x);
    }
    if (g_misc.z & 128) cur.rgb = saturate(g_t1.Sample(g_smp1, c0).rgb * 4.0);   // bloom-only debug view

    // final-present ordered dither (misc.z bit 2; present quad and movie overlays):
    // breaks up the 5/6-bit quantization bands visible in dark gradients
    // (565 sources; amplitude = one R/B quantization step, 8x8 Bayer for finer grain)
    if (g_misc.z & 2) {
        static const float bayer8[64] = {
            0, 32, 8, 40, 2, 34, 10, 42,
            48, 16, 56, 24, 50, 18, 58, 26,
            12, 44, 4, 36, 14, 46, 6, 38,
            60, 28, 52, 20, 62, 30, 54, 22,
            3, 35, 11, 43, 1, 33, 9, 41,
            51, 19, 59, 27, 49, 17, 57, 25,
            15, 47, 7, 39, 13, 45, 5, 37,
            63, 31, 55, 23, 61, 29, 53, 21};
        int2 ip = int2(i.pos.xy) & 7;
        float dith = bayer8[ip.y * 8 + ip.x] / 64.0 - 0.5;
        cur.rgb = saturate(cur.rgb + dith * (8.0 / 255.0));
    }

    int fm = g_misc.y;
    if (fm != 0 && flView == 0) {
        float f = spec.a;
        float d = i.pos.z;
        if (fm == 2) f = exp(-g_fogParams.z * d);
        else if (fm == 3) f = exp(-(g_fogParams.z * d) * (g_fogParams.z * d));
        else if (fm == 4) f = (g_fogParams.y - d) / max(g_fogParams.y - g_fogParams.x, 0.000001);
        cur.rgb = lerp(g_fogColor.rgb, cur.rgb, saturate(f));
    }
    PSOut o;
    o.c = cur;
    o.lin = i.lin;
    return o;
}
)HLSL";

// Ambient occlusion: soft shading where surfaces meet (corners, under furniture, around bodies).
// Works only from what is on screen: the distance of every pixel from the camera (written by
// the solid 3D drawing) and the game's projection give each pixel's position in the room.
static const char kAOSrc[] = R"HLSL(
cbuffer AO : register(b0) {
    float4 g_proj;   // focal length x, y and centre x, y, in render-target pixels
    float4 g_par;    // radius (world units), strength, render-target width, height
};
Texture2D<float> g_t0 : register(t0);
Texture2D<float> g_t1 : register(t1);

float4 VSFull(uint id : SV_VertexID) : SV_Position {
    float2 uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}

float3 ViewPos(float2 p, float d) { return float3((p.x - g_proj.z) / g_proj.x * d, (g_proj.w - p.y) / g_proj.y * d, d); }
float Lin(int2 p) {
    if (p.x < 0 || p.y < 0 || p.x >= (int)g_par.z || p.y >= (int)g_par.w) return 0;
    return g_t0.Load(int3(p, 0));
}

float PSAO(float4 sp : SV_Position) : SV_Target {
    int2 ip = int2(sp.xy);
    float d = Lin(ip);
    if (d <= 0.5) return 1;
    float2 c = float2(ip) + 0.5;
    float3 P = ViewPos(c, d);
    float dl = Lin(ip + int2(-1, 0)), dr = Lin(ip + int2(1, 0)), du = Lin(ip + int2(0, -1)), dd = Lin(ip + int2(0, 1));
    // surface direction from the neighbour on the same surface (the nearer one in distance)
    float3 ex = (abs(dl - d) < abs(dr - d) && dl > 0.5) ? P - ViewPos(c + float2(-1, 0), dl) : ViewPos(c + float2(1, 0), dr) - P;
    float3 ey = (abs(du - d) < abs(dd - d) && du > 0.5) ? P - ViewPos(c + float2(0, -1), du) : ViewPos(c + float2(0, 1), dd) - P;
    float3 N = cross(ex, ey);
    if (dot(N, N) < 1e-12) return 1;
    N = normalize(N);
    if (dot(N, P) > 0) N = -N;               // facing the camera
    float rad = g_par.x;
    float rpx = min(rad * g_proj.x / d, g_par.z * 0.12);
    if (rpx < 2) return 1;
    float noise = frac(52.9829189 * frac(dot(sp.xy, float2(0.06711056, 0.00583715))));
    float sum = 0;
    const int K = 12;
    [unroll] for (int k = 0; k < K; k++) {
        float t = (k + 0.5) / K;
        float a = (k + noise) * 2.39996323 + noise * 6.2831853;
        float2 q = c + float2(cos(a), sin(a)) * (sqrt(t) * rpx);
        float dq = Lin(int2(q));
        if (dq <= 0.5) continue;
        float3 v = ViewPos(floor(q) + 0.5, dq) - P;
        float vv = dot(v, v);
        float fall = saturate(1 - vv / (rad * rad));
        sum += fall * max(0, dot(v, N) * rsqrt(vv + 1e-4) - 0.1);
    }
    return saturate(1 - g_par.y * 3.0 * sum / K);
}

// Smooths the speckle of PSAO without spreading it across edges, then darkens the picture by it
float4 PSAOApply(float4 sp : SV_Position) : SV_Target {
    int2 ip = int2(sp.xy);
    float d = g_t1.Load(int3(ip, 0));
    if (d <= 0.5) return 1;
    float sum = 0, wsum = 0;
    [unroll] for (int y = -2; y <= 1; y++)
        [unroll] for (int x = -2; x <= 1; x++) {
            int2 q = ip + int2(x, y);
            q = clamp(q, int2(0, 0), int2(g_par.z - 1, g_par.w - 1));
            float dq = g_t1.Load(int3(q, 0));
            float w = dq > 0.5 ? saturate(1 - abs(dq - d) / (0.05 * d + 1)) : 0;
            sum += g_t0.Load(int3(q, 0)) * w;
            wsum += w;
        }
    float ao = wsum > 0 ? sum / wsum : 1;
    return float4(ao, ao, ao, 1);
}
)HLSL";
