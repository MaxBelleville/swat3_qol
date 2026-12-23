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
    float4 g_tex;        // texture sampling: x = sharp-bilinear cap in pixels per texel (0 = off)
    float4 g_flPos;      // player flashlight: world pos xyz, range
    float4 g_flCol;      // flashlight colour rgb, enabled (0/1)
    float4 g_flCam;      // camera world pos xyz (world reconstruction + normal flip), w = light inner radius
    float4 g_flR, g_flU, g_flF;  // camera right/up/forward axes in world space
    float4 g_flProj;     // focal x, y, centre x, y in game pixels
    float4 g_grade;      // present grade: gamma, lift, gain, sharpen strength
    float4 g_tone;       // present tone: exposure, filmic curve on, lightmap smooth, lightmap blur
    float4 g_lm;         // lightmap: filmic tonemap strength
    float4 g_post;       // bloom: threshold, knee, radius (upsample weight), strength (present add)
    float4 g_lut;        // LUT grading: strength 0..1
};
Texture2D    g_t0 : register(t0);
Texture2D    g_t1 : register(t1);
Texture3D    g_t2 : register(t2);   // colour LUT (present grading)
SamplerState g_smp0 : register(s0);
SamplerState g_smp1 : register(s1);

struct VSIn  { float4 pos : POSITION; float4 dif : COLOR0; float4 spec : COLOR1; float2 uv0 : TEXCOORD0; float2 uv1 : TEXCOORD1; float3 ft : TEXCOORD4; };
struct VSOut { float4 pos : SV_Position; float4 dif : COLOR0; float4 spec : COLOR1; float2 uv0 : TEXCOORD0; float2 uv1 : TEXCOORD1; float lin : TEXCOORD2; float3 world : TEXCOORD3; float3 ft : TEXCOORD4; };
// second output: distance from the camera (for ambient occlusion); written only by solid 3D drawing
// third output: distance of a large blended (translucent) surface, only when its target is bound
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

// Sharp-bilinear sampling for magnified 3D textures: the blend band around each texel edge
// shrinks with the magnification (pixels per texel) of that axis, so texel edges stay crisp
// without the halo of an unsharp pass. Minified axes (pixels per texel < 1) keep plain
// bilinear. Derivatives are taken in texel space, so this adapts with distance and angle.
float4 SharpSample(Texture2D t, SamplerState s, float2 uv, float cap) {
    float w, h;
    t.GetDimensions(w, h);
    float2 size = float2(w, h);
    float2 texel = uv * size;
    float2 fl = floor(texel);
    float2 cd = (texel - fl) - 0.5;
    float2 pp = 1.0 / max(fwidth(texel), 1e-4);   // pixels per texel, per axis
    // 1 = leave bilinear, cap = nearly a block; eased in over 1x..4x magnification so
    // backing away does not visibly snap the crispness off right at the 1:1 boundary
    float2 k = 1.0 + (cap - 1.0) * saturate((pp - 1.0) / 3.0);
    float2 range = 0.5 - 0.5 / k;
    float2 f = (cd - clamp(cd, -range, range)) * k + 0.5;
    return t.Sample(s, (fl + f) / size);
}

// Texture-space unsharp for the game pass: only where the texture is magnified (pixels per
// texel > 1 from derivatives), so HUD text and minified surfaces keep clean edges and there
// is no halo around text like a final-image sharpen produces.
float4 TexSharpen(Texture2D t, SamplerState s, float2 uv, float strength) {
    float w, h;
    t.GetDimensions(w, h);
    float2 size = float2(w, h);
    float2 texel = uv * size;
    float2 pp = 1.0 / max(fwidth(texel), 1e-4);   // pixels per texel, per axis
    float mag = max(pp.x, pp.y);
    float4 ctr = t.Sample(s, uv);
    float k = strength * saturate((mag - 1.0) / 3.0);   // fades in over 1x..4x magnification (no step at 1:1)
    if (k <= 0.001) return ctr;
    float2 d = 1.0 / size;
    float3 sum = t.Sample(s, uv + float2(d.x, 0)).rgb + t.Sample(s, uv - float2(d.x, 0)).rgb +
                 t.Sample(s, uv + float2(0, d.y)).rgb + t.Sample(s, uv - float2(0, d.y)).rgb;
    return float4(saturate(ctr.rgb + k * (ctr.rgb - sum * 0.25)), ctr.a);
}

// Supersampling present (misc.z bit 512): the scene was rendered above the output size, so
// average it back down with a separable tent whose radius equals the supersampling factor -
// a proper low-pass instead of point/bilinear aliasing.
float4 DownsampleSample(Texture2D t, SamplerState s, float2 uv, float factor) {
    float tw, th;
    t.GetDimensions(tw, th);
    float2 size = float2(tw, th);
    float2 p = uv * size - 0.5;
    float2 ip = floor(p);
    float2 f = p - ip;
    float wx[4], wy[4];
    [unroll] for (int i = 0; i < 4; i++) {
        wx[i] = max(0.0, factor - abs((float)(i - 1) - f.x));
        wy[i] = max(0.0, factor - abs((float)(i - 1) - f.y));
    }
    float swx = wx[0] + wx[1] + wx[2] + wx[3], swy = wy[0] + wy[1] + wy[2] + wy[3];
    float3 col = 0.0;
    if (swx > 0 && swy > 0) {
        [unroll] for (int y = -1; y <= 2; y++)
            [unroll] for (int x = -1; x <= 2; x++) {
                int2 cc = clamp(int2(ip) + int2(x, y), int2(0, 0), int2(size) - 1);
                col += t.Load(int3(cc, 0)).rgb * (wx[x + 1] * wy[y + 1]);
            }
        col /= swx * swy;
    }
    return float4(col, t.Sample(s, uv).a);
}

// Catmull-Rom weights over the 4 taps at offsets -1..2 (shared by SmoothSample/UpscaleSample).
float CubicW(float t, int i) {
    float t2 = t * t, t3 = t2 * t;
    if (i == 0) return -0.5 * t3 + t2 - 0.5 * t;
    if (i == 1) return 1.5 * t3 - 2.5 * t2 + 1.0;
    if (i == 2) return -1.5 * t3 + 2.0 * t2 + 0.5 * t;
    return 0.5 * t3 - 0.5 * t2;
}

// Bicubic (Catmull-Rom) upsample clamped to the surrounding 2x2 range: smoother lightmap
// gradients than bilinear without ringing at shadow edges.
float4 SmoothSample(Texture2D t, SamplerState s, float2 uv) {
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
    return float4(saturate(col), t.Sample(s, uv).a);
}

// FSR1-style spatial upscale for the final present (misc.z 3/4): edge-clamped Catmull-Rom
// bicubic (4x4 taps, clamped to the surrounding 2x2 min/max to prevent ringing fringes)
// plus an RCAS-lite unsharp against the bilinear sample. Single-frame: no temporal history.
// Lanczos-2 window over the same 4 taps: sharper than Catmull-Rom, slightly more ringing
// (the 2x2 clamp in UpscaleSample keeps it in check).
float LanczosW(float t, int i) {
    float x = abs((float)(i - 1) - t);
    if (x < 1e-5) return 1.0;
    if (x >= 2.0) return 0.0;
    float px = 3.14159265 * x;
    return 2.0 * sin(px) * sin(px * 0.5) / (px * px);
}
float4 UpscaleSample(Texture2D t, SamplerState s, float2 uv) {
    float tw, th;
    t.GetDimensions(tw, th);
    float2 size = float2(tw, th);
    float2 p = uv * size - 0.5;
    float2 ip = floor(p);
    float2 f = p - ip;
    bool lanc = g_tex.y > 0.5;
    float wx[4], wy[4];
    [unroll] for (int i = 0; i < 4; i++) { wx[i] = lanc ? LanczosW(f.x, i) : CubicW(f.x, i); wy[i] = lanc ? LanczosW(f.y, i) : CubicW(f.y, i); }
    float swx = wx[0] + wx[1] + wx[2] + wx[3], swy = wy[0] + wy[1] + wy[2] + wy[3];   // Lanczos weights do not sum to 1 exactly
    if (swx != 0) { wx[0] /= swx; wx[1] /= swx; wx[2] /= swx; wx[3] /= swx; }
    if (swy != 0) { wy[0] /= swy; wy[1] /= swy; wy[2] /= swy; wy[3] /= swy; }
    float3 col = 0.0;
    float3 mn = float3(1e9, 1e9, 1e9), mx = float3(-1e9, -1e9, -1e9);
    [unroll] for (int y = -1; y <= 2; y++)
        [unroll] for (int x = -1; x <= 2; x++) {
            int2 cc = clamp(int2(ip) + int2(x, y), int2(0, 0), int2(size) - 1);
            float3 tap = t.Load(int3(cc, 0)).rgb;
            col += tap * (wx[x + 1] * wy[y + 1]);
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
    float amt = g_grade.w > 0 ? g_grade.w : 0.35;
    float3 col = clamp(ctr.rgb + amt * (ctr.rgb - avg), mn - 0.04, mx + 0.04);
    return float4(saturate(col), ctr.a);
}

// ---- Tier 2 scene passes (fullscreen triangle via VSFullUV; separate PS entries) --------------
// Bloom: Karis-averaged bright pass with a soft-knee threshold, then a 3-level downsample /
// blur / upsample chain (1/2, 1/4, 1/8) so the halo is wide and smooth instead of a single
// radius ring. FXAA-style single-pass AA (directional edge blend; no SMAA lookup tables):
// neighbours' luma range gates it, blend along the edge.
struct FullOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
FullOut VSFullUV(uint id : SV_VertexID) {
    float2 uv = float2((id << 1) & 2, id & 2);
    FullOut o;
    o.pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
    o.uv = uv;
    return o;
}
static const float3 kBloomLuma = float3(0.299, 0.587, 0.114);
// Karis average: weight each tap by 1/(1+luma) so a single ultra-bright pixel (specular
// firefly) cannot dominate the downsample.
float3 KarisAverage(Texture2D t, SamplerState s, float2 uv, float2 texel) {
    float3 c0 = t.Sample(s, uv + texel * float2(-1, -1)).rgb;
    float3 c1 = t.Sample(s, uv + texel * float2( 1, -1)).rgb;
    float3 c2 = t.Sample(s, uv + texel * float2(-1,  1)).rgb;
    float3 c3 = t.Sample(s, uv + texel * float2( 1,  1)).rgb;
    float w0 = 1.0 / (1.0 + dot(c0, kBloomLuma));
    float w1 = 1.0 / (1.0 + dot(c1, kBloomLuma));
    float w2 = 1.0 / (1.0 + dot(c2, kBloomLuma));
    float w3 = 1.0 / (1.0 + dot(c3, kBloomLuma));
    return (c0 * w0 + c1 * w1 + c2 * w2 + c3 * w3) / (w0 + w1 + w2 + w3);
}
float4 BloomBrightPS(FullOut i) : SV_Target {
    float tw, th;
    g_t0.GetDimensions(tw, th);
    float3 c = KarisAverage(g_t0, g_smp0, i.uv, 1.0 / float2(tw, th));
    float br = max(c.r, max(c.g, c.b));
    float thr = g_post.x, knee = max(g_post.y, 1e-4);
    float soft = saturate((br - thr + knee) / (2.0 * knee));
    soft = soft * soft * knee;                              // quadratic knee (0 at thr-knee, knee at thr)
    float contrib = max(soft, br - thr) / max(br, 1e-4);    // never negative, keeps the colour ratio
    return float4(c * contrib, 1.0);
}
float4 BloomDownPS(FullOut i) : SV_Target {
    float tw, th;
    g_t0.GetDimensions(tw, th);
    float2 texel = 1.0 / float2(tw, th);
    float3 c = g_t0.Sample(g_smp0, i.uv + texel * float2(-0.5, -0.5)).rgb
             + g_t0.Sample(g_smp0, i.uv + texel * float2( 0.5, -0.5)).rgb
             + g_t0.Sample(g_smp0, i.uv + texel * float2(-0.5,  0.5)).rgb
             + g_t0.Sample(g_smp0, i.uv + texel * float2( 0.5,  0.5)).rgb;
    return float4(c * 0.25, 1.0);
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
// upsample combine: higher-res level (t0) + coarser level (t1, bilinear upscale) * radius
float4 BloomUpPS(FullOut i) : SV_Target {
    float3 hi = g_t0.Sample(g_smp0, i.uv).rgb;
    float3 lo = g_t1.Sample(g_smp1, i.uv).rgb;
    return float4(hi + lo * g_post.z, 1.0);
}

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

// 8x8 ordered dither value (0..1) for a pixel position - shared by the present dither and the
// lightmap deband.
float Bayer8(int2 p) {
    static const float m[64] = {
        0, 32, 8, 40, 2, 34, 10, 42,
        48, 16, 56, 24, 50, 18, 58, 26,
        12, 44, 4, 36, 14, 46, 6, 38,
        60, 28, 52, 20, 62, 30, 54, 22,
        3, 35, 11, 43, 1, 33, 9, 41,
        51, 19, 59, 27, 49, 17, 57, 25,
        15, 47, 7, 39, 13, 45, 5, 37,
        63, 31, 55, 23, 61, 29, 53, 21};
    return m[(p.y & 7) * 8 + (p.x & 7)] / 64.0;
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
    if (g_misc.z & 512) t0 = DownsampleSample(g_t0, g_smp0, c0, g_tex.w);   // supersampled: low-pass back to the output size
    else if (g_tex.z > 0) t0 = TexSharpen(g_t0, g_smp0, c0, g_tex.z);
    else if (g_tex.x > 0) t0 = SharpSample(g_t0, g_smp0, c0, g_tex.x);
    else if (g_misc.z & 4) t0 = UpscaleSample(g_t0, g_smp0, c0);
    else if (g_misc.z & 8) t0 = SharpenSample(g_t0, c0);
    else t0 = g_t0.Sample(g_smp0, c0);
    float4 t1 = g_t1.Sample(g_smp1, c1);
    if (g_tone.z > 0.5 || g_tone.w > 0.001) {   // lightmap smoothing: bicubic and/or gaussian soften
        if (g_tone.z > 0.5) t1 = SmoothSample(g_t1, g_smp1, c1);
        if (g_tone.w > 0.001) {
            float tw, th;
            g_t1.GetDimensions(tw, th);
            float2 px = 1.0 / float2(tw, th);
            float3 sum = 0;
            float wsum = 0;
            [unroll] for (int sy = -2; sy <= 2; sy++)
                [unroll] for (int sx = -2; sx <= 2; sx++) {
                    float3 tap = g_t1.SampleLevel(g_smp1, c1 + float2(sx, sy) * px, 0).rgb;
                    // bilateral: a very different neighbour is another lightmap packed in the
                    // page (or a shadow), not part of this lightmap's gradient - don't bleed.
                    float diff = dot(abs(tap - t1.rgb), float3(0.333, 0.333, 0.333));
                    float wgt = exp(-(sx * sx + sy * sy) / 4.0) * saturate(1.0 - diff * 6.0);
                    sum += tap * wgt;
                    wsum += wgt;
                }
            t1.rgb = lerp(t1.rgb, sum / max(wsum, 1e-4), g_tone.w);
        }
    }
    if (g_lm.x > 0.001) t1.rgb = lerp(t1.rgb, ACESFilm(saturate(t1.rgb)), g_lm.x);   // lightmap-aware tonemap
    if (g_lm.y > 0.5) {   // deband: ordered noise proportional to the lightmap's local step
        float stp = max(fwidth(t1.r), max(fwidth(t1.g), fwidth(t1.b)));
        t1.rgb = saturate(t1.rgb + (Bayer8(int2(i.pos.xy)) - 0.5) * stp * 1.5);
    }
    if (g_misc.z & 1024) { float lum = dot(t1.rgb, float3(0.299, 0.587, 0.114)); t1.rgb = float3(lum, lum, lum); }   // -monolmaps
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
            if (g_flCol.w > 1.5) {   // muzzle-only light: lightmap surfaces only, purely additive (actors/props untouched, game term kept)
                if (lmPath) cur.rgb = saturate(cur.rgb + FlashAtLM(i.world) * t0.rgb * dif.rgb);
            } else {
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
    }

    // 3D LUT grading (misc.z bit 16384): applied before the tone curve, mixed by strength
    if (g_misc.z & 16384) {
        float3 graded = g_t2.SampleLevel(g_smp1, saturate(cur.rgb), 0).rgb;
        cur.rgb = lerp(cur.rgb, graded, g_lut.x);
    }
    // final-present grade/vignette (misc.z bits 16/32; present quad only - overlays use bit 2 only):
    // saturation + contrast, then a multiplicative vignette centred on the picture (c0 is quad UV)
    if (g_misc.z & 64) cur.rgb = saturate(cur.rgb + g_t1.Sample(g_smp1, c0).rgb * g_post.w);   // bloom add (scene only, before grade/UI composite)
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
        f = 1.0 - (1.0 - saturate(f)) * g_lm.z;   // [PostEffects] FogScale (1 = the game's fog, 0 = none)
        cur.rgb = lerp(g_fogColor.rgb, cur.rgb, saturate(f));
    }
    // film grain (misc.z bit 4096) last, after tonemap/dither so grade and tone curve cannot
    // crush it: animated noise, shadow-weighted; bit 8192 selects interleaved gradient noise
    // (blue-noise-ish) instead of the white hash
    if (g_misc.z & 4096) {
        float sz = max(g_post.x, 1.0);
        float2 gp = i.pos.xy / sz + g_lm.w * 37.0;   // per-frame seed: the pattern must move
        float n = (g_misc.z & 8192) ? frac(52.9829189 * frac(dot(gp, float2(0.06711056, 0.00583715))))
                                   : frac(sin(dot(gp, float2(12.9898, 78.233))) * 43758.5453);
        float lum = dot(cur.rgb, float3(0.299, 0.587, 0.114));
        float w = g_post.z > 0.5 ? saturate(1.0 - 0.8 * lum) : 1.0;   // more grain in the darks
        cur.rgb = saturate(cur.rgb + (n - 0.5) * (g_post.y / 255.0) * w);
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
    float4 g_proj;   // focal length x, y and centre x, y, in full render-target pixels
    float4 g_par;    // radius (world units), strength (-1 = distance debug view), full width, height
    float4 g_par2;   // AO target width, height, step (full pixels per AO pixel), fade start distance
    float4 g_par3;   // fade end distance (0 = no fade), shadow tint mix 0..1, unused, unused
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
    int step = max(int(g_par2.z + 0.5), 1);
    int2 ip = int2(sp.xy) * step + step / 2;   // representative full-resolution pixel for this AO texel
    float d = Lin(ip);
    if (d <= 0.5) return 1;
    float2 c = float2(ip) + 0.5;
    float dl = Lin(ip + int2(-step, 0)), dr = Lin(ip + int2(step, 0)), du = Lin(ip + int2(0, -step)), dd = Lin(ip + int2(0, step));
    // A depth discontinuity on both sides of an axis means there is no surface to derive a
    // normal from (silhouettes, glass edges): leave the pixel unoccluded instead of guessing.
    if (abs(dl - d) > 0.25 * d && abs(dr - d) > 0.25 * d) return 1;
    if (abs(du - d) > 0.25 * d && abs(dd - d) > 0.25 * d) return 1;
    float3 P = ViewPos(c, d);
    // surface direction from the neighbour on the same surface (the nearer one in distance)
    float3 ex = (abs(dl - d) < abs(dr - d) && dl > 0.5) ? P - ViewPos(c - float2(step, 0), dl) : ViewPos(c + float2(step, 0), dr) - P;
    float3 ey = (abs(du - d) < abs(dd - d) && du > 0.5) ? P - ViewPos(c - float2(0, step), du) : ViewPos(c + float2(0, step), dd) - P;
    float3 N = cross(ex, ey);
    if (dot(N, N) < 1e-12) return 1;
    N = normalize(N);
    if (dot(N, P) > 0) N = -N;               // facing the camera
    float rad = g_par.x;
    float rpx = min(rad * g_proj.x / d, g_par.z * 0.12);
    if (rpx < 2.0 * step) return 1;   // the sampling radius is smaller than an AO texel: nothing to resolve
    // hemisphere kernel around the normal, rotated per pixel; samples projected back to the
    // screen and compared against the depth buffer (classic depth-reconstructed SSAO)
    float3 up = abs(N.y) < 0.9 ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 T = normalize(cross(up, N));
    float3 B = cross(N, T);
    float noise = frac(52.9829189 * frac(dot(sp.xy, float2(0.06711056, 0.00583715))));
    float sum = 0;
    int valid = 0;
    const int K = 12;
    [unroll] for (int k = 0; k < K; k++) {
        float t = (k + 0.5) / K;
        float a = (k + noise) * 2.39996323 + noise * 6.2831853;
        float z = sqrt(t);                   // toward the normal
        float rr = sqrt(1 - t);
        float3 dir = T * (cos(a) * rr) + B * (sin(a) * rr) + N * z;
        float3 sp3 = P + dir * (rad * (0.25 + 0.75 * t));
        if (sp3.z <= 0.5) continue;
        float2 q = float2(sp3.x * g_proj.x / sp3.z + g_proj.z, g_proj.w - sp3.y * g_proj.y / sp3.z);
        if (q.x < 0 || q.y < 0 || q.x >= g_par.z || q.y >= g_par.w) continue;
        float dq = g_t0.Load(int3(int2(q), 0));
        if (dq <= 0.5) continue;
        valid++;
        // The sample occludes only if the surface there is NEARER than the sample point itself.
        // (Counting any geometry within the radius over-darkens: a wall behind glass is not
        // occluding the open space in front of it.) Bias grows with distance against precision.
        if (dq > sp3.z - (0.5 + 0.02 * dq)) continue;
        float3 V = ViewPos(q, dq) - P;
        float vv = dot(V, V);
        // Horizon weighting: only occluder points above the tangent plane can block the
        // hemisphere, and the steeper the occluder rises over this pixel the more it blocks.
        // This concentrates the shading at contacts (base of a wall seen from a floor pixel
        // right against it spans steep elevations) instead of spreading a uniform blob, and
        // stops below-plane geometry (a lower ledge, the floor under a shelf edge) from
        // falsely occluding the surface above it.
        float elev = dot(V, N) / sqrt(max(vv, 1e-9));   // sine of the angle above the tangent plane
        if (elev < -0.28) continue;
        float hw = saturate(elev * 1.25 + 0.35);
        sum += saturate(1 - vv / (rad * rad)) * hw;
    }
    if (valid == 0) return 1;                // no usable samples (all behind geometry / off screen)
    // distance fade: distant geometry has poor depth precision and the radius covers few
    // pixels, so fade the strength out between the configured distances (end 0 = no fade)
    float fade = 1;
    if (g_par3.x > 0) fade = 1 - smoothstep(g_par2.w, max(g_par3.x, g_par2.w + 1.0), d);
    // Normalise by the kernel size, not the valid count: with fewer usable samples the
    // per-sample average would be amplified (dark patches). Strength then behaves like the
    // original pass.
    return saturate(1 - g_par.y * fade * 3.0 * sum / 12.0);
}

// Smooths the speckle of PSAO without spreading it across edges (gaussian-weighted,
// depth-bilateral gather over the AO texture - 5x5 AO texels, so half resolution doubles
// the smoothing radius), then returns the colour multiplier the scene is multiplied by:
// deep occlusion keeps a cool ambient tint instead of going neutral grey
float4 PSAOApply(float4 sp : SV_Position) : SV_Target {
    int2 ip = int2(sp.xy);
    float d = g_t1.Load(int3(ip, 0));
    if (g_par.y < 0)   // debug view 2: distances (red = nearer surface)
        return float4(saturate(d / 1000.0), 0, 0, 1);
    if (d <= 0.5) return 1;
    int step = max(int(g_par2.z + 0.5), 1);
    int2 base = ip / step;
    int2 aoMax = int2(g_par2.x - 1, g_par2.y - 1);
    int2 fullMax = int2(g_par.z - 1, g_par.w - 1);
    float sum = 0, wsum = 0;
    [unroll] for (int y = -2; y <= 2; y++)
        [unroll] for (int x = -2; x <= 2; x++) {
            int2 aq = clamp(base + int2(x, y), int2(0, 0), aoMax);
            int2 fp = clamp(aq * step + step / 2, int2(0, 0), fullMax);   // the tap's full-res centre
            float dq = g_t1.Load(int3(fp, 0));
            float g = exp(-(x * x + y * y) / 4.0);
            float w = dq > 0.5 ? g * saturate(1 - abs(dq - d) / (0.05 * d + 1)) : 0;
            sum += g_t0.Load(int3(aq, 0)) * w;
            wsum += w;
        }
    float ao = wsum > 0 ? sum / wsum : 1;
    // colour-aware composite: multiplier = lerp(shadow ambient, white, ao). With tint 0 the
    // shadow ambient is black and this is the old neutral multiply back again.
    float3 shadow = float3(0.30, 0.42, 0.65) * saturate(g_par3.y);
    float3 m = shadow + (float3(1, 1, 1) - shadow) * ao;
    return float4(m, 1);
}
)HLSL";
// SMAA 1x (Subpixel Morphological Antialiasing) - MIT-licensed reference implementation
// (https://github.com/iryoku/smaa), ported to this shader system. Three passes:
//   PSEdge     colour -> edge texture (RG8)
//   PSBlend    edges + area/search LUTs -> blending weights (RG8)
//   PSNeighbor colour + weights -> antialiased colour
// Per-pass texture slots: t0 = colour or edges, t1 = edges or weights, t2 = area LUT,
// t3 = search LUT. Inline LinearSampler/PointSampler come from the reference itself.
static const char kSMAASrc[] = R"HLSL(
cbuffer Smaa : register(b0) {
    float4 g_rt;    // 1/width, 1/height, width, height
};
Texture2D g_color : register(t0);
Texture2D g_edges : register(t1);
Texture2D g_area : register(t2);
Texture2D g_search : register(t3);
struct SO { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
SO VSFullUV(uint id : SV_VertexID) {
    float2 uv = float2((id << 1) & 2, id & 2);
    SO o;
    o.pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
    o.uv = uv;
    return o;
}
#define SMAA_HLSL_4 1
#define SMAA_INCLUDE_VS 1
#define SMAA_INCLUDE_PS 1
#define SMAA_PRESET_HIGH 1
#define SMAA_RT_METRICS g_rt
/**
 * Copyright (C) 2013 Jorge Jimenez (jorge@iryoku.com)
 * Copyright (C) 2013 Jose I. Echevarria (joseignacioechevarria@gmail.com)
 * Copyright (C) 2013 Belen Masia (bmasia@unizar.es)
 * Copyright (C) 2013 Fernando Navarro (fernandn@microsoft.com)
 * Copyright (C) 2013 Diego Gutierrez (diegog@unizar.es)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
 * of the Software, and to permit persons to whom the Software is furnished to
 * do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software. As clarification, there
 * is no requirement that the copyright notice and permission be included in
 * binary distributions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */


/**
 *                  _______  ___  ___       ___           ___
 *                 /       ||   \/   |     /   \         /   \
 *                |   (---- |  \  /  |    /  ^  \       /  ^  \
 *                 \   \    |  |\/|  |   /  /_\  \     /  /_\  \
 *              ----)   |   |  |  |  |  /  _____  \   /  _____  \
 *             |_______/    |__|  |__| /__/     \__\ /__/     \__\
 *
 *                               E N H A N C E D
 *       S U B P I X E L   M O R P H O L O G I C A L   A N T I A L I A S I N G
 *
 *                         http://www.iryoku.com/smaa/
 *
 * Hi, welcome aboard!
 *
 * Here you'll find instructions to get the shader up and running as fast as
 * possible.
 *
 * IMPORTANTE NOTICE: when updating, remember to update both this file and the
 * precomputed textures! They may change from version to version.
 *
 * The shader has three passes, chained together as follows:
 *
 *                           |input|------------------�
 *                              v                     |
 *                    [ SMAA*EdgeDetection ]          |
 *                              v                     |
 *                          |edgesTex|                |
 *                              v                     |
 *              [ SMAABlendingWeightCalculation ]     |
 *                              v                     |
 *                          |blendTex|                |
 *                              v                     |
 *                [ SMAANeighborhoodBlending ] <------�
 *                              v
 *                           |output|
 *
 * Note that each [pass] has its own vertex and pixel shader. Remember to use
 * oversized triangles instead of quads to avoid overshading along the
 * diagonal.
 *
 * You've three edge detection methods to choose from: luma, color or depth.
 * They represent different quality/performance and anti-aliasing/sharpness
 * tradeoffs, so our recommendation is for you to choose the one that best
 * suits your particular scenario:
 *
 * - Depth edge detection is usually the fastest but it may miss some edges.
 *
 * - Luma edge detection is usually more expensive than depth edge detection,
 *   but catches visible edges that depth edge detection can miss.
 *
 * - Color edge detection is usually the most expensive one but catches
 *   chroma-only edges.
 *
 * For quickstarters: just use luma edge detection.
 *
 * The general advice is to not rush the integration process and ensure each
 * step is done correctly (don't try to integrate SMAA T2x with predicated edge
 * detection from the start!). Ok then, let's go!
 *
 *  1. The first step is to create two RGBA temporal render targets for holding
 *     |edgesTex| and |blendTex|.
 *
 *     In DX10 or DX11, you can use a RG render target for the edges texture.
 *     In the case of NVIDIA GPUs, using RG render targets seems to actually be
 *     slower.
 *
 *     On the Xbox 360, you can use the same render target for resolving both
 *     |edgesTex| and |blendTex|, as they aren't needed simultaneously.
 *
 *  2. Both temporal render targets |edgesTex| and |blendTex| must be cleared
 *     each frame. Do not forget to clear the alpha channel!
 *
 *  3. The next step is loading the two supporting precalculated textures,
 *     'areaTex' and 'searchTex'. You'll find them in the 'Textures' folder as
 *     C++ headers, and also as regular DDS files. They'll be needed for the
 *     'SMAABlendingWeightCalculation' pass.
 *
 *     If you use the C++ headers, be sure to load them in the format specified
 *     inside of them.
 *
 *     You can also compress 'areaTex' and 'searchTex' using BC5 and BC4
 *     respectively, if you have that option in your content processor pipeline.
 *     When compressing then, you get a non-perceptible quality decrease, and a
 *     marginal performance increase.
 *
 *  4. All samplers must be set to linear filtering and clamp.
 *
 *     After you get the technique working, remember that 64-bit inputs have
 *     half-rate linear filtering on GCN.
 *
 *     If SMAA is applied to 64-bit color buffers, switching to point filtering
 *     when accesing them will increase the performance. Search for
 *     'SMAASamplePoint' to see which textures may benefit from point
 *     filtering, and where (which is basically the color input in the edge
 *     detection and resolve passes).
 *
 *  5. All texture reads and buffer writes must be non-sRGB, with the exception
 *     of the input read and the output write in
 *     'SMAANeighborhoodBlending' (and only in this pass!). If sRGB reads in
 *     this last pass are not possible, the technique will work anyway, but
 *     will perform antialiasing in gamma space.
 *
 *     IMPORTANT: for best results the input read for the color/luma edge
 *     detection should *NOT* be sRGB.
 *
 *  6. Before including SMAA.h you'll have to setup the render target metrics,
 *     the target and any optional configuration defines. Optionally you can
 *     use a preset.
 *
 *     You have the following targets available:
 *         SMAA_HLSL_3
 *         SMAA_HLSL_4
 *         SMAA_HLSL_4_1
 *         SMAA_GLSL_3 *
 *         SMAA_GLSL_4 *
 *
 *         * (See SMAA_INCLUDE_VS and SMAA_INCLUDE_PS below).
 *
 *     And four presets:
 *         SMAA_PRESET_LOW          (%60 of the quality)
 *         SMAA_PRESET_MEDIUM       (%80 of the quality)
 *         SMAA_PRESET_HIGH         (%95 of the quality)
 *         SMAA_PRESET_ULTRA        (%99 of the quality)
 *
 *     For example:
 *         #define SMAA_RT_METRICS float4(1.0 / 1280.0, 1.0 / 720.0, 1280.0, 720.0)
 *         #define SMAA_HLSL_4
 *         #define SMAA_PRESET_HIGH
 *         #include "SMAA.h"
 *
 *     Note that SMAA_RT_METRICS doesn't need to be a macro, it can be a
 *     uniform variable. The code is designed to minimize the impact of not
 *     using a constant value, but it is still better to hardcode it.
 *
 *     Depending on how you encoded 'areaTex' and 'searchTex', you may have to
 *     add (and customize) the following defines before including SMAA.h:
 *          #define SMAA_AREATEX_SELECT(sample) sample.rg
 *          #define SMAA_SEARCHTEX_SELECT(sample) sample.r
 *
 *     If your engine is already using porting macros, you can define
 *     SMAA_CUSTOM_SL, and define the porting functions by yourself.
 *
 *  7. Then, you'll have to setup the passes as indicated in the scheme above.
 *     You can take a look into SMAA.fx, to see how we did it for our demo.
 *     Checkout the function wrappers, you may want to copy-paste them!
 *
 *  8. It's recommended to validate the produced |edgesTex| and |blendTex|.
 *     You can use a screenshot from your engine to compare the |edgesTex|
 *     and |blendTex| produced inside of the engine with the results obtained
 *     with the reference demo.
 *
 *  9. After you get the last pass to work, it's time to optimize. You'll have
 *     to initialize a stencil buffer in the first pass (discard is already in
 *     the code), then mask execution by using it the second pass. The last
 *     pass should be executed in all pixels.
 *
 *
 * After this point you can choose to enable predicated thresholding,
 * temporal supersampling and motion blur integration:
 *
 * a) If you want to use predicated thresholding, take a look into
 *    SMAA_PREDICATION; you'll need to pass an extra texture in the edge
 *    detection pass.
 *
 * b) If you want to enable temporal supersampling (SMAA T2x):
 *
 * 1. The first step is to render using subpixel jitters. I won't go into
 *    detail, but it's as simple as moving each vertex position in the
 *    vertex shader, you can check how we do it in our DX10 demo.
 *
 * 2. Then, you must setup the temporal resolve. You may want to take a look
 *    into SMAAResolve for resolving 2x modes. After you get it working, you'll
 *    probably see ghosting everywhere. But fear not, you can enable the
 *    CryENGINE temporal reprojection by setting the SMAA_REPROJECTION macro.
 *    Check out SMAA_DECODE_VELOCITY if your velocity buffer is encoded.
 *
 * 3. The next step is to apply SMAA to each subpixel jittered frame, just as
 *    done for 1x.
 *
 * 4. At this point you should already have something usable, but for best
 *    results the proper area textures must be set depending on current jitter.
 *    For this, the parameter 'subsampleIndices' of
 *    'SMAABlendingWeightCalculationPS' must be set as follows, for our T2x
 *    mode:
 *
 *    @SUBSAMPLE_INDICES
 *
 *    | S# |  Camera Jitter   |  subsampleIndices    |
 *    +----+------------------+---------------------+
 *    |  0 |  ( 0.25, -0.25)  |  float4(1, 1, 1, 0)  |
 *    |  1 |  (-0.25,  0.25)  |  float4(2, 2, 2, 0)  |
 *
 *    These jitter positions assume a bottom-to-top y axis. S# stands for the
 *    sample number.
 *
 * More information about temporal supersampling here:
 *    http://iryoku.com/aacourse/downloads/13-Anti-Aliasing-Methods-in-CryENGINE-3.pdf
 *
 * c) If you want to enable spatial multisampling (SMAA S2x):
 *
 * 1. The scene must be rendered using MSAA 2x. The MSAA 2x buffer must be
 *    created with:
 *      - DX10:     see below (*)
 *      - DX10.1:   D3D10_STANDARD_MULTISAMPLE_PATTERN or
 *      - DX11:     D3D11_STANDARD_MULTISAMPLE_PATTERN
 *
 *    This allows to ensure that the subsample order matches the table in
 *    @SUBSAMPLE_INDICES.
 *
 *    (*) In the case of DX10, we refer the reader to:
 *      - SMAA::detectMSAAOrder and
 *      - SMAA::msaaReorder
 *
 *    These functions allow to match the standard multisample patterns by
 *    detecting the subsample order for a specific GPU, and reordering
 *    them appropriately.
 *
 * 2. A shader must be run to output each subsample into a separate buffer
 *    (DX10 is required). You can use SMAASeparate for this purpose, or just do
 *    it in an existing pass (for example, in the tone mapping pass, which has
 *    the advantage of feeding tone mapped subsamples to SMAA, which will yield
 *    better results).
 *
 * 3. The full SMAA 1x pipeline must be run for each separated buffer, storing
 *    the results in the final buffer. The second run should alpha blend with
 *    the existing final buffer using a blending factor of 0.5.
 *    'subsampleIndices' must be adjusted as in the SMAA T2x case (see point
 *    b).
 *
 * d) If you want to enable temporal supersampling on top of SMAA S2x
 *    (which actually is SMAA 4x):
 *
 * 1. SMAA 4x consists on temporally jittering SMAA S2x, so the first step is
 *    to calculate SMAA S2x for current frame. In this case, 'subsampleIndices'
 *    must be set as follows:
 *
 *    | F# | S# |   Camera Jitter    |    Net Jitter     |   subsampleIndices   |
 *    +----+----+--------------------+-------------------+----------------------+
 *    |  0 |  0 |  ( 0.125,  0.125)  |  ( 0.375, -0.125) |  float4(5, 3, 1, 3)  |
 *    |  0 |  1 |  ( 0.125,  0.125)  |  (-0.125,  0.375) |  float4(4, 6, 2, 3)  |
 *    +----+----+--------------------+-------------------+----------------------+
 *    |  1 |  2 |  (-0.125, -0.125)  |  ( 0.125, -0.375) |  float4(3, 5, 1, 4)  |
 *    |  1 |  3 |  (-0.125, -0.125)  |  (-0.375,  0.125) |  float4(6, 4, 2, 4)  |
 *
 *    These jitter positions assume a bottom-to-top y axis. F# stands for the
 *    frame number. S# stands for the sample number.
 *
 * 2. After calculating SMAA S2x for current frame (with the new subsample
 *    indices), previous frame must be reprojected as in SMAA T2x mode (see
 *    point b).
 *
 * e) If motion blur is used, you may want to do the edge detection pass
 *    together with motion blur. This has two advantages:
 *
 * 1. Pixels under heavy motion can be omitted from the edge detection process.
 *    For these pixels we can just store "no edge", as motion blur will take
 *    care of them.
 * 2. The center pixel tap is reused.
 *
 * Note that in this case depth testing should be used instead of stenciling,
 * as we have to write all the pixels in the motion blur pass.
 *
 * That's it!
 */

//-----------------------------------------------------------------------------
// SMAA Presets

/**
 * Note that if you use one of these presets, the following configuration
 * macros will be ignored if set in the "Configurable Defines" section.
 */

#if defined(SMAA_PRESET_LOW)
#define SMAA_THRESHOLD 0.15
#define SMAA_MAX_SEARCH_STEPS 4
#define SMAA_DISABLE_DIAG_DETECTION
#define SMAA_DISABLE_CORNER_DETECTION
#elif defined(SMAA_PRESET_MEDIUM)
#define SMAA_THRESHOLD 0.1
#define SMAA_MAX_SEARCH_STEPS 8
#define SMAA_DISABLE_DIAG_DETECTION
#define SMAA_DISABLE_CORNER_DETECTION
#elif defined(SMAA_PRESET_HIGH)
#define SMAA_THRESHOLD 0.1
#define SMAA_MAX_SEARCH_STEPS 16
#define SMAA_MAX_SEARCH_STEPS_DIAG 8
#define SMAA_CORNER_ROUNDING 25
#elif defined(SMAA_PRESET_ULTRA)
#define SMAA_THRESHOLD 0.05
#define SMAA_MAX_SEARCH_STEPS 32
#define SMAA_MAX_SEARCH_STEPS_DIAG 16
#define SMAA_CORNER_ROUNDING 25
#endif

//-----------------------------------------------------------------------------
// Configurable Defines

/**
 * SMAA_THRESHOLD specifies the threshold or sensitivity to edges.
 * Lowering this value you will be able to detect more edges at the expense of
 * performance.
 *
 * Range: [0, 0.5]
 *   0.1 is a reasonable value, and allows to catch most visible edges.
 *   0.05 is a rather overkill value, that allows to catch 'em all.
 *
 *   If temporal supersampling is used, 0.2 could be a reasonable value, as low
 *   contrast edges are properly filtered by just 2x.
 */
#ifndef SMAA_THRESHOLD
#define SMAA_THRESHOLD 0.1
#endif

/**
 * SMAA_DEPTH_THRESHOLD specifies the threshold for depth edge detection.
 *
 * Range: depends on the depth range of the scene.
 */
#ifndef SMAA_DEPTH_THRESHOLD
#define SMAA_DEPTH_THRESHOLD (0.1 * SMAA_THRESHOLD)
#endif

/**
 * SMAA_MAX_SEARCH_STEPS specifies the maximum steps performed in the
 * horizontal/vertical pattern searches, at each side of the pixel.
 *
 * In number of pixels, it's actually the double. So the maximum line length
 * perfectly handled by, for example 16, is 64 (by perfectly, we meant that
 * longer lines won't look as good, but still antialiased).
 *
 * Range: [0, 112]
 */
#ifndef SMAA_MAX_SEARCH_STEPS
#define SMAA_MAX_SEARCH_STEPS 16
#endif

/**
 * SMAA_MAX_SEARCH_STEPS_DIAG specifies the maximum steps performed in the
 * diagonal pattern searches, at each side of the pixel. In this case we jump
 * one pixel at time, instead of two.
 *
 * Range: [0, 20]
 *
 * On high-end machines it is cheap (between a 0.8x and 0.9x slower for 16
 * steps), but it can have a significant impact on older machines.
 *
 * Define SMAA_DISABLE_DIAG_DETECTION to disable diagonal processing.
 */
#ifndef SMAA_MAX_SEARCH_STEPS_DIAG
#define SMAA_MAX_SEARCH_STEPS_DIAG 8
#endif

/**
 * SMAA_CORNER_ROUNDING specifies how much sharp corners will be rounded.
 *
 * Range: [0, 100]
 *
 * Define SMAA_DISABLE_CORNER_DETECTION to disable corner processing.
 */
#ifndef SMAA_CORNER_ROUNDING
#define SMAA_CORNER_ROUNDING 25
#endif

/**
 * If there is an neighbor edge that has SMAA_LOCAL_CONTRAST_FACTOR times
 * bigger contrast than current edge, current edge will be discarded.
 *
 * This allows to eliminate spurious crossing edges, and is based on the fact
 * that, if there is too much contrast in a direction, that will hide
 * perceptually contrast in the other neighbors.
 */
#ifndef SMAA_LOCAL_CONTRAST_ADAPTATION_FACTOR
#define SMAA_LOCAL_CONTRAST_ADAPTATION_FACTOR 2.0
#endif

/**
 * Predicated thresholding allows to better preserve texture details and to
 * improve performance, by decreasing the number of detected edges using an
 * additional buffer like the light accumulation buffer, object ids or even the
 * depth buffer (the depth buffer usage may be limited to indoor or short range
 * scenes).
 *
 * It locally decreases the luma or color threshold if an edge is found in an
 * additional buffer (so the global threshold can be higher).
 *
 * This method was developed by Playstation EDGE MLAA team, and used in
 * Killzone 3, by using the light accumulation buffer. More information here:
 *     http://iryoku.com/aacourse/downloads/06-MLAA-on-PS3.pptx
 */
#ifndef SMAA_PREDICATION
#define SMAA_PREDICATION 0
#endif

/**
 * Threshold to be used in the additional predication buffer.
 *
 * Range: depends on the input, so you'll have to find the magic number that
 * works for you.
 */
#ifndef SMAA_PREDICATION_THRESHOLD
#define SMAA_PREDICATION_THRESHOLD 0.01
#endif

/**
 * How much to scale the global threshold used for luma or color edge
 * detection when using predication.
 *
 * Range: [1, 5]
 */
#ifndef SMAA_PREDICATION_SCALE
#define SMAA_PREDICATION_SCALE 2.0
#endif

/**
 * How much to locally decrease the threshold.
 *
 * Range: [0, 1]
 */
#ifndef SMAA_PREDICATION_STRENGTH
#define SMAA_PREDICATION_STRENGTH 0.4
#endif

/**
 * Temporal reprojection allows to remove ghosting artifacts when using
 * temporal supersampling. We use the CryEngine 3 method which also introduces
 * velocity weighting. This feature is of extreme importance for totally
 * removing ghosting. More information here:
 *    http://iryoku.com/aacourse/downloads/13-Anti-Aliasing-Methods-in-CryENGINE-3.pdf
 *
 * Note that you'll need to setup a velocity buffer for enabling reprojection.
 * For static geometry, saving the previous depth buffer is a viable
 * alternative.
 */
#ifndef SMAA_REPROJECTION
#define SMAA_REPROJECTION 0
#endif

/**
 * SMAA_REPROJECTION_WEIGHT_SCALE controls the velocity weighting. It allows to
 * remove ghosting trails behind the moving object, which are not removed by
 * just using reprojection. Using low values will exhibit ghosting, while using
 * high values will disable temporal supersampling under motion.
 *
 * Behind the scenes, velocity weighting removes temporal supersampling when
 * the velocity of the subsamples differs (meaning they are different objects).
 *
 * Range: [0, 80]
 */
#ifndef SMAA_REPROJECTION_WEIGHT_SCALE
#define SMAA_REPROJECTION_WEIGHT_SCALE 30.0
#endif

/**
 * On some compilers, discard cannot be used in vertex shaders. Thus, they need
 * to be compiled separately.
 */
#ifndef SMAA_INCLUDE_VS
#define SMAA_INCLUDE_VS 1
#endif
#ifndef SMAA_INCLUDE_PS
#define SMAA_INCLUDE_PS 1
#endif

//-----------------------------------------------------------------------------
// Texture Access Defines

#ifndef SMAA_AREATEX_SELECT
#if defined(SMAA_HLSL_3)
#define SMAA_AREATEX_SELECT(sample) sample.ra
#else
#define SMAA_AREATEX_SELECT(sample) sample.rg
#endif
#endif

#ifndef SMAA_SEARCHTEX_SELECT
#define SMAA_SEARCHTEX_SELECT(sample) sample.r
#endif

#ifndef SMAA_DECODE_VELOCITY
#define SMAA_DECODE_VELOCITY(sample) sample.rg
#endif

//-----------------------------------------------------------------------------
// Non-Configurable Defines

#define SMAA_AREATEX_MAX_DISTANCE 16
#define SMAA_AREATEX_MAX_DISTANCE_DIAG 20
#define SMAA_AREATEX_PIXEL_SIZE (1.0 / float2(160.0, 560.0))
#define SMAA_AREATEX_SUBTEX_SIZE (1.0 / 7.0)
#define SMAA_SEARCHTEX_SIZE float2(66.0, 33.0)
#define SMAA_SEARCHTEX_PACKED_SIZE float2(64.0, 16.0)
#define SMAA_CORNER_ROUNDING_NORM (float(SMAA_CORNER_ROUNDING) / 100.0)

//-----------------------------------------------------------------------------
// Porting Functions

#if defined(SMAA_HLSL_3)
#define SMAATexture2D(tex) sampler2D tex
#define SMAATexturePass2D(tex) tex
#define SMAASampleLevelZero(tex, coord) tex2Dlod(tex, float4(coord, 0.0, 0.0))
#define SMAASampleLevelZeroPoint(tex, coord) tex2Dlod(tex, float4(coord, 0.0, 0.0))
#define SMAASampleLevelZeroOffset(tex, coord, offset) tex2Dlod(tex, float4(coord + offset * SMAA_RT_METRICS.xy, 0.0, 0.0))
#define SMAASample(tex, coord) tex2D(tex, coord)
#define SMAASamplePoint(tex, coord) tex2D(tex, coord)
#define SMAASampleOffset(tex, coord, offset) tex2D(tex, coord + offset * SMAA_RT_METRICS.xy)
#define SMAA_FLATTEN [flatten]
#define SMAA_BRANCH [branch]
#endif
#if defined(SMAA_HLSL_4) || defined(SMAA_HLSL_4_1)
SamplerState LinearSampler { Filter = MIN_MAG_LINEAR_MIP_POINT; AddressU = Clamp; AddressV = Clamp; };
SamplerState PointSampler { Filter = MIN_MAG_MIP_POINT; AddressU = Clamp; AddressV = Clamp; };
#define SMAATexture2D(tex) Texture2D tex
#define SMAATexturePass2D(tex) tex
#define SMAASampleLevelZero(tex, coord) tex.SampleLevel(LinearSampler, coord, 0)
#define SMAASampleLevelZeroPoint(tex, coord) tex.SampleLevel(PointSampler, coord, 0)
#define SMAASampleLevelZeroOffset(tex, coord, offset) tex.SampleLevel(LinearSampler, coord, 0, offset)
#define SMAASample(tex, coord) tex.Sample(LinearSampler, coord)
#define SMAASamplePoint(tex, coord) tex.Sample(PointSampler, coord)
#define SMAASampleOffset(tex, coord, offset) tex.Sample(LinearSampler, coord, offset)
#define SMAA_FLATTEN [flatten]
#define SMAA_BRANCH [branch]
#define SMAATexture2DMS2(tex) Texture2DMS<float4, 2> tex
#define SMAALoad(tex, pos, sample) tex.Load(pos, sample)
#if defined(SMAA_HLSL_4_1)
#define SMAAGather(tex, coord) tex.Gather(LinearSampler, coord, 0)
#endif
#endif
#if defined(SMAA_GLSL_3) || defined(SMAA_GLSL_4)
#define SMAATexture2D(tex) sampler2D tex
#define SMAATexturePass2D(tex) tex
#define SMAASampleLevelZero(tex, coord) textureLod(tex, coord, 0.0)
#define SMAASampleLevelZeroPoint(tex, coord) textureLod(tex, coord, 0.0)
#define SMAASampleLevelZeroOffset(tex, coord, offset) textureLodOffset(tex, coord, 0.0, offset)
#define SMAASample(tex, coord) texture(tex, coord)
#define SMAASamplePoint(tex, coord) texture(tex, coord)
#define SMAASampleOffset(tex, coord, offset) texture(tex, coord, offset)
#define SMAA_FLATTEN
#define SMAA_BRANCH
#define lerp(a, b, t) mix(a, b, t)
#define saturate(a) clamp(a, 0.0, 1.0)
#if defined(SMAA_GLSL_4)
#define mad(a, b, c) fma(a, b, c)
#define SMAAGather(tex, coord) textureGather(tex, coord)
#else
#define mad(a, b, c) (a * b + c)
#endif
#define float2 vec2
#define float3 vec3
#define float4 vec4
#define int2 ivec2
#define int3 ivec3
#define int4 ivec4
#define bool2 bvec2
#define bool3 bvec3
#define bool4 bvec4
#endif

#if !defined(SMAA_HLSL_3) && !defined(SMAA_HLSL_4) && !defined(SMAA_HLSL_4_1) && !defined(SMAA_GLSL_3) && !defined(SMAA_GLSL_4) && !defined(SMAA_CUSTOM_SL)
#error you must define the shading language: SMAA_HLSL_*, SMAA_GLSL_* or SMAA_CUSTOM_SL
#endif

//-----------------------------------------------------------------------------
// Misc functions

/**
 * Gathers current pixel, and the top-left neighbors.
 */
float3 SMAAGatherNeighbours(float2 texcoord,
                            float4 offset[3],
                            SMAATexture2D(tex)) {
    #ifdef SMAAGather
    return SMAAGather(tex, texcoord + SMAA_RT_METRICS.xy * float2(-0.5, -0.5)).grb;
    #else
    float P = SMAASamplePoint(tex, texcoord).r;
    float Pleft = SMAASamplePoint(tex, offset[0].xy).r;
    float Ptop  = SMAASamplePoint(tex, offset[0].zw).r;
    return float3(P, Pleft, Ptop);
    #endif
}

/**
 * Adjusts the threshold by means of predication.
 */
float2 SMAACalculatePredicatedThreshold(float2 texcoord,
                                        float4 offset[3],
                                        SMAATexture2D(predicationTex)) {
    float3 neighbours = SMAAGatherNeighbours(texcoord, offset, SMAATexturePass2D(predicationTex));
    float2 delta = abs(neighbours.xx - neighbours.yz);
    float2 edges = step(SMAA_PREDICATION_THRESHOLD, delta);
    return SMAA_PREDICATION_SCALE * SMAA_THRESHOLD * (1.0 - SMAA_PREDICATION_STRENGTH * edges);
}

/**
 * Conditional move:
 */
void SMAAMovc(bool2 cond, inout float2 variable, float2 value) {
    SMAA_FLATTEN if (cond.x) variable.x = value.x;
    SMAA_FLATTEN if (cond.y) variable.y = value.y;
}

void SMAAMovc(bool4 cond, inout float4 variable, float4 value) {
    SMAAMovc(cond.xy, variable.xy, value.xy);
    SMAAMovc(cond.zw, variable.zw, value.zw);
}


#if SMAA_INCLUDE_VS
//-----------------------------------------------------------------------------
// Vertex Shaders

/**
 * Edge Detection Vertex Shader
 */
void SMAAEdgeDetectionVS(float2 texcoord,
                         out float4 offset[3]) {
    offset[0] = mad(SMAA_RT_METRICS.xyxy, float4(-1.0, 0.0, 0.0, -1.0), texcoord.xyxy);
    offset[1] = mad(SMAA_RT_METRICS.xyxy, float4( 1.0, 0.0, 0.0,  1.0), texcoord.xyxy);
    offset[2] = mad(SMAA_RT_METRICS.xyxy, float4(-2.0, 0.0, 0.0, -2.0), texcoord.xyxy);
}

/**
 * Blend Weight Calculation Vertex Shader
 */
void SMAABlendingWeightCalculationVS(float2 texcoord,
                                     out float2 pixcoord,
                                     out float4 offset[3]) {
    pixcoord = texcoord * SMAA_RT_METRICS.zw;

    // We will use these offsets for the searches later on (see @PSEUDO_GATHER4):
    offset[0] = mad(SMAA_RT_METRICS.xyxy, float4(-0.25, -0.125,  1.25, -0.125), texcoord.xyxy);
    offset[1] = mad(SMAA_RT_METRICS.xyxy, float4(-0.125, -0.25, -0.125,  1.25), texcoord.xyxy);

    // And these for the searches, they indicate the ends of the loops:
    offset[2] = mad(SMAA_RT_METRICS.xxyy,
                    float4(-2.0, 2.0, -2.0, 2.0) * float(SMAA_MAX_SEARCH_STEPS),
                    float4(offset[0].xz, offset[1].yw));
}

/**
 * Neighborhood Blending Vertex Shader
 */
void SMAANeighborhoodBlendingVS(float2 texcoord,
                                out float4 offset) {
    offset = mad(SMAA_RT_METRICS.xyxy, float4( 1.0, 0.0, 0.0,  1.0), texcoord.xyxy);
}
#endif // SMAA_INCLUDE_VS

#if SMAA_INCLUDE_PS
//-----------------------------------------------------------------------------
// Edge Detection Pixel Shaders (First Pass)

/**
 * Luma Edge Detection
 *
 * IMPORTANT NOTICE: luma edge detection requires gamma-corrected colors, and
 * thus 'colorTex' should be a non-sRGB texture.
 */
float2 SMAALumaEdgeDetectionPS(float2 texcoord,
                               float4 offset[3],
                               SMAATexture2D(colorTex)
                               #if SMAA_PREDICATION
                               , SMAATexture2D(predicationTex)
                               #endif
                               ) {
    // Calculate the threshold:
    #if SMAA_PREDICATION
    float2 threshold = SMAACalculatePredicatedThreshold(texcoord, offset, SMAATexturePass2D(predicationTex));
    #else
    float2 threshold = float2(SMAA_THRESHOLD, SMAA_THRESHOLD);
    #endif

    // Calculate lumas:
    float3 weights = float3(0.2126, 0.7152, 0.0722);
    float L = dot(SMAASamplePoint(colorTex, texcoord).rgb, weights);

    float Lleft = dot(SMAASamplePoint(colorTex, offset[0].xy).rgb, weights);
    float Ltop  = dot(SMAASamplePoint(colorTex, offset[0].zw).rgb, weights);

    // We do the usual threshold:
    float4 delta;
    delta.xy = abs(L - float2(Lleft, Ltop));
    float2 edges = step(threshold, delta.xy);

    // Then discard if there is no edge:
    if (dot(edges, float2(1.0, 1.0)) == 0.0)
        discard;

    // Calculate right and bottom deltas:
    float Lright = dot(SMAASamplePoint(colorTex, offset[1].xy).rgb, weights);
    float Lbottom  = dot(SMAASamplePoint(colorTex, offset[1].zw).rgb, weights);
    delta.zw = abs(L - float2(Lright, Lbottom));

    // Calculate the maximum delta in the direct neighborhood:
    float2 maxDelta = max(delta.xy, delta.zw);

    // Calculate left-left and top-top deltas:
    float Lleftleft = dot(SMAASamplePoint(colorTex, offset[2].xy).rgb, weights);
    float Ltoptop = dot(SMAASamplePoint(colorTex, offset[2].zw).rgb, weights);
    delta.zw = abs(float2(Lleft, Ltop) - float2(Lleftleft, Ltoptop));

    // Calculate the final maximum delta:
    maxDelta = max(maxDelta.xy, delta.zw);
    float finalDelta = max(maxDelta.x, maxDelta.y);

    // Local contrast adaptation:
    edges.xy *= step(finalDelta, SMAA_LOCAL_CONTRAST_ADAPTATION_FACTOR * delta.xy);

    return edges;
}

/**
 * Color Edge Detection
 *
 * IMPORTANT NOTICE: color edge detection requires gamma-corrected colors, and
 * thus 'colorTex' should be a non-sRGB texture.
 */
float2 SMAAColorEdgeDetectionPS(float2 texcoord,
                                float4 offset[3],
                                SMAATexture2D(colorTex)
                                #if SMAA_PREDICATION
                                , SMAATexture2D(predicationTex)
                                #endif
                                ) {
    // Calculate the threshold:
    #if SMAA_PREDICATION
    float2 threshold = SMAACalculatePredicatedThreshold(texcoord, offset, predicationTex);
    #else
    float2 threshold = float2(SMAA_THRESHOLD, SMAA_THRESHOLD);
    #endif

    // Calculate color deltas:
    float4 delta;
    float3 C = SMAASamplePoint(colorTex, texcoord).rgb;

    float3 Cleft = SMAASamplePoint(colorTex, offset[0].xy).rgb;
    float3 t = abs(C - Cleft);
    delta.x = max(max(t.r, t.g), t.b);

    float3 Ctop  = SMAASamplePoint(colorTex, offset[0].zw).rgb;
    t = abs(C - Ctop);
    delta.y = max(max(t.r, t.g), t.b);

    // We do the usual threshold:
    float2 edges = step(threshold, delta.xy);

    // Then discard if there is no edge:
    if (dot(edges, float2(1.0, 1.0)) == 0.0)
        discard;

    // Calculate right and bottom deltas:
    float3 Cright = SMAASamplePoint(colorTex, offset[1].xy).rgb;
    t = abs(C - Cright);
    delta.z = max(max(t.r, t.g), t.b);

    float3 Cbottom  = SMAASamplePoint(colorTex, offset[1].zw).rgb;
    t = abs(C - Cbottom);
    delta.w = max(max(t.r, t.g), t.b);

    // Calculate the maximum delta in the direct neighborhood:
    float2 maxDelta = max(delta.xy, delta.zw);

    // Calculate left-left and top-top deltas:
    float3 Cleftleft  = SMAASamplePoint(colorTex, offset[2].xy).rgb;
    t = abs(C - Cleftleft);
    delta.z = max(max(t.r, t.g), t.b);

    float3 Ctoptop = SMAASamplePoint(colorTex, offset[2].zw).rgb;
    t = abs(C - Ctoptop);
    delta.w = max(max(t.r, t.g), t.b);

    // Calculate the final maximum delta:
    maxDelta = max(maxDelta.xy, delta.zw);
    float finalDelta = max(maxDelta.x, maxDelta.y);

    // Local contrast adaptation:
    edges.xy *= step(finalDelta, SMAA_LOCAL_CONTRAST_ADAPTATION_FACTOR * delta.xy);

    return edges;
}

/**
 * Depth Edge Detection
 */
float2 SMAADepthEdgeDetectionPS(float2 texcoord,
                                float4 offset[3],
                                SMAATexture2D(depthTex)) {
    float3 neighbours = SMAAGatherNeighbours(texcoord, offset, SMAATexturePass2D(depthTex));
    float2 delta = abs(neighbours.xx - float2(neighbours.y, neighbours.z));
    float2 edges = step(SMAA_DEPTH_THRESHOLD, delta);

    if (dot(edges, float2(1.0, 1.0)) == 0.0)
        discard;

    return edges;
}

//-----------------------------------------------------------------------------
// Diagonal Search Functions

#if !defined(SMAA_DISABLE_DIAG_DETECTION)

/**
 * Allows to decode two binary values from a bilinear-filtered access.
 */
float2 SMAADecodeDiagBilinearAccess(float2 e) {
    // Bilinear access for fetching 'e' have a 0.25 offset, and we are
    // interested in the R and G edges:
    //
    // +---G---+-------+
    // |   x o R   x   |
    // +-------+-------+
    //
    // Then, if one of these edge is enabled:
    //   Red:   (0.75 * X + 0.25 * 1) => 0.25 or 1.0
    //   Green: (0.75 * 1 + 0.25 * X) => 0.75 or 1.0
    //
    // This function will unpack the values (mad + mul + round):
    // wolframalpha.com: round(x * abs(5 * x - 5 * 0.75)) plot 0 to 1
    e.r = e.r * abs(5.0 * e.r - 5.0 * 0.75);
    return round(e);
}

float4 SMAADecodeDiagBilinearAccess(float4 e) {
    e.rb = e.rb * abs(5.0 * e.rb - 5.0 * 0.75);
    return round(e);
}

/**
 * These functions allows to perform diagonal pattern searches.
 */
float2 SMAASearchDiag1(SMAATexture2D(edgesTex), float2 texcoord, float2 dir, out float2 e) {
    float4 coord = float4(texcoord, -1.0, 1.0);
    float3 t = float3(SMAA_RT_METRICS.xy, 1.0);
    while (coord.z < float(SMAA_MAX_SEARCH_STEPS_DIAG - 1) &&
           coord.w > 0.9) {
        coord.xyz = mad(t, float3(dir, 1.0), coord.xyz);
        e = SMAASampleLevelZero(edgesTex, coord.xy).rg;
        coord.w = dot(e, float2(0.5, 0.5));
    }
    return coord.zw;
}

float2 SMAASearchDiag2(SMAATexture2D(edgesTex), float2 texcoord, float2 dir, out float2 e) {
    float4 coord = float4(texcoord, -1.0, 1.0);
    coord.x += 0.25 * SMAA_RT_METRICS.x; // See @SearchDiag2Optimization
    float3 t = float3(SMAA_RT_METRICS.xy, 1.0);
    while (coord.z < float(SMAA_MAX_SEARCH_STEPS_DIAG - 1) &&
           coord.w > 0.9) {
        coord.xyz = mad(t, float3(dir, 1.0), coord.xyz);

        // @SearchDiag2Optimization
        // Fetch both edges at once using bilinear filtering:
        e = SMAASampleLevelZero(edgesTex, coord.xy).rg;
        e = SMAADecodeDiagBilinearAccess(e);

        // Non-optimized version:
        // e.g = SMAASampleLevelZero(edgesTex, coord.xy).g;
        // e.r = SMAASampleLevelZeroOffset(edgesTex, coord.xy, int2(1, 0)).r;

        coord.w = dot(e, float2(0.5, 0.5));
    }
    return coord.zw;
}

/**
 * Similar to SMAAArea, this calculates the area corresponding to a certain
 * diagonal distance and crossing edges 'e'.
 */
float2 SMAAAreaDiag(SMAATexture2D(areaTex), float2 dist, float2 e, float offset) {
    float2 texcoord = mad(float2(SMAA_AREATEX_MAX_DISTANCE_DIAG, SMAA_AREATEX_MAX_DISTANCE_DIAG), e, dist);

    // We do a scale and bias for mapping to texel space:
    texcoord = mad(SMAA_AREATEX_PIXEL_SIZE, texcoord, 0.5 * SMAA_AREATEX_PIXEL_SIZE);

    // Diagonal areas are on the second half of the texture:
    texcoord.x += 0.5;

    // Move to proper place, according to the subpixel offset:
    texcoord.y += SMAA_AREATEX_SUBTEX_SIZE * offset;

    // Do it!
    return SMAA_AREATEX_SELECT(SMAASampleLevelZero(areaTex, texcoord));
}

/**
 * This searches for diagonal patterns and returns the corresponding weights.
 */
float2 SMAACalculateDiagWeights(SMAATexture2D(edgesTex), SMAATexture2D(areaTex), float2 texcoord, float2 e, float4 subsampleIndices) {
    float2 weights = float2(0.0, 0.0);

    // Search for the line ends:
    float4 d;
    float2 end;
    if (e.r > 0.0) {
        d.xz = SMAASearchDiag1(SMAATexturePass2D(edgesTex), texcoord, float2(-1.0,  1.0), end);
        d.x += float(end.y > 0.9);
    } else
        d.xz = float2(0.0, 0.0);
    d.yw = SMAASearchDiag1(SMAATexturePass2D(edgesTex), texcoord, float2(1.0, -1.0), end);

    SMAA_BRANCH
    if (d.x + d.y > 2.0) { // d.x + d.y + 1 > 3
        // Fetch the crossing edges:
        float4 coords = mad(float4(-d.x + 0.25, d.x, d.y, -d.y - 0.25), SMAA_RT_METRICS.xyxy, texcoord.xyxy);
        float4 c;
        c.xy = SMAASampleLevelZeroOffset(edgesTex, coords.xy, int2(-1,  0)).rg;
        c.zw = SMAASampleLevelZeroOffset(edgesTex, coords.zw, int2( 1,  0)).rg;
        c.yxwz = SMAADecodeDiagBilinearAccess(c.xyzw);

        // Non-optimized version:
        // float4 coords = mad(float4(-d.x, d.x, d.y, -d.y), SMAA_RT_METRICS.xyxy, texcoord.xyxy);
        // float4 c;
        // c.x = SMAASampleLevelZeroOffset(edgesTex, coords.xy, int2(-1,  0)).g;
        // c.y = SMAASampleLevelZeroOffset(edgesTex, coords.xy, int2( 0,  0)).r;
        // c.z = SMAASampleLevelZeroOffset(edgesTex, coords.zw, int2( 1,  0)).g;
        // c.w = SMAASampleLevelZeroOffset(edgesTex, coords.zw, int2( 1, -1)).r;

        // Merge crossing edges at each side into a single value:
        float2 cc = mad(float2(2.0, 2.0), c.xz, c.yw);

        // Remove the crossing edge if we didn't found the end of the line:
        SMAAMovc(bool2(step(0.9, d.zw)), cc, float2(0.0, 0.0));

        // Fetch the areas for this line:
        weights += SMAAAreaDiag(SMAATexturePass2D(areaTex), d.xy, cc, subsampleIndices.z);
    }

    // Search for the line ends:
    d.xz = SMAASearchDiag2(SMAATexturePass2D(edgesTex), texcoord, float2(-1.0, -1.0), end);
    if (SMAASampleLevelZeroOffset(edgesTex, texcoord, int2(1, 0)).r > 0.0) {
        d.yw = SMAASearchDiag2(SMAATexturePass2D(edgesTex), texcoord, float2(1.0, 1.0), end);
        d.y += float(end.y > 0.9);
    } else
        d.yw = float2(0.0, 0.0);

    SMAA_BRANCH
    if (d.x + d.y > 2.0) { // d.x + d.y + 1 > 3
        // Fetch the crossing edges:
        float4 coords = mad(float4(-d.x, -d.x, d.y, d.y), SMAA_RT_METRICS.xyxy, texcoord.xyxy);
        float4 c;
        c.x  = SMAASampleLevelZeroOffset(edgesTex, coords.xy, int2(-1,  0)).g;
        c.y  = SMAASampleLevelZeroOffset(edgesTex, coords.xy, int2( 0, -1)).r;
        c.zw = SMAASampleLevelZeroOffset(edgesTex, coords.zw, int2( 1,  0)).gr;
        float2 cc = mad(float2(2.0, 2.0), c.xz, c.yw);

        // Remove the crossing edge if we didn't found the end of the line:
        SMAAMovc(bool2(step(0.9, d.zw)), cc, float2(0.0, 0.0));

        // Fetch the areas for this line:
        weights += SMAAAreaDiag(SMAATexturePass2D(areaTex), d.xy, cc, subsampleIndices.w).gr;
    }

    return weights;
}
#endif

//-----------------------------------------------------------------------------
// Horizontal/Vertical Search Functions

/**
 * This allows to determine how much length should we add in the last step
 * of the searches. It takes the bilinearly interpolated edge (see
 * @PSEUDO_GATHER4), and adds 0, 1 or 2, depending on which edges and
 * crossing edges are active.
 */
float SMAASearchLength(SMAATexture2D(searchTex), float2 e, float offset) {
    // The texture is flipped vertically, with left and right cases taking half
    // of the space horizontally:
    float2 scale = SMAA_SEARCHTEX_SIZE * float2(0.5, -1.0);
    float2 bias = SMAA_SEARCHTEX_SIZE * float2(offset, 1.0);

    // Scale and bias to access texel centers:
    scale += float2(-1.0,  1.0);
    bias  += float2( 0.5, -0.5);

    // Convert from pixel coordinates to texcoords:
    // (We use SMAA_SEARCHTEX_PACKED_SIZE because the texture is cropped)
    scale *= 1.0 / SMAA_SEARCHTEX_PACKED_SIZE;
    bias *= 1.0 / SMAA_SEARCHTEX_PACKED_SIZE;

    // Lookup the search texture:
    return SMAA_SEARCHTEX_SELECT(SMAASampleLevelZero(searchTex, mad(scale, e, bias)));
}

/**
 * Horizontal/vertical search functions for the 2nd pass.
 */
float SMAASearchXLeft(SMAATexture2D(edgesTex), SMAATexture2D(searchTex), float2 texcoord, float end) {
    /**
     * @PSEUDO_GATHER4
     * This texcoord has been offset by (-0.25, -0.125) in the vertex shader to
     * sample between edge, thus fetching four edges in a row.
     * Sampling with different offsets in each direction allows to disambiguate
     * which edges are active from the four fetched ones.
     */
    float2 e = float2(0.0, 1.0);
    while (texcoord.x > end &&
           e.g > 0.8281 && // Is there some edge not activated?
           e.r == 0.0) { // Or is there a crossing edge that breaks the line?
        e = SMAASampleLevelZero(edgesTex, texcoord).rg;
        texcoord = mad(-float2(2.0, 0.0), SMAA_RT_METRICS.xy, texcoord);
    }

    float offset = mad(-(255.0 / 127.0), SMAASearchLength(SMAATexturePass2D(searchTex), e, 0.0), 3.25);
    return mad(SMAA_RT_METRICS.x, offset, texcoord.x);

    // Non-optimized version:
    // We correct the previous (-0.25, -0.125) offset we applied:
    // texcoord.x += 0.25 * SMAA_RT_METRICS.x;

    // The searches are bias by 1, so adjust the coords accordingly:
    // texcoord.x += SMAA_RT_METRICS.x;

    // Disambiguate the length added by the last step:
    // texcoord.x += 2.0 * SMAA_RT_METRICS.x; // Undo last step
    // texcoord.x -= SMAA_RT_METRICS.x * (255.0 / 127.0) * SMAASearchLength(SMAATexturePass2D(searchTex), e, 0.0);
    // return mad(SMAA_RT_METRICS.x, offset, texcoord.x);
}

float SMAASearchXRight(SMAATexture2D(edgesTex), SMAATexture2D(searchTex), float2 texcoord, float end) {
    float2 e = float2(0.0, 1.0);
    while (texcoord.x < end &&
           e.g > 0.8281 && // Is there some edge not activated?
           e.r == 0.0) { // Or is there a crossing edge that breaks the line?
        e = SMAASampleLevelZero(edgesTex, texcoord).rg;
        texcoord = mad(float2(2.0, 0.0), SMAA_RT_METRICS.xy, texcoord);
    }
    float offset = mad(-(255.0 / 127.0), SMAASearchLength(SMAATexturePass2D(searchTex), e, 0.5), 3.25);
    return mad(-SMAA_RT_METRICS.x, offset, texcoord.x);
}

float SMAASearchYUp(SMAATexture2D(edgesTex), SMAATexture2D(searchTex), float2 texcoord, float end) {
    float2 e = float2(1.0, 0.0);
    while (texcoord.y > end &&
           e.r > 0.8281 && // Is there some edge not activated?
           e.g == 0.0) { // Or is there a crossing edge that breaks the line?
        e = SMAASampleLevelZero(edgesTex, texcoord).rg;
        texcoord = mad(-float2(0.0, 2.0), SMAA_RT_METRICS.xy, texcoord);
    }
    float offset = mad(-(255.0 / 127.0), SMAASearchLength(SMAATexturePass2D(searchTex), e.gr, 0.0), 3.25);
    return mad(SMAA_RT_METRICS.y, offset, texcoord.y);
}

float SMAASearchYDown(SMAATexture2D(edgesTex), SMAATexture2D(searchTex), float2 texcoord, float end) {
    float2 e = float2(1.0, 0.0);
    while (texcoord.y < end &&
           e.r > 0.8281 && // Is there some edge not activated?
           e.g == 0.0) { // Or is there a crossing edge that breaks the line?
        e = SMAASampleLevelZero(edgesTex, texcoord).rg;
        texcoord = mad(float2(0.0, 2.0), SMAA_RT_METRICS.xy, texcoord);
    }
    float offset = mad(-(255.0 / 127.0), SMAASearchLength(SMAATexturePass2D(searchTex), e.gr, 0.5), 3.25);
    return mad(-SMAA_RT_METRICS.y, offset, texcoord.y);
}

/**
 * Ok, we have the distance and both crossing edges. So, what are the areas
 * at each side of current edge?
 */
float2 SMAAArea(SMAATexture2D(areaTex), float2 dist, float e1, float e2, float offset) {
    // Rounding prevents precision errors of bilinear filtering:
    float2 texcoord = mad(float2(SMAA_AREATEX_MAX_DISTANCE, SMAA_AREATEX_MAX_DISTANCE), round(4.0 * float2(e1, e2)), dist);

    // We do a scale and bias for mapping to texel space:
    texcoord = mad(SMAA_AREATEX_PIXEL_SIZE, texcoord, 0.5 * SMAA_AREATEX_PIXEL_SIZE);

    // Move to proper place, according to the subpixel offset:
    texcoord.y = mad(SMAA_AREATEX_SUBTEX_SIZE, offset, texcoord.y);

    // Do it!
    return SMAA_AREATEX_SELECT(SMAASampleLevelZero(areaTex, texcoord));
}

//-----------------------------------------------------------------------------
// Corner Detection Functions

void SMAADetectHorizontalCornerPattern(SMAATexture2D(edgesTex), inout float2 weights, float4 texcoord, float2 d) {
    #if !defined(SMAA_DISABLE_CORNER_DETECTION)
    float2 leftRight = step(d.xy, d.yx);
    float2 rounding = (1.0 - SMAA_CORNER_ROUNDING_NORM) * leftRight;

    rounding /= leftRight.x + leftRight.y; // Reduce blending for pixels in the center of a line.

    float2 factor = float2(1.0, 1.0);
    factor.x -= rounding.x * SMAASampleLevelZeroOffset(edgesTex, texcoord.xy, int2(0,  1)).r;
    factor.x -= rounding.y * SMAASampleLevelZeroOffset(edgesTex, texcoord.zw, int2(1,  1)).r;
    factor.y -= rounding.x * SMAASampleLevelZeroOffset(edgesTex, texcoord.xy, int2(0, -2)).r;
    factor.y -= rounding.y * SMAASampleLevelZeroOffset(edgesTex, texcoord.zw, int2(1, -2)).r;

    weights *= saturate(factor);
    #endif
}

void SMAADetectVerticalCornerPattern(SMAATexture2D(edgesTex), inout float2 weights, float4 texcoord, float2 d) {
    #if !defined(SMAA_DISABLE_CORNER_DETECTION)
    float2 leftRight = step(d.xy, d.yx);
    float2 rounding = (1.0 - SMAA_CORNER_ROUNDING_NORM) * leftRight;

    rounding /= leftRight.x + leftRight.y;

    float2 factor = float2(1.0, 1.0);
    factor.x -= rounding.x * SMAASampleLevelZeroOffset(edgesTex, texcoord.xy, int2( 1, 0)).g;
    factor.x -= rounding.y * SMAASampleLevelZeroOffset(edgesTex, texcoord.zw, int2( 1, 1)).g;
    factor.y -= rounding.x * SMAASampleLevelZeroOffset(edgesTex, texcoord.xy, int2(-2, 0)).g;
    factor.y -= rounding.y * SMAASampleLevelZeroOffset(edgesTex, texcoord.zw, int2(-2, 1)).g;

    weights *= saturate(factor);
    #endif
}

//-----------------------------------------------------------------------------
// Blending Weight Calculation Pixel Shader (Second Pass)

float4 SMAABlendingWeightCalculationPS(float2 texcoord,
                                       float2 pixcoord,
                                       float4 offset[3],
                                       SMAATexture2D(edgesTex),
                                       SMAATexture2D(areaTex),
                                       SMAATexture2D(searchTex),
                                       float4 subsampleIndices) { // Just pass zero for SMAA 1x, see @SUBSAMPLE_INDICES.
    float4 weights = float4(0.0, 0.0, 0.0, 0.0);

    float2 e = SMAASample(edgesTex, texcoord).rg;

    SMAA_BRANCH
    if (e.g > 0.0) { // Edge at north
        #if !defined(SMAA_DISABLE_DIAG_DETECTION)
        // Diagonals have both north and west edges, so searching for them in
        // one of the boundaries is enough.
        weights.rg = SMAACalculateDiagWeights(SMAATexturePass2D(edgesTex), SMAATexturePass2D(areaTex), texcoord, e, subsampleIndices);

        // We give priority to diagonals, so if we find a diagonal we skip
        // horizontal/vertical processing.
        SMAA_BRANCH
        if (weights.r == -weights.g) { // weights.r + weights.g == 0.0
        #endif

        float2 d;

        // Find the distance to the left:
        float3 coords;
        coords.x = SMAASearchXLeft(SMAATexturePass2D(edgesTex), SMAATexturePass2D(searchTex), offset[0].xy, offset[2].x);
        coords.y = offset[1].y; // offset[1].y = texcoord.y - 0.25 * SMAA_RT_METRICS.y (@CROSSING_OFFSET)
        d.x = coords.x;

        // Now fetch the left crossing edges, two at a time using bilinear
        // filtering. Sampling at -0.25 (see @CROSSING_OFFSET) enables to
        // discern what value each edge has:
        float e1 = SMAASampleLevelZero(edgesTex, coords.xy).r;

        // Find the distance to the right:
        coords.z = SMAASearchXRight(SMAATexturePass2D(edgesTex), SMAATexturePass2D(searchTex), offset[0].zw, offset[2].y);
        d.y = coords.z;

        // We want the distances to be in pixel units (doing this here allow to
        // better interleave arithmetic and memory accesses):
        d = abs(round(mad(SMAA_RT_METRICS.zz, d, -pixcoord.xx)));

        // SMAAArea below needs a sqrt, as the areas texture is compressed
        // quadratically:
        float2 sqrt_d = sqrt(d);

        // Fetch the right crossing edges:
        float e2 = SMAASampleLevelZeroOffset(edgesTex, coords.zy, int2(1, 0)).r;

        // Ok, we know how this pattern looks like, now it is time for getting
        // the actual area:
        weights.rg = SMAAArea(SMAATexturePass2D(areaTex), sqrt_d, e1, e2, subsampleIndices.y);

        // Fix corners:
        coords.y = texcoord.y;
        SMAADetectHorizontalCornerPattern(SMAATexturePass2D(edgesTex), weights.rg, coords.xyzy, d);

        #if !defined(SMAA_DISABLE_DIAG_DETECTION)
        } else
            e.r = 0.0; // Skip vertical processing.
        #endif
    }

    SMAA_BRANCH
    if (e.r > 0.0) { // Edge at west
        float2 d;

        // Find the distance to the top:
        float3 coords;
        coords.y = SMAASearchYUp(SMAATexturePass2D(edgesTex), SMAATexturePass2D(searchTex), offset[1].xy, offset[2].z);
        coords.x = offset[0].x; // offset[1].x = texcoord.x - 0.25 * SMAA_RT_METRICS.x;
        d.x = coords.y;

        // Fetch the top crossing edges:
        float e1 = SMAASampleLevelZero(edgesTex, coords.xy).g;

        // Find the distance to the bottom:
        coords.z = SMAASearchYDown(SMAATexturePass2D(edgesTex), SMAATexturePass2D(searchTex), offset[1].zw, offset[2].w);
        d.y = coords.z;

        // We want the distances to be in pixel units:
        d = abs(round(mad(SMAA_RT_METRICS.ww, d, -pixcoord.yy)));

        // SMAAArea below needs a sqrt, as the areas texture is compressed
        // quadratically:
        float2 sqrt_d = sqrt(d);

        // Fetch the bottom crossing edges:
        float e2 = SMAASampleLevelZeroOffset(edgesTex, coords.xz, int2(0, 1)).g;

        // Get the area for this direction:
        weights.ba = SMAAArea(SMAATexturePass2D(areaTex), sqrt_d, e1, e2, subsampleIndices.x);

        // Fix corners:
        coords.x = texcoord.x;
        SMAADetectVerticalCornerPattern(SMAATexturePass2D(edgesTex), weights.ba, coords.xyxz, d);
    }

    return weights;
}

//-----------------------------------------------------------------------------
// Neighborhood Blending Pixel Shader (Third Pass)

float4 SMAANeighborhoodBlendingPS(float2 texcoord,
                                  float4 offset,
                                  SMAATexture2D(colorTex),
                                  SMAATexture2D(blendTex)
                                  #if SMAA_REPROJECTION
                                  , SMAATexture2D(velocityTex)
                                  #endif
                                  ) {
    // Fetch the blending weights for current pixel:
    float4 a;
    a.x = SMAASample(blendTex, offset.xy).a; // Right
    a.y = SMAASample(blendTex, offset.zw).g; // Top
    a.wz = SMAASample(blendTex, texcoord).xz; // Bottom / Left

    // Is there any blending weight with a value greater than 0.0?
    SMAA_BRANCH
    if (dot(a, float4(1.0, 1.0, 1.0, 1.0)) < 1e-5) {
        float4 color = SMAASampleLevelZero(colorTex, texcoord);

        #if SMAA_REPROJECTION
        float2 velocity = SMAA_DECODE_VELOCITY(SMAASampleLevelZero(velocityTex, texcoord));

        // Pack velocity into the alpha channel:
        color.a = sqrt(5.0 * length(velocity));
        #endif

        return color;
    } else {
        bool h = max(a.x, a.z) > max(a.y, a.w); // max(horizontal) > max(vertical)

        // Calculate the blending offsets:
        float4 blendingOffset = float4(0.0, a.y, 0.0, a.w);
        float2 blendingWeight = a.yw;
        SMAAMovc(bool4(h, h, h, h), blendingOffset, float4(a.x, 0.0, a.z, 0.0));
        SMAAMovc(bool2(h, h), blendingWeight, a.xz);
        blendingWeight /= dot(blendingWeight, float2(1.0, 1.0));

        // Calculate the texture coordinates:
        float4 blendingCoord = mad(blendingOffset, float4(SMAA_RT_METRICS.xy, -SMAA_RT_METRICS.xy), texcoord.xyxy);

        // We exploit bilinear filtering to mix current pixel with the chosen
        // neighbor:
        float4 color = blendingWeight.x * SMAASampleLevelZero(colorTex, blendingCoord.xy);
        color += blendingWeight.y * SMAASampleLevelZero(colorTex, blendingCoord.zw);

        #if SMAA_REPROJECTION
        // Antialias velocity for proper reprojection in a later stage:
        float2 velocity = blendingWeight.x * SMAA_DECODE_VELOCITY(SMAASampleLevelZero(velocityTex, blendingCoord.xy));
        velocity += blendingWeight.y * SMAA_DECODE_VELOCITY(SMAASampleLevelZero(velocityTex, blendingCoord.zw));

        // Pack velocity into the alpha channel:
        color.a = sqrt(5.0 * length(velocity));
        #endif

        return color;
    }
}

//-----------------------------------------------------------------------------
// Temporal Resolve Pixel Shader (Optional Pass)

float4 SMAAResolvePS(float2 texcoord,
                     SMAATexture2D(currentColorTex),
                     SMAATexture2D(previousColorTex)
                     #if SMAA_REPROJECTION
                     , SMAATexture2D(velocityTex)
                     #endif
                     ) {
    #if SMAA_REPROJECTION
    // Velocity is assumed to be calculated for motion blur, so we need to
    // inverse it for reprojection:
    float2 velocity = -SMAA_DECODE_VELOCITY(SMAASamplePoint(velocityTex, texcoord).rg);

    // Fetch current pixel:
    float4 current = SMAASamplePoint(currentColorTex, texcoord);

    // Reproject current coordinates and fetch previous pixel:
    float4 previous = SMAASamplePoint(previousColorTex, texcoord + velocity);

    // Attenuate the previous pixel if the velocity is different:
    float delta = abs(current.a * current.a - previous.a * previous.a) / 5.0;
    float weight = 0.5 * saturate(1.0 - sqrt(delta) * SMAA_REPROJECTION_WEIGHT_SCALE);

    // Blend the pixels according to the calculated weight:
    return lerp(current, previous, weight);
    #else
    // Just blend the pixels:
    float4 current = SMAASamplePoint(currentColorTex, texcoord);
    float4 previous = SMAASamplePoint(previousColorTex, texcoord);
    return lerp(current, previous, 0.5);
    #endif
}

//-----------------------------------------------------------------------------
// Separate Multisamples Pixel Shader (Optional Pass)

#ifdef SMAALoad
void SMAASeparatePS(float4 position,
                    float2 texcoord,
                    out float4 target0,
                    out float4 target1,
                    SMAATexture2DMS2(colorTexMS)) {
    int2 pos = int2(position.xy);
    target0 = SMAALoad(colorTexMS, pos, 0);
    target1 = SMAALoad(colorTexMS, pos, 1);
}
#endif

//-----------------------------------------------------------------------------
#endif // SMAA_INCLUDE_PS

float4 PSEdge(SO i) : SV_Target {
    float4 offset[3];
    SMAAEdgeDetectionVS(i.uv, offset);
    float2 edges = SMAAColorEdgeDetectionPS(i.uv, offset, g_color);
    return float4(edges, 0.0, 1.0);
}
float4 PSBlend(SO i) : SV_Target {
    float2 pixcoord;
    float4 offset[3];
    SMAABlendingWeightCalculationVS(i.uv, pixcoord, offset);
    return SMAABlendingWeightCalculationPS(i.uv, pixcoord, offset, g_edges, g_area, g_search, float4(0, 0, 0, 0));
}
float4 PSNeighbor(SO i) : SV_Target {
    float4 offset;
    SMAANeighborhoodBlendingVS(i.uv, offset);
    return SMAANeighborhoodBlendingPS(i.uv, offset, g_color, g_edges);
}
)HLSL";
