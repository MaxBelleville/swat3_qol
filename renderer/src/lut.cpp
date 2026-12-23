// 3D LUT loading (IRIX .cube) and built-in grading presets, used by the present pass.
#include "lut.h"
#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static uint8_t Clamp8(float v) {
    int i = (int)(v * 255.f + 0.5f);
    return (uint8_t)(i < 0 ? 0 : i > 255 ? 255 : i);
}

uint8_t* LutLoadCube(const char* path, int* nOut) {
    *nOut = 0;
    char full[MAX_PATH];
    if (path[0] && path[1] == ':') _snprintf(full, sizeof(full), "%s", path);
    else _snprintf(full, sizeof(full), "%s%s", g_dir, path);
    FILE* f = fopen(full, "r");
    if (!f) { Log("LUT: cannot open %s", full); return nullptr; }
    const int kMax = 64;
    float* vals = new float[kMax * kMax * kMax * 3];
    int n = 0, nv = 0;
    float dmin[3] = {0, 0, 0}, dmax[3] = {1, 1, 1};
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\r' || line[0] == '\n') continue;
        if (!strncmp(line, "LUT_3D_SIZE", 11)) {
            n = atoi(line + 11);
            if (n < 2 || n > kMax) { Log("LUT: unsupported LUT_3D_SIZE %d (2..%d)", n, kMax); n = 0; break; }
            continue;
        }
        if (!strncmp(line, "DOMAIN_MIN", 10)) { sscanf(line + 10, "%f %f %f", &dmin[0], &dmin[1], &dmin[2]); continue; }
        if (!strncmp(line, "DOMAIN_MAX", 10)) { sscanf(line + 10, "%f %f %f", &dmax[0], &dmax[1], &dmax[2]); continue; }
        if (!strncmp(line, "TITLE", 5)) continue;
        if (!strncmp(line, "LUT_1D_SIZE", 11)) { Log("LUT: 1D .cube files are not supported - use a 3D LUT"); n = 0; break; }
        float r, g, b;
        if (sscanf(line, "%f %f %f", &r, &g, &b) == 3 && nv < kMax * kMax * kMax) {
            vals[nv * 3] = r; vals[nv * 3 + 1] = g; vals[nv * 3 + 2] = b;
            nv++;
        }
    }
    fclose(f);
    if (n < 2 || nv < n * n * n) { Log("LUT: %s is not a complete %d^3 LUT (%d entries)", full, n, nv); delete[] vals; return nullptr; }
    uint8_t* out = new uint8_t[n * n * n * 4];
    for (int i = 0; i < n * n * n; i++)
        for (int k = 0; k < 3; k++) {
            float span = dmax[k] - dmin[k];
            out[i * 4 + k] = Clamp8(span > 1e-9f ? (vals[i * 3 + k] - dmin[k]) / span : vals[i * 3 + k]);
        }
    for (int i = 0; i < n * n * n; i++) out[i * 4 + 3] = 255;
    delete[] vals;
    *nOut = n;
    Log("LUT: loaded %s (%d^3)", full, n);
    return out;
}

uint8_t* LutPresetData(int preset, int* nOut) {
    *nOut = 0;
    if (preset < 1 || preset > 4) return nullptr;
    const int n = 33;
    uint8_t* out = new uint8_t[n * n * n * 4];
    int i = 0;
    for (int b = 0; b < n; b++)
        for (int g = 0; g < n; g++)
            for (int r = 0; r < n; r++) {
                float R = r / (n - 1.f), G = g / (n - 1.f), B = b / (n - 1.f);
                float lum = 0.299f * R + 0.587f * G + 0.114f * B;
                float rr = R, gg = G, bb = B;
                switch (preset) {
                case 1:   // warm: amber lift, cool channels pulled down
                    rr = R * 1.06f + 0.015f; gg = G * 1.01f + 0.005f; bb = B * 0.88f;
                    break;
                case 2:   // cool: blue lift, red pulled down
                    rr = R * 0.90f; gg = G * 0.98f; bb = B * 1.08f + 0.012f;
                    break;
                case 3:   // noir: desaturate + contrast
                    rr = gg = bb = (lum - 0.5f) * 1.25f + 0.5f;
                    break;
                case 4: { // film: S-curve + teal shadows / warm highlights
                    float sr = R * R * (3.f - 2.f * R), sg = G * G * (3.f - 2.f * G), sb = B * B * (3.f - 2.f * B);
                    rr = R + (sr - R) * 0.55f; gg = G + (sg - G) * 0.55f; bb = B + (sb - B) * 0.55f;
                    rr += lum * 0.02f; bb += (1.f - lum) * 0.03f;
                    break;
                }
                }
                out[i * 4] = Clamp8(rr); out[i * 4 + 1] = Clamp8(gg); out[i * 4 + 2] = Clamp8(bb); out[i * 4 + 3] = 255;
                i++;
            }
    *nOut = n;
    Log("LUT: built-in preset %d (%d^3)", preset, n);
    return out;
}
