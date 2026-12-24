// Changes to swat.exe itself, made in memory when the game starts (the exe file is not touched).
// They give the ORIGINAL swat.exe what the Last Resort exe had built in, plus a few options:
// texture size limit, draw distance, every resolution in the video options, a forced mission
// resolution, intro skip and field of view. Every patch first checks that the bytes are what this
// game version has; with any other exe it does nothing and says so in the log.
#include "symbols.h"
#include "gamefix.h"
#include "qol.h"   // g_qolApi (renderer API, for the lm32 registry addresses)
#include "rag.h"   // RagdollHitEnabled / RagdollInstallHitDetour / RagOnHit
#include <stdio.h>
#include <math.h>

// Writes bytes into the game's code / data if the current bytes are `expect` (nullptr = any)
static bool Patch(uintptr_t addr, const void* expect, const void* bytes, size_t n) {
    uint8_t* p = (uint8_t*)addr;
    if (!Readable(p, n)) return false;
    if (expect && memcmp(p, expect, n)) return false;
    DWORD old;
    if (!VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    if (n >= 5 && ((const uint8_t*)bytes)[0] == 0xe9) {
        // Jump patch: payload (rel32 + any NOPs) first, opcode byte last
        // (atomic single-byte write) so a concurrent thread executing this
        // entry sees the original bytes or the complete jump, never a torn
        // rel32. See EnhancedHookEntry (enhanced_diagnostics.cpp).
        memcpy(p + 1, (const uint8_t*)bytes + 1, n - 1);
        __asm__ volatile("" ::: "memory");
        p[0] = 0xe9;
    } else {
        memcpy(p, bytes, n);
    }
    VirtualProtect(p, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, n);
    return true;
}
static bool Bytes(uintptr_t addr, const void* expect, size_t n) { return Readable((void*)addr, n) && !memcmp((void*)addr, expect, n); }

static void PatchMenuResolution();

// ---- Last Resort mount toggle -----------------------------------------------------------------
// [LastResort] Enabled in swat3d11.ini: 1 mounts the mod, 0 unmounts it. The ASI
// always manages Swat.ini while it runs (the launcher's mount setting is only
// authoritative when the ASI is not loaded). Mirrors the Last Resort launcher's
// own model (see Other Projects/swat-launcher): mount only the ONE res file for
// the effective menu tier (original->00.res, 800->01.res, 1366->02.res,
// 1920->03.res) right after ./, and put the newest Mods\*resort*.zip (by file
// name, so revisions keep working) in Mods=.
// Runs in GameFixEarly, before the engine reads Swat.ini.
static bool TokResort(const char* tok) {
    char low[MAX_PATH];
    size_t i = 0;
    for (; tok[i] && i + 1 < sizeof(low); i++) { char c = tok[i]; low[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
    low[i] = 0;
    return strstr(low, "resort") != nullptr;
}
static char* TrimTok(char* s) {
    while (*s == ' ' || *s == '\t') s++;
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) s[--n] = 0;
    return s;
}
// The single res file for the effective menu tier: explicit QoL MenuResolution /
// ScreenSize wins, then the exe variant marker, then the exe immediates.
static const char* TierResFile() {
    if (!_stricmp(g_cfg.argScreenSize, "game")) return "00.res";   // ScreenSize=game: original tier, whatever the exe variant
    if (!_stricmp(g_cfg.menuRes, "800x600") || g_cfg.argSSW == 800) return "01.res";
    if (!_stricmp(g_cfg.menuRes, "1366x768") || g_cfg.argSSW == 1366) return "02.res";
    if (!_stricmp(g_cfg.menuRes, "1920x1080") || g_cfg.argSSW == 1920) return "03.res";
    if (g_cfg.argSSW > 0) return g_cfg.argSSW < 1083 ? "01.res" : g_cfg.argSSW < 1643 ? "02.res" : "03.res";
    int vt = ExeVariantTier();
    if (vt == 800) return "01.res";
    if (vt == 1366) return "02.res";
    if (vt == 1920) return "03.res";
    if (vt == 0) return "00.res";
    if (Bytes(SWAT_SITE_MENU_FALLBACK_W_INSTR, "\xb8", 1)) {
        uint32_t iw = *(uint32_t*)SWAT_SITE_MENU_FALLBACK_W_VAL;
        if (iw == 1366) return "02.res";
        if (iw == 1920) return "03.res";
    }
    return "00.res";
}
void ApplyLastResortMount(int mode) {
    if (mode < 0) return;
    char path[MAX_PATH];
    _snprintf(path, sizeof(path), "%sSwat.ini", g_dir);
    static char buf[65536];
    FILE* f = fopen(path, "rb");
    if (!f) return;
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    char *pathsLine = nullptr, *pathsVal = nullptr, *pathsEol = nullptr;
    char *modsLine = nullptr, *modsVal = nullptr, *modsEol = nullptr;
    for (char* p = buf; *p; p++) {
        if (p != buf && p[-1] != '\n') continue;
        if (!pathsVal && !_strnicmp(p, "paths=", 6)) { pathsLine = p; pathsVal = p + 6; pathsEol = pathsVal; while (*pathsEol && *pathsEol != '\n' && *pathsEol != '\r') pathsEol++; }
        else if (!modsVal && !_strnicmp(p, "mods=", 5)) { modsLine = p; modsVal = p + 5; modsEol = modsVal; while (*modsEol && *modsEol != '\n' && *modsEol != '\r') modsEol++; }
    }
    if (!pathsVal) { Log("Last Resort: no paths= line in Swat.ini - mounts unchanged"); return; }
    // discover assets (enable only): the single tier res (launcher model), plus the
    // newest Mods\*resort*.zip by file name so revisions keep working
    char tierRes[64] = "";
    char modToken[64] = "";
    if (mode == 1) {
        const char* want = TierResFile();
        char full[MAX_PATH];
        _snprintf(full, sizeof(full), "%sLastResort\\%s", g_dir, want);
        if (GetFileAttributesA(full) != INVALID_FILE_ATTRIBUTES) { strncpy(tierRes, want, 63); tierRes[63] = 0; }
        else Log("Last Resort: tier res %s not found - no res mounted (mod zip only)", want);
        char pat[MAX_PATH];
        _snprintf(pat, sizeof(pat), "%sMods\\*.zip", g_dir);
        WIN32_FIND_DATAA fd;
        char best[64] = "";
        HANDLE h = FindFirstFileA(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && TokResort(fd.cFileName) && strcmp(fd.cFileName, best) > 0) {
                    strncpy(best, fd.cFileName, 63); best[63] = 0;
                }
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        if (best[0]) {
            strncpy(modToken, best, 63); modToken[63] = 0;
            size_t bl = strlen(modToken);
            if (bl > 4 && !_stricmp(modToken + bl - 4, ".zip")) modToken[bl - 4] = 0;
        }
        if (!tierRes[0] && !modToken[0]) {
            Log("Last Resort: no tier res or Mods\\*resort*.zip found next to swat.exe - mounts unchanged");
            return;
        }
    }
    // rebuild paths value (resort tokens dropped, discovered res inserted after a leading ./)
    static char vcopy[8192];
    static char entries[64][MAX_PATH];
    int count = 0;
    size_t vlen = (size_t)(pathsEol - pathsVal);
    if (vlen >= sizeof(vcopy)) return;
    memcpy(vcopy, pathsVal, vlen); vcopy[vlen] = 0;
    for (char* tok = strtok(vcopy, ";"); tok && count < 64; tok = strtok(nullptr, ";")) {
        char* t = TrimTok(tok);
        if (!*t || TokResort(t)) continue;
        strcpy(entries[count++], t);
    }
    static char newPaths[8192];
    newPaths[0] = 0;
    auto appendTok = [&](const char* t) { if (newPaths[0]) strcat(newPaths, ";"); strcat(newPaths, t); };
    if (mode == 1) {
        int ins = (count > 0 && (!strcmp(entries[0], "./") || !strcmp(entries[0], ".\\") || !strcmp(entries[0], "."))) ? 1 : 0;
        for (int i = 0; i < ins; i++) appendTok(entries[i]);
        if (tierRes[0]) { char tok[96]; _snprintf(tok, sizeof(tok), "./LastResort/%s", tierRes); appendTok(tok); }
        for (int i = ins; i < count; i++) appendTok(entries[i]);
    } else {
        for (int i = 0; i < count; i++) appendTok(entries[i]);
    }
    // rebuild Mods value
    bool haveMods = modsVal != nullptr;
    bool modsInsert = !haveMods && mode == 1 && modToken[0];
    static char newMods[8192];
    newMods[0] = 0;
    if (haveMods || modsInsert) {
        static char mcopy[8192];
        static char mentries[64][MAX_PATH];
        int mcount = 0;
        if (haveMods) {
            size_t mlen = (size_t)(modsEol - modsVal);
            if (mlen >= sizeof(mcopy)) return;
            memcpy(mcopy, modsVal, mlen); mcopy[mlen] = 0;
            for (char* tok = strtok(mcopy, ",;"); tok && mcount < 64; tok = strtok(nullptr, ",;")) {
                char* t = TrimTok(tok);
                if (!*t) continue;
                if (TokResort(t)) {
                    if (mode != 1) continue;              // unmounting: drop resort tokens
                    if (modToken[0] && !strcmp(t, modToken)) { strcpy(mentries[mcount++], t); modToken[0] = 0; }   // keep launcher's position, don't re-append
                    continue;
                }
                strcpy(mentries[mcount++], t);
            }
        }
        for (int i = 0; i < mcount; i++) { if (newMods[0]) strcat(newMods, ","); strcat(newMods, mentries[i]); }
        if (mode == 1 && modToken[0]) { if (newMods[0]) strcat(newMods, ","); strcat(newMods, modToken); }
    }
    auto valChanged = [](const char* nv, const char* v, const char* e) {
        size_t l = (size_t)(e - v);
        return strlen(nv) != l || strncmp(nv, v, l) != 0;
    };
    bool pathsChanged = valChanged(newPaths, pathsVal, pathsEol);
    bool modsChanged = haveMods && valChanged(newMods, modsVal, modsEol);
    if (!pathsChanged && !modsChanged && !modsInsert) {
        Log(mode == 1 ? "Last Resort: already mounted in Swat.ini" : "Last Resort: already unmounted in Swat.ini");
        return;
    }
    // rebuild the file line by line, substituting the two values (and inserting Mods= if needed)
    static char out[65536];
    size_t olen = 0;
    bool overflow = false;
    auto putN = [&](const char* s, size_t l) { if (olen + l >= sizeof(out) - 1) { overflow = true; return; } memcpy(out + olen, s, l); olen += l; };
    auto putS = [&](const char* s) { putN(s, strlen(s)); };
    for (char* p = buf; *p && !overflow;) {
        char* eol = strchr(p, '\n');
        size_t linelen = eol ? (size_t)(eol - p + 1) : strlen(p);
        bool hasCr = linelen >= 2 && p[linelen - 2] == '\r';
        if (p == pathsLine) {
            putS("paths="); putS(newPaths);
            if (eol) { if (!hasCr) putS("\r"); putS("\n"); }
            if (modsInsert) { if (!eol) putS("\r\n"); putS("Mods="); putS(newMods); putS("\r\n"); }
        } else if (haveMods && p == modsLine) {
            putS("Mods="); putS(newMods);
            if (eol) putS(hasCr ? "\r\n" : "\n");
        } else putN(p, linelen);
        p += linelen;
        if (!eol) break;
    }
    if (overflow) { Log("Last Resort: Swat.ini too large to rewrite - mounts unchanged"); return; }
    SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
    f = fopen(path, "wb");
    if (!f) { Log("Last Resort: could not write Swat.ini"); return; }
    fwrite(out, 1, olen, f);
    fclose(f);
    if (mode == 1) Log("Last Resort: mounted in Swat.ini (tier res %s%s)", tierRes[0] ? tierRes : "(none)", modToken[0] ? ", mod zip mounted" : "");
    else Log("Last Resort: unmounted from Swat.ini");
}

// ---- early fixes (run at DLL load, before the game reads its command line or sets anything up) --
// A missing root Swat.ini (e.g. after Steam "verify integrity" removes it) leaves
// the engine's paths object null: the startup cfg save then faults reading
// [engine+0x154] and intermittently dies unhandled at the "Loading Game Files"
// splash. Recreate the retail default before the engine reads it.
void EnsureSwatIni() {
    char path[MAX_PATH];
    _snprintf(path, sizeof(path), "%sSwat.ini", g_dir);
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return;
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fputs("[SWAT]\r\n\r\npaths=.\\;.\\campaigns;.\\swatdata.res;.\\sound.res;.\\scenes.res\r\n"
          "RegisterApp=AccountWizard.exe\r\nTakeDownStudioURL=http://www.activision.com\r\n", f);
    fclose(f);
    Log("Swat.ini was missing - recreated retail default (startup cfg-save crash guard)");
}

void GameFixEarly() {
    uint32_t esp0 = 0;
    asm volatile("movl %%esp, %0" : "=r"(esp0));
    uint32_t ra0 = esp0 ? *(uint32_t*)(uintptr_t)esp0 : 0;
    if (!g_cfg.gameFixes) { QolMarker("early: game fixes off"); return; }
    QolMarker("early: enter");
    if (g_cfg.argEditPrompts) { *(int*)SWAT_G_EDIT_PROMPTS = 1; Log("arguments: -editprompts enabled"); }
    if (g_cfg.argNoP2P) { *(int*)SWAT_G_NO_P2P = 1; Log("arguments: -nop2p set"); }
    EnsureSwatIni();
    // Menu resolution must land before engine init reads the fallback immediates
    // and swat.cfg (the main menu is laid out from those values during init).
    PatchMenuResolution();
    QolMarker("early: menu patch done");
    if (!g_cfg.skipIntro) return;
    QolMarker("early: intro check");
    // the game's "-nointro" switch clears this flag; the string next to it identifies the exe
    if (!Bytes(SWAT_STR_NOINTER_SWITCH, "-nointro", 9) || !Readable((void*)SWAT_G_SKIP_INTRO_FLAG, 4) || *(uint32_t*)SWAT_G_SKIP_INTRO_FLAG > 1) {
        Log("skip intro: this swat.exe build is not recognised - intro left on");
        return;
    }
    QolMarker("early: intro recognised");
    uint32_t zero = 0;
    if (Patch(SWAT_G_SKIP_INTRO_FLAG, nullptr, &zero, 4)) Log("skip intro: on");
    else Log("skip intro: could not change the setting");
    QolMarker("early: intro patch done");
    {   // stack sanity: the return address slot must be unchanged and ESP must come back
        uint32_t esp1 = 0;
        asm volatile("movl %%esp, %0" : "=r"(esp1));
        char b[96];
        _snprintf(b, sizeof(b), "early: stack esp %08x->%08x ret %08x now %08x", esp0, esp1, ra0, esp0 ? *(uint32_t*)(uintptr_t)esp0 : 0);
        QolMarker(b);
    }
}

// ---- texture size limit -------------------------------------------------------------------------
static void PatchTextureLimit() {
    int lim = g_cfg.maxTexture;
    if (lim != 256 && lim != 512 && lim != 1024 && lim != 2048 && lim != 4096) {
        Log("MaxTextureSize=%d ignored (use 256, 512, 1024, 2048 or 4096)", lim);
        return;
    }
    // cmp reg, imm32 (4 places), cmp cx/ax, imm16 (2 places), and the two "push 256" of the error message
    static const uintptr_t imm32[4] = {SWAT_SITE_TEX_CREATE_LIMIT_W, SWAT_SITE_TEX_CREATE_LIMIT_H, SWAT_SITE_TEX_LOAD_LIMIT_W, SWAT_SITE_TEX_LOAD_LIMIT_H};
    static const uintptr_t imm16[2] = {SWAT_SITE_TEX_TGA_LIMIT_W, SWAT_SITE_TEX_TGA_LIMIT_H};
    static const uintptr_t msg[2] = {SWAT_SITE_TEX_CREATE_MSG_VAL, SWAT_SITE_TEX_LOAD_MSG_VAL};
    if (!Bytes(SWAT_SITE_TEX_CREATE_CMP_W, "\x81\xff", 2) || !Bytes(SWAT_SITE_TEX_CREATE_CMP_H, "\x81\xfb", 2) || !Bytes(SWAT_SITE_TEX_LOAD_CMP_W, "\x81\xfe", 2) ||
        !Bytes(SWAT_SITE_TEX_LOAD_CMP_H, "\x81\xfb", 2) || !Bytes(SWAT_SITE_TEX_TGA_CMP_W, "\x66\x81\xf9", 3) || !Bytes(SWAT_SITE_TEX_TGA_CMP_H, "\x66\x3d", 2) ||
        !Bytes(SWAT_SITE_TEX_CREATE_MSG_INSTR, "\x68", 1) || !Bytes(SWAT_SITE_TEX_LOAD_MSG_INSTR, "\x68", 1)) {
        Log("texture size limit: this swat.exe build is not recognised - left unchanged");
        return;
    }
    uint32_t cur = *(uint32_t*)imm32[0];
    if (cur != 256 && cur != 512 && cur != 1024 && cur != 2048 && cur != 4096) { Log("texture size limit: unexpected value %u - left unchanged", cur); return; }
    if ((int)cur == lim && *(uint32_t*)msg[0] == (uint32_t)lim) { Log("texture size limit: already %d", lim); return; }
    uint32_t v32 = (uint32_t)lim; uint16_t v16 = (uint16_t)lim;
    for (uintptr_t a : imm32) Patch(a, nullptr, &v32, 4);
    for (uintptr_t a : imm16) Patch(a, nullptr, &v16, 2);
    for (uintptr_t a : msg) Patch(a, nullptr, &v32, 4);
    Log("texture size limit: %u -> %d", cur, lim);
}

// ---- draw distance (far clipping plane) --------------------------------------------------------
static void PatchDrawDistance() {
    int d = g_cfg.drawDistance;
    if (d < 700 || d > 6000) { Log("DrawDistance=%d ignored (use 700 to 6000; 1400 = original game, 2800 = Last Resort)", d); return; }
    // push <float far plane> / lea ecx, ...
    if (!Bytes(SWAT_SITE_DRAWDIST_PUSH, "\x68", 1) || !Bytes(SWAT_SITE_DRAWDIST_LEA, "\x8d", 1)) { Log("draw distance: this swat.exe build is not recognised - left unchanged"); return; }
    float cur; memcpy(&cur, (void*)SWAT_SITE_DRAWDIST_VAL, 4);
    if (!(cur >= 500 && cur <= 10000)) { Log("draw distance: unexpected value %g - left unchanged", cur); return; }
    float f = (float)d;
    if (cur == f) { Log("draw distance: already %d", d); return; }
    Patch(SWAT_SITE_DRAWDIST_VAL, nullptr, &f, 4);
    Log("draw distance: %g -> %d", cur, d);
}

// ---- every resolution in the video options ------------------------------------------------------
static void PatchModeFilter() {
    if (!g_cfg.allResolutions) return;
    // the mode list callback keeps only five classic sizes; jump straight to "keep this mode"
    static const uint8_t orig[8] = {0x81, 0xf9, 0x80, 0x02, 0x00, 0x00, 0x75, 0x07};
    static const uint8_t jmp[2] = {0xeb, 0x51};
    if (Bytes(SWAT_SITE_MODE_FILTER, jmp, 2)) { Log("in-game resolutions: already unlocked"); return; }
    if (!Bytes(SWAT_SITE_MODE_FILTER, orig, 8)) { Log("in-game resolutions: this swat.exe build is not recognised - unchanged"); return; }
    Patch(SWAT_SITE_MODE_FILTER, orig, jmp, 2);
    Log("in-game resolutions: all sizes up to 2048 pixels unlocked in the game's video options");
}

// ---- menu resolution --------------------------------------------------------------------------
// The fallback/menu resolution and the menu art file name are baked into the exe
// (that, plus the marker stamp, is all the Last Resort exe variants differ by).
// mov eax,<w> / mov ecx,<h> at SWAT_SITE_MENU_FALLBACK_W_INSTR set the fallback globals the engine starts
// with; push <h> / push <w> at SWAT_SITE_DEBRIEF_RES_H_INSTR set the debrief resolution. Patching the
// immediates and the two name strings (all four names are 8 chars + NUL) in memory
// replaces choosing a whole exe file per menu resolution.
// The engine sizes the main menu from swat.cfg's res= line at startup (the
// immediates above only supply the fallback values), so a menu resolution
// change has to rewrite that line too - at DLL load, before the engine reads
// it. (The many display_mode= lines are just the available-modes list.)
// Returns true if the file was changed.
static bool PatchCfgRes(int w, int h) {
    char path[MAX_PATH];
    strcpy(path, g_dir); strcat(path, "Swat.cfg");
    static char buf[65536];
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    for (char* p = buf; *p; p++) {
        if (p != buf && p[-1] != '\n') continue;
        if (strncmp(p, "res=", 4)) continue;
        char* eq = p + 4;
        while (*eq == ' ' || *eq == '\t') eq++;
        int cw = 0, ch = 0, used = 0;
        if (sscanf(eq, "%d %d%n", &cw, &ch, &used) != 2) return false;
        if (cw == w && ch == h) return false;
        static char out[65536];
        size_t head = (size_t)(eq - buf);
        size_t tail = strlen(eq + used);
        if (head + tail + 32 > sizeof(out)) return false;
        memcpy(out, buf, head);
        int wl = sprintf(out + head, "%d %d", w, h);
        memcpy(out + head + wl, eq + used, tail + 1);
        SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
        f = fopen(path, "wb");
        if (!f) return false;
        fwrite(out, 1, head + wl + tail, f);
        fclose(f);
        return true;
    }
    return false;
}

// Swat.ini paths decides which mounted res supplies the menu file: several
// LastResort\0N.res entries accumulate there (launcher saves, manual edits)
// and the first one containing a menu file wins - with the wrong res first,
// the main menu comes up at that res's layout while the mode is forced to the
// configured one. Rewrite the paths line at load: drop every LastResort res
// entry, then put the configured resolution's res first (none for 800x600,
// whose menu.dat is inside swatdata.res). Returns true if the file changed.
static bool PatchSwatIniPaths(const char* resEntry) {
    char path[MAX_PATH];
    strcpy(path, g_dir); strcat(path, "Swat.ini");
    static char buf[65536];
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    for (char* p = buf; *p; p++) {
        if (p != buf && p[-1] != '\n') continue;
        if (strncmp(p, "paths=", 6)) continue;
        char* val = p + 6;
        char* eol = val;
        while (*eol && *eol != '\n' && *eol != '\r') eol++;
        static char vcopy[8192];
        size_t vlen = (size_t)(eol - val);
        if (vlen >= sizeof(vcopy)) return false;
        memcpy(vcopy, val, vlen);
        vcopy[vlen] = 0;
        static char entries[64][MAX_PATH];
        int count = 0;
        for (char* tok = strtok(vcopy, ";"); tok && count < 64; tok = strtok(nullptr, ";")) {
            // drop Last Resort res entries (any slash style, case-insensitive)
            char low[MAX_PATH];
            size_t li = 0;
            for (size_t i = 0; tok[i] && li + 1 < sizeof(low); i++) {
                char c = tok[i] == '\\' ? '/' : tok[i];
                if (c >= 'A' && c <= 'Z') c += 32;
                low[li++] = c;
            }
            low[li] = 0;
            if (strstr(low, "lastresort/") && strstr(low, ".res")) continue;
            strcpy(entries[count++], tok);
        }
        int ins = 0;
        if (resEntry && count < 64) {
            ins = (count > 0 && (!strcmp(entries[0], "./") || !strcmp(entries[0], "."))) ? 1 : 0;
            for (int i = count; i > ins; i--) strcpy(entries[i], entries[i - 1]);
            strcpy(entries[ins], resEntry);
            count++;
        }
        static char newVal[8192];
        newVal[0] = 0;
        for (int i = 0; i < count; i++) {
            if (i) strcat(newVal, ";");
            strcat(newVal, entries[i]);
        }
        if (!strcmp(newVal, val) || (size_t)(eol - val) == strlen(newVal) && !strncmp(newVal, val, strlen(newVal)))
            return false;
        static char out[65536];
        size_t head = (size_t)(val - buf);
        size_t tail = strlen(eol);
        if (head + strlen(newVal) + tail + 1 > sizeof(out)) return false;
        memcpy(out, buf, head);
        strcpy(out + head, newVal);
        memcpy(out + head + strlen(newVal), eol, tail + 1);
        SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
        f = fopen(path, "wb");
        if (!f) return false;
        fwrite(out, 1, head + strlen(newVal) + tail, f);
        fclose(f);
        return true;
    }
    return false;
}

// Case-insensitive search for a file name inside an archive's central directory. Zip
// directory entries are plain text near the end of the file, so reading the tail is enough
// (and needs no inflate). The tail window must cover the whole central directory, though:
// a big mod zip's directory runs past 256 KB and the menu entries sit at its start, so
// parse the End Of Central Directory record and walk the directory headers instead.
static bool ArchiveHasFile(const char* path, const char* name) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    bool found = false;
    if (n >= 22) {
        long win = n > (64L << 10) + 22 ? (64L << 10) + 22 : n;
        static char tail[65536 + 22];
        fseek(f, n - win, SEEK_SET);
        size_t got = fread(tail, 1, (size_t)win, f);
        long eocd = -1;
        for (long i = (long)got - 22; i >= 0; i--) {
            if (memcmp(tail + i, "PK\x05\x06", 4)) continue;
            uint16_t comlen; memcpy(&comlen, tail + i + 20, 2);
            if (i + 22 + comlen != (long)got) continue;
            eocd = i; break;
        }
        if (eocd >= 0) {
            uint32_t cdSize, cdOff;
            memcpy(&cdSize, tail + eocd + 12, 4);
            memcpy(&cdOff, tail + eocd + 16, 4);
            if (cdOff != 0xFFFFFFFFu && (long)cdOff < n) {
                fseek(f, (long)cdOff, SEEK_SET);
                uint32_t left = cdSize;
                while (left >= 46 && !found) {
                    unsigned char hdr[46];
                    if (fread(hdr, 1, 46, f) != 46) break;
                    if (memcmp(hdr, "PK\x01\x02", 4)) break;
                    uint16_t nameLen, extraLen, commentLen;
                    memcpy(&nameLen, hdr + 28, 2); memcpy(&extraLen, hdr + 30, 2); memcpy(&commentLen, hdr + 32, 2);
                    char ename[512];
                    size_t rd = nameLen < sizeof(ename) - 1 ? nameLen : sizeof(ename) - 1;
                    size_t gotn = fread(ename, 1, rd, f);
                    ename[gotn] = 0;
                    if (gotn == nameLen) {
                        const char* base = ename;
                        for (const char* p = ename; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
                        if (!_stricmp(base, name)) found = true;
                    }
                    long skip = (long)nameLen - (long)gotn + extraLen + commentLen;
                    if (skip > 0) fseek(f, skip, SEEK_CUR);
                    left -= 46 + nameLen + extraLen + commentLen;
                }
            }
        }
    }
    if (!found) {   // fallback: plain-text tail scan (archives that are not zips)
        long win = n > (256L << 10) ? (256L << 10) : n;
        if (win > 0) {
            fseek(f, n - win, SEEK_SET);
            static char buf[256 << 10];
            size_t got = fread(buf, 1, (size_t)win, f);
            size_t nl = strlen(name);
            auto low = [](char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; };
            for (size_t i = 0; i + nl <= got && !found; i++) {
                size_t j = 0;
                while (j < nl && low(buf[i + j]) == low(name[j])) j++;
                if (j == nl) found = true;
            }
        }
    }
    fclose(f);
    return found;
}

// Resolve an ini path token against the game folder ('/' or '\', optional leading ".\").
static void FullGamePath(const char* token, char* out, int cap) {
    char t[MAX_PATH];
    lstrcpynA(t, token, MAX_PATH);
    for (char* c = t; *c; c++) if (*c == '/') *c = '\\';
    const char* src = t;
    while (src[0] == '.' && (src[1] == '\\' || src[1] == 0)) src += src[1] ? 2 : 1;
    if (src[0] && src[1] == ':') _snprintf(out, cap, "%s", src);
    else _snprintf(out, cap, "%s%s", g_dir, src);
}

// Is this menu .dat file actually readable? A loose file, or the name present
// in the central directory of a mounted .res/.zip from Swat.ini paths or Mods.
static bool DatReachable(const char* dat) {
    char path[MAX_PATH];
    _snprintf(path, sizeof(path), "%s%s", g_dir, dat);
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return true;
    char iniPath[MAX_PATH];
    _snprintf(iniPath, sizeof(iniPath), "%sSwat.ini", g_dir);
    static char buf[8192];
    GetPrivateProfileStringA("SWAT", "paths", "", buf, sizeof(buf), iniPath);
    for (char* tok = strtok(buf, ";"); tok; tok = strtok(nullptr, ";")) {
        const char* e = tok + strlen(tok);
        while (e > tok && (e[-1] == ' ' || e[-1] == '\t')) e--;
        if (e - tok < 5) continue;
        if (_strnicmp(e - 4, ".res", 4) && _strnicmp(e - 4, ".zip", 4)) continue;
        char full[MAX_PATH];
        FullGamePath(tok, full, MAX_PATH);
        if (ArchiveHasFile(full, dat)) return true;
    }
    GetPrivateProfileStringA("SWAT", "Mods", "", buf, sizeof(buf), iniPath);
    for (char* tok = strtok(buf, ",;"); tok; tok = strtok(nullptr, ",;")) {
        char full[MAX_PATH];
        _snprintf(full, sizeof(full), "%sMods\\%s.zip", g_dir, tok);
        if (ArchiveHasFile(full, dat)) return true;
        _snprintf(full, sizeof(full), "%sMods\\%s\\%s", g_dir, tok, dat);
        if (GetFileAttributesA(full) != INVALID_FILE_ATTRIBUTES) return true;
    }
    return false;
}

// Is the menu file for this resolution actually readable?
static bool MenuArtAvailable(int w, int h) {
    if (w == 800) return true;   // menu.dat lives in swatdata.res
    return DatReachable(w == 1366 ? "m2nu.dat" : "m3nu.dat");
}

static bool ReadCfgRes(int* w, int* h) {
    char path[MAX_PATH];
    _snprintf(path, sizeof(path), "%sSwat.cfg", g_dir);
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    static char buf[65536];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    for (char* p = buf; *p; p++) {
        if (p != buf && p[-1] != '\n') continue;
        if (!strncmp(p, "res=", 4) && sscanf(p + 4, "%d %d", w, h) == 2) return true;
    }
    return false;
}

static void PatchMenuResolution() {
    const char* m = g_cfg.menuRes;
    int w = 0, h = 0;
    bool ssGame = !_stricmp(g_cfg.argScreenSize, "game");
    bool ssVanilla = ssGame || (g_cfg.argLR && ExeVariantTier() <= 0);   // plain game menus: vanilla immediates/name even on a variant exe
    if (!_stricmp(m, "game") || !m[0]) {
        Log("menu resolution: left to the game");
        if (ssVanilla) { w = 800; h = 600; }   // fall through to forced apply (vanilla name override below)
        else {
        // The engine sizes the main menu from swat.cfg res= but lays it out from the exe's
        // built-in immediates + menu file name, drawing sprites at their native size.
        // Mismatches break the layout (hi-res layouts/sprite textures overflowing an
        // 800x600 frame or vice versa). Game mode therefore makes the three agree:
        //   - res= != immediates: adopt res= when its art is reachable (patch the
        //     immediates/name to match), else restore res= to the exe's size;
        //   - res= == immediates == 800x600 but Last Resort art is mounted: the LR
        //     sprites are authored for the hi-res layouts, so use 1920x1080 menus
        //     (explicit MenuResolution=<size> always wins over this default).
        int cw = 0, ch = 0;
        if (!ReadCfgRes(&cw, &ch)) return;
        uint32_t iw = 0, ih = 0;
        bool haveImm = Bytes(SWAT_SITE_MENU_FALLBACK_W_INSTR, "\xb8", 1) && Bytes(SWAT_SITE_MENU_FALLBACK_H_INSTR, "\xb9", 1);
        if (haveImm) { iw = *(uint32_t*)SWAT_SITE_MENU_FALLBACK_W_VAL; ih = *(uint32_t*)SWAT_SITE_MENU_FALLBACK_H_VAL; }
        bool known = (cw == 800 && ch == 600) || (cw == 1366 && ch == 768) || (cw == 1920 && ch == 1080);
        int vt = ExeVariantTier();
        bool origExe = (vt <= 0);   // plain original / no-menu exe: QoL may drive the menu tier.
                                    // A hacked variant exe (800/1366/1920) already encodes the
                                    // launcher's choice - never fight it (its res= may be the
                                    // launcher's dim_3d, an arbitrary non-menu size).
        if (haveImm && ((int)iw != cw || (int)ih != ch)) {
            if (origExe && !ssGame && known && MenuArtAvailable(cw, ch)) {
                Log("menu resolution: adopting swat.cfg %dx%d (exe built-in is %ux%u, art reachable)", cw, ch, iw, ih);
                w = cw; h = ch;   // fall through to the forced apply below
            } else {
                // known menu size disagreeing with the immediates: restore res= to the exe's
                // size - but only on the plain original exe. With a hacked variant exe the
                // launcher owns res= (it writes the 3D resolution there by design).
                if (origExe && known && PatchCfgRes((int)iw, (int)ih)) Log("menu resolution: swat.cfg res %dx%d restored to the exe's %ux%u (art not reachable)", cw, ch, iw, ih);
                return;   // unknown cfg size (e.g. launcher dim_3d): leave res= alone
            }
        } else if (haveImm && iw == 800 && ih == 600 && origExe && !ssGame && MenuArtAvailable(1920, 1080)) {
            Log("menu resolution: Last Resort art reachable - using 1920x1080 menus in game mode (hi-res sprites overflow an 800x600 frame)");
            w = 1920; h = 1080;   // fall through to the forced apply below
        } else {
            if (!haveImm && (cw != 800 || ch != 600) && !MenuArtAvailable(cw, ch)) {
                if (PatchCfgRes(800, 600)) Log("menu resolution: swat.cfg res %dx%d restored to the game's 800x600 (art not reachable)", cw, ch);
            }
            return;
        }
        }
    } else if (sscanf(m, "%dx%d", &w, &h) != 2 || !((w == 800 && h == 600) || (w == 1366 && h == 768) || (w == 1920 && h == 1080))) {
        Log("MenuResolution=%s not understood (use game, 800x600, 1366x768 or 1920x1080)", m);
        return;
    }
    // m2nu/m3nu art ships with the Last Resort core mod (mounted via the Mods= list
    // in Swat.ini) or as a loose file; without it the engine would look for a menu
    // file that is not there and error out. Only patch when reachable.
    // Each hacked Last Resort variant exe loads its own tier's dat (verified: the 1366
    // variant's name globals hold "m2nu.dat"), and the dat's layout coords are literal for
    // that tier's background artwork (Metro photo sprite: 711,136 in M2NU.dat against the
    // 02.res monitor slot; 988,292 in M3NU.dat against the 1920 slot). Loading another
    // tier's dat draws every element at that tier's coordinates against this tier's
    // artwork - offset, duplicated-looking screens. The dat must match the tier.
    const char* tierDat = (w == 800) ? "m1nu.dat" : (w == 1366) ? "m2nu.dat" : "m3nu.dat";
    const char* dat = ssVanilla ? "menu.dat" : (w == 800 && !DatReachable("m1nu.dat")) ? "menu.dat" : tierDat;
    const char* resEntry = (w == 800) ? "./LastResort/01.res" : (w == 1366 ? "./LastResort/02.res" : "./LastResort/03.res");
    bool resExists = false;
    if (resEntry) {
        char path[MAX_PATH];
        strcpy(path, g_dir); strcat(path, resEntry + 2);
        resExists = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
    }
    bool pathsHasRes = false;
    if (w != 800) {
        if (!MenuArtAvailable(w, h)) {
            Log("menu resolution: %dx%d art (%s) not reachable (not in any mounted res/mod) - left unchanged", w, h, dat);
            // undoes a previous run's swat.cfg res= write: the engine sizes the main menu
            // from that line, so a stale high-res value crashes without the matching art
            if (PatchCfgRes(800, 600)) Log("menu resolution: swat.cfg res restored to the game's 800x600 (no high-res menu art)");
            return;
        }
        char iniPath[MAX_PATH];
        _snprintf(iniPath, sizeof(iniPath), "%sSwat.ini", g_dir);
        static char buf[8192];
        GetPrivateProfileStringA("SWAT", "paths", "", buf, sizeof(buf), iniPath);
        {   // is the configured res actually listed? (paths is rewritten only then)
            static char low[8192];
            lstrcpynA(low, buf, sizeof(low));
            CharLowerBuffA(low, (DWORD)strlen(low));
            char key[64];
            _snprintf(key, sizeof(key), "%s", resEntry ? resEntry + 2 : "");
            CharLowerBuffA(key, (DWORD)strlen(key));
            pathsHasRes = key[0] && strstr(low, key) != nullptr;
        }
    }
    if (!Bytes(SWAT_SITE_MENU_FALLBACK_W_INSTR, "\xb8", 1) || !Bytes(SWAT_SITE_MENU_FALLBACK_H_INSTR, "\xb9", 1) || !Bytes(SWAT_SITE_DEBRIEF_RES_H_INSTR, "\x68", 1) || !Bytes(SWAT_SITE_DEBRIEF_RES_W_INSTR, "\x68", 1)) {
        Log("menu resolution: this swat.exe build is not recognised - left unchanged");
        return;
    }
    uint32_t curW = *(uint32_t*)SWAT_SITE_MENU_FALLBACK_W_VAL, curH = *(uint32_t*)SWAT_SITE_MENU_FALLBACK_H_VAL;
    uint32_t curW2 = *(uint32_t*)SWAT_SITE_DEBRIEF_RES_W_VAL, curH2 = *(uint32_t*)SWAT_SITE_DEBRIEF_RES_H_VAL;
    auto known = [](uint32_t a, uint32_t b) { return (a == 800 && b == 600) || (a == 1366 && b == 768) || (a == 1920 && b == 1080); };
    if (!known(curW, curH) || !known(curW2, curH2)) {
        Log("menu resolution: unexpected current %ux%u / %ux%u - left unchanged", curW, curH, curW2, curH2);
        return;
    }
    static const char* names[] = {"menu.dat", "m1nu.dat", "m2nu.dat", "m3nu.dat"};
    auto isName = [&](uintptr_t a) {
        for (auto n : names) if (!_strnicmp((const char*)a, n, 9)) return true;
        return false;
    };
    if (!Readable((void*)SWAT_G_MENU_DAT_LOWER, 9) || !Readable((void*)SWAT_G_MENU_DAT_UPPER, 9) ||
        !isName(SWAT_G_MENU_DAT_LOWER) || !isName(SWAT_G_MENU_DAT_UPPER)) {
        Log("menu resolution: menu file name not recognised - left unchanged");
        return;
    }
    // Fallback globals the immediates feed at init (already set from the cfg by now
    // if this ran late; writing them keeps the main menu layout consistent).
    if (Readable((void*)SWAT_G_DISPLAY_W, 8)) {
        *(uint32_t*)SWAT_G_DISPLAY_W = (uint32_t)w;
        *(uint32_t*)SWAT_G_DISPLAY_H = (uint32_t)h;
    }
    char low[10], up[10];
    strcpy(low, dat); strcpy(up, dat);
    if (up[0] >= 'a' && up[0] <= 'z') up[0] -= 32;
    bool needImm = !((int)curW == w && (int)curH == h && (int)curW2 == w && (int)curH2 == h);
    bool needDat = _stricmp((const char*)SWAT_G_MENU_DAT_LOWER, low) || _stricmp((const char*)SWAT_G_MENU_DAT_UPPER, up);
    bool cfgChanged = PatchCfgRes(w, h);
    bool pathsChanged = (pathsHasRes && resExists) ? PatchSwatIniPaths(resEntry) : false;
    if (!needImm && !needDat && !cfgChanged && !pathsChanged) {
        Log("menu resolution: already %dx%d", w, h);
        return;
    }
    if (needImm) {
        uint32_t vw = (uint32_t)w, vh = (uint32_t)h;
        Patch(SWAT_SITE_MENU_FALLBACK_W_VAL, nullptr, &vw, 4);
        Patch(SWAT_SITE_MENU_FALLBACK_H_VAL, nullptr, &vh, 4);
        Patch(SWAT_SITE_DEBRIEF_RES_W_VAL, nullptr, &vw, 4);
        Patch(SWAT_SITE_DEBRIEF_RES_H_VAL, nullptr, &vh, 4);
    }
    if (needDat) {
        Patch(SWAT_G_MENU_DAT_LOWER, nullptr, low, 9);
        Patch(SWAT_G_MENU_DAT_UPPER, nullptr, up, 9);
    }
    Log("menu resolution: %ux%u -> %dx%d (%s)%s%s", curW, curH, w, h, dat,
        cfgChanged ? ", swat.cfg res updated" : "", pathsChanged ? ", Swat.ini paths updated" : "");
}

// Master-off safety: with QoL disabled nothing else runs the menu repair, and a stale
// high-res swat.cfg res= (from an earlier forced-menu run) against the vanilla exe's
// 800x600 menu name/immediates breaks the menus - restore 800x600 when the art for the
// configured size is not reachable (e.g. Last Resort just unmounted by the master switch).
void GameFixRepairMenuCfg() {
    int cw = 0, ch = 0;
    if (ReadCfgRes(&cw, &ch) && (cw != 800 || ch != 600) && !MenuArtAvailable(cw, ch)) {
        if (PatchCfgRes(800, 600)) Log("menu resolution: swat.cfg res %dx%d restored to the game's 800x600 (art not reachable)", cw, ch);
    }
}

// ---- forced mission resolution -----------------------------------------------------------------
typedef int(__thiscall* SetModeFn)(void* engine, int w, int h, int is3D, int flag);
static SetModeFn g_setMode;
static int g_forceW, g_forceH;
static int g_menuW, g_menuH;

static int __fastcall SetModeHook(void* engine, void*, int w, int h, int is3D, int flag) {
    int tw = 0, th = 0;
    const char* what = nullptr;
    if (is3D == 1 && g_forceW > 0) { tw = g_forceW; th = g_forceH; what = "mission resolution"; }
    else if (is3D == 0 && g_menuW > 0) { tw = g_menuW; th = g_menuH; what = "menu resolution"; }
    if (what) {
        if (tw != w || th != h) Log("%s: %dx%d instead of the game's %dx%d", what, tw, th, w, h);
        // the game falls back to these if the mode is refused
        int* fw = (int*)SWAT_G_DISPLAY_W; int* fh = (int*)SWAT_G_DISPLAY_H;
        int ow = *fw, oh = *fh;
        *fw = tw; *fh = th;
        int r = g_setMode(engine, tw, th, is3D, flag);
        *fw = ow; *fh = oh;
        return r;
    }
    return g_setMode(engine, w, h, is3D, flag);
}

static void HookSetMode() {
    const char* m = g_cfg.missionRes;
    int w = 0, h = 0;
    if (!_stricmp(m, "game") || !m[0]) {
        Log("mission resolution: left to the game");
    } else if (!_stricmp(m, "desktop")) {
        w = GetSystemMetrics(SM_CXSCREEN); h = GetSystemMetrics(SM_CYSCREEN);
        if (w > 2048 || h > 2048) { double s = 2048.0 / (w > h ? w : h); w = (int)(w * s); h = (int)(h * s); }
    } else if (sscanf(m, "%dx%d", &w, &h) != 2 || w < 640 || h < 480 || w > 2048 || h > 2048) {
        Log("MissionResolution=%s not understood (use desktop, game, or e.g. 1920x1080; at most 2048 each way)", m);
        w = 0;
    }
    g_forceW = w; g_forceH = h;
    // Menu modes arrive with whatever swat.cfg's display_mode says; force them too
    // when a menu resolution is configured (the immediates patch alone only sets
    // the fallback values the engine uses when a mode is refused).
    int mw = 0, mh = 0;
    const char* mr = g_cfg.menuRes;
    if (_stricmp(mr, "game") && mr[0]) {
        if (sscanf(mr, "%dx%d", &mw, &mh) != 2 ||
            !((mw == 800 && mh == 600) || (mw == 1366 && mh == 768) || (mw == 1920 && mh == 1080))) {
            Log("MenuResolution=%s not understood (use game, 800x600, 1366x768 or 1920x1080)", mr);
            mw = 0;
        }
        if (mw && !MenuArtAvailable(mw, mh)) {   // same reachability rule as the name/immediate patch
            Log("menu resolution: %dx%d art not reachable - menu modes left to the game", mw, mh);
            mw = 0; mh = 0;
        }
    }
    g_menuW = mw; g_menuH = mh;
    if (!g_forceW && !g_menuW) return;
    uintptr_t slot = SWAT_SITE_SETMODE_SLOT;
    if (!Readable((void*)slot, 4) || *(uintptr_t*)slot != SWAT_FN_SET_MODE) { Log("mission resolution: this swat.exe build is not recognised - left to the game"); return; }
    g_setMode = (SetModeFn)SWAT_FN_SET_MODE;
    void* hook = (void*)SetModeHook;
    Patch(slot, nullptr, &hook, 4);
    if (g_forceW) {
        if (!_stricmp(m, "desktop")) Log("mission resolution: desktop size (%dx%d)", g_forceW, g_forceH);
        else Log("mission resolution: %dx%d", g_forceW, g_forceH);
    }
    if (g_menuW) Log("menu resolution: forced %dx%d for menu modes", g_menuW, g_menuH);
}

// ---- field of view ----------------------------------------------------------------------------
// The camera setup calls FUN_00579030(camera, a, b, verticalFov). The game's own vertical field
// of view is 60 degrees; zoomed views (scopes, Optiwand) pass less. We scale all of them by the same
// factor, so the chosen horizontal field of view applies to the normal view and zoom keeps working.
static float ScaleFov(float vfov) {
    int fov = g_cfg.fov;
    if (fov > 0) {
        uint8_t* engine = Readable((void*)SWAT_G_ENGINE_HEAD_DATA, 4) ? *(uint8_t**)SWAT_G_ENGINE_HEAD_DATA : nullptr;
        int sw = 4, sh = 3;
        if (Readable(engine, 0x228)) { sw = *(int*)(engine + 0x220); sh = *(int*)(engine + 0x224); }
        if (sw > 0 && sh > 0) {
            double h = fov < 40 ? 40 : fov > 150 ? 150 : fov;
            double halfV = atan(tan(h * 3.14159265358979 / 360.0) * sh / sw);
            double k = tan(halfV) / 0.5773502691896251;           // relative to tan(30 degrees)
            vfov = (float)(2.0 * atan(k * tan(vfov * 0.5)));
        }
    }
    return vfov;
}
static int __fastcall CamSetThunk(void* cam, void*, float a, float b, float vfov) {
    typedef int(__thiscall * Fn)(void*, float, float, float);
    return ((Fn)SWAT_FN_CAMERA_SET_PROJECTION)(cam, a, b, ScaleFov(vfov));
}
// FUN_00578aa0(camera, zoom) sets the field of view again to 60 / zoom degrees, which undid the
// setting above in missions. Replaced whole; it returns early when nothing changed, as the game's does.
static void __fastcall CamZoomThunk(void* cam, void*, float zoom) {
    float* cur = (float*)((uint8_t*)cam + 0x8c);
    float v = ScaleFov(60.0f / zoom * 0.017453292f);
    if (v == *cur) return;
    *cur = v;
    ((void(__thiscall*)(void*))SWAT_FN_MATH_578BF0)(cam);
}
static void InstallFovPatch() {
    static const uint8_t call[5] = {0xe8, 0x84, 0xe3, 0x01, 0x00};
    if (!Bytes(SWAT_SITE_FOV_CALL, call, 5)) { Log("FieldOfView: this swat.exe build is not recognised - FOV unchanged"); return; }
    int32_t rel = (int32_t)((uintptr_t)CamSetThunk - (SWAT_SITE_FOV_CALL + 5));
    Patch(SWAT_SITE_FOV_REL32, nullptr, &rel, 4);
    static const uint8_t zoom[2] = {0xd9, 0x05};
    if (Readable((void*)SWAT_FN_RPM_578AA0, 2) && Bytes(SWAT_FN_RPM_578AA0, zoom, 2)) {
        uint8_t jmp[5] = {0xe9};
        rel = (int32_t)((uintptr_t)CamZoomThunk - (SWAT_FN_RPM_578AA0 + 5));
        memcpy(jmp + 1, &rel, 4);
        Patch(SWAT_FN_RPM_578AA0, nullptr, jmp, 5);
    } else Log("FieldOfView: zoom function not recognised - the setting may not hold in missions");
    if (g_cfg.fov > 0) Log("FieldOfView set to %d degrees (horizontal)", g_cfg.fov);
}

// ---- movie player: no error box for the time-format call --------------------------------------
// (Moved to the renderer in phase 2 — api.cpp's RendererInstallMovieFix — so the game
// still starts its movies with no ASI present. The transcoded-movie proxy itself also
// lives in the renderer now: movieproxy.cpp.)

// (Surface32Bit was removed 2026-12-20: 32-bit display surfaces are not viable -
// see notes/re/renderer/16bit-color-sites.md. Patch16BitCheck went with it.)

// ---- lightmap32: dword page writes in FUN_0057f910's converter loop --------------------------
// The main sample->page loop (entry SWAT_SITE_LM32_LOOP_ENTRY) packs 565 ushorts at 2-byte stride using engine
// format globals. With Lightmap32Bit on, page surfaces are flipped to 8888 at their first
// stage-1 bind (frontend SetTexture, converting existing data); cave2 then decides per
// conversion - by searching the lock base in the frontend's g_lm32Bases registry -
// and sets g_lm32DstOn, which cave1 tests. Per-surface: a
// global flag would dword-write into still-565 pages built before their first bind.
// otherwise it replicates the overwritten `movzx dx,byte[esi+1]` and jumps to SWAT_SITE_LM32_RESUME,
// so unflipped surfaces still get correct 565 data. Only the loop-top instruction at
// SWAT_SITE_LM32_PATCH1 (5 bytes) is patched - `mov ebp,edx` at SWAT_SITE_LM32_LOOP_ENTRY stays intact, because the
// original loop's back-edge (jne SWAT_SITE_LM32_BACKEDGE -> SWAT_SITE_LM32_PATCH1) re-enters the cave every iteration
// on the fallback path (patching at SWAT_SITE_LM32_LOOP_ENTRY instead crashed there - v6). Row stride is
// handled by doubling ebp in the cave so the original
// lea at SWAT_SITE_LM32_LEA_NOTE ([edi+ebp*2]) advances 4 bytes/texel; that lea is NOT patched.
// (v4 crashed after row 1: its lea SIB byte made edi=ebp*5. v5 doubles ebp instead.)
// The alternate loop at SWAT_SITE_LM32_ALT_LOOP (engine+0x388 mode) is
// left alone - unused on the HW path.
// The registry itself lives in the renderer's frontend.cpp; PatchLightmap32
// resolves its addresses through the renderer API (v4) at patch time.
static uint32_t g_lm32BasesAddr, g_lm32CountAddr, g_lm32DstOnAddr;
static const uint8_t lmOrigEntry[5] = {0x66, 0x0f, 0xb6, 0x56, 0x01}; // movzx dx,byte[esi+1]
static const uint8_t lmOrigLea[8] = {0x8d, 0x3c, 0x50, 0xa1, 0x48, 0x04, 0x6b, 0x00};
static uint8_t lmPatch1[5], lmPatch2[8];
static bool lmPatched = false, lmBuilt = false;
void GameFixLightmap32Set(bool on) {
    if (on == lmPatched) return;
    if (on) {
        if (!lmBuilt) return;
        if (Patch(SWAT_SITE_LM32_PATCH1, lmOrigEntry, lmPatch1, 5) && Patch(SWAT_SITE_LM32_DST_LEA, lmOrigLea, lmPatch2, 8)) {
            lmPatched = true;
            Log("lightmap32: converter cave patches restored");
        } else Log("lightmap32: re-enable patch failed");
    } else {
        if (Patch(SWAT_SITE_LM32_PATCH1, lmPatch1, lmOrigEntry, 5) && Patch(SWAT_SITE_LM32_DST_LEA, lmPatch2, lmOrigLea, 8)) {
            lmPatched = false;
            Log("lightmap32: temporarily disabled (original converter restored)");
        } else Log("lightmap32: disable patch failed");
    }
}
static void PatchLightmap32() {
    if (!Bytes(SWAT_SITE_LM32_PATCH1, lmOrigEntry, 5)) {
        Log("lightmap32: this swat.exe build is not recognised - left unchanged");
        return;
    }
    if (!g_qolApi) { Log("lightmap32: renderer API unavailable - left unchanged"); return; }
    g_lm32BasesAddr = g_qolApi->lm32BasesAddr();
    g_lm32CountAddr = g_qolApi->lm32CountAddr();
    g_lm32DstOnAddr = g_qolApi->lm32DstOnAddr();
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("lightmap32: code cave allocation failed"); return; }
    uint8_t code[64] = {
        0x80, 0x3d, 0, 0, 0, 0, 0x00,       // 0: cmp byte [g_lm32DstOn],0 (addr filled below)
        0x75, 0x0a,                         // 7: jne dwordloop (+10 -> 19)
        0x66, 0x0f, 0xb6, 0x56, 0x01,       // 9: movzx dx,byte[esi+1] (overwritten original)
        0xe9, 0, 0, 0, 0,                   // 14: jmp SWAT_SITE_LM32_RESUME (rel32 below)
        0x0f, 0xb6, 0x16,                   // 19: dwordloop: movzx edx,byte[esi]
        0xc1, 0xe2, 0x10,                   // shl edx,16
        0x0f, 0xb6, 0x5e, 0x01,             // movzx ebx,byte[esi+1]
        0xc1, 0xe3, 0x08,                   // shl ebx,8
        0x09, 0xda,                         // or edx,ebx
        0x0f, 0xb6, 0x5e, 0x02,             // movzx ebx,byte[esi+2]
        0x09, 0xda,                         // or edx,ebx
        0x89, 0x17,                         // mov [edi],edx
        0x83, 0xc7, 0x04,                   // add edi,4
        0x83, 0xc6, 0x03,                   // add esi,3
        0x4d,                               // dec ebp
        0x75, 0xe0,                         // jne dwordloop (-32)
        0x8b, 0x6c, 0x24, 0x14,             // 51: rowend: mov ebp,[esp+0x14] (stride texels)
        0x01, 0xed, 0x90, 0x90,             // add ebp,ebp; nop; nop (orig lea [edi+ebp*2] then = *4)
        0xe9, 0, 0, 0, 0};                  // jmp SWAT_SITE_LM32_ROWEND (rel32 below)
    memcpy(cave, code, sizeof(code));
    *(uint32_t*)(cave + 2) = g_lm32DstOnAddr;
    *(int32_t*)(cave + 15) = (int32_t)(SWAT_SITE_LM32_RESUME - (intptr_t)(cave + 19));
    *(int32_t*)(cave + 60) = (int32_t)(SWAT_SITE_LM32_ROWEND - (intptr_t)(cave + 64));
    FlushInstructionCache(GetCurrentProcess(), cave, sizeof(code));
    uint8_t patch[5];
    patch[0] = 0xe9;
    *(int32_t*)(patch + 1) = (int32_t)((intptr_t)cave - (SWAT_SITE_LM32_PATCH1 + 5));
    if (!Patch(SWAT_SITE_LM32_PATCH1, lmOrigEntry, patch, 5)) { Log("lightmap32: entry patch failed"); return; }
    // dst pointer lea: edi = lockBase + pos*2 (565) must become pos*4 on flipped surfaces,
    // and it is computed BEFORE the loop. Per-surface decision: search the lock base (eax)
    // in the frontend g_lm32Bases registry (nested wrapper locks bypass Surface::Lock, so a
    // published-from-Lock value went stale and flipped pages got 565 fallback writes);
    // set g_lm32DstOn for cave1, take lea *4 or the original *2. The overwritten
    // mov eax,[globals] is replicated on the join path.
    if (!Bytes(SWAT_SITE_LM32_DST_LEA, lmOrigLea, 8)) { Log("lightmap32: dst lea not recognised - left unchanged"); return; }
    uint8_t* cave2 = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave2) { Log("lightmap32: code cave allocation failed"); return; }
    uint8_t code2[65] = {
        0x89, 0xc7,                         // 0: mov edi,eax (keep lock base; edi is dst, set below)
        0x31, 0xdb,                         // 2: xor ebx,ebx (index; ebx dead past the bp load above)
        0x3b, 0x1d, 0, 0, 0, 0,             // 4: L: cmp ebx,[g_lm32Count] (addr at +6)
        0x73, 0x1f,                         // 10: jae origpath (+31 -> 43)
        0x8b, 0x04, 0x9d, 0, 0, 0, 0,       // 12: mov eax,[g_lm32Bases+ebx*4] (addr at +15)
        0x39, 0xf8,                         // 19: cmp eax,edi
        0x74, 0x03,                         // 21: je dwordpath (+3 -> 26)
        0x43,                               // 23: inc ebx
        0xeb, 0xea,                         // 24: jmp L (-22 -> 4)
        0xc6, 0x05, 0, 0, 0, 0, 0x01,       // 26: dwordpath: mov byte [g_lm32DstOn],1 (addr at +28)
        0x89, 0xf8,                         // 33: mov eax,edi
        0x8d, 0x3c, 0x90,                   // 35: lea edi,[eax+edx*4]
        0xe9, 0x0c, 0, 0, 0,                // 38: jmp join (+12 -> 55)
        0xc6, 0x05, 0, 0, 0, 0, 0x00,       // 43: origpath: mov byte [g_lm32DstOn],0 (addr at +45)
        0x89, 0xf8,                         // 50: mov eax,edi
        0x8d, 0x3c, 0x50,                   // 52: lea edi,[eax+edx*2]
        0xa1, 0x48, 0x04, 0x6b, 0x00,       // 55: join: mov eax,[SWAT_G_PENGINE]
        0xe9, 0, 0, 0, 0};                  // 60: jmp SWAT_SITE_LM32_JOIN (rel32 below)
    memcpy(cave2, code2, sizeof(code2));
    *(uint32_t*)(cave2 + 6) = g_lm32CountAddr;
    *(uint32_t*)(cave2 + 15) = g_lm32BasesAddr;
    *(uint32_t*)(cave2 + 28) = g_lm32DstOnAddr;
    *(uint32_t*)(cave2 + 45) = g_lm32DstOnAddr;
    *(int32_t*)(cave2 + 61) = (int32_t)(SWAT_SITE_LM32_JOIN - (intptr_t)(cave2 + 65));
    FlushInstructionCache(GetCurrentProcess(), cave2, sizeof(code2));
    uint8_t patch2[8];
    patch2[0] = 0xe9;
    *(int32_t*)(patch2 + 1) = (int32_t)((intptr_t)cave2 - (SWAT_SITE_LM32_DST_LEA + 5));
    patch2[5] = patch2[6] = patch2[7] = 0x90;
    if (!Patch(SWAT_SITE_LM32_DST_LEA, lmOrigLea, patch2, 8)) { Log("lightmap32: dst lea patch failed"); return; }
    memcpy(lmPatch1, patch, 5);
    memcpy(lmPatch2, patch2, 8);
    lmPatched = true;
    lmBuilt = true;
    Log("lightmap32: page converter loop patched to conditional 8888 dword writes (experimental)");
}

// ---- texture32: 8888 writes in the exe's CPU texture converters (entry detours) ----------------
// The five locked-copy converters pack texels as ushorts through the engine format globals:
// 0x584200 BMP24-A, 0x584320 BMP8-A, 0x584530 TGA32, 0x585240 BMP24-B, 0x585360 BMP8-B; the
// class-B mip generator (slot +0x38) box-filters ushorts the same way.
// With Texture32Bit on, the frontend creates diffuse texture surfaces as 8888 and registers
// their bases (g_tex32Bases). Each converter entry is detoured to a replacement below: it
// locks the surface, dword-writes 8888 texels when the lock base is registered, and otherwise
// falls back to a trampoline holding the original prologue (byte-identical 565 behaviour).
// Lightmap pages are never forced 8888 (the frontend skips 128x128) - the cave above handles
// them. The game's mip generation still assumes 16-bit; the frontend does not force textures
// in lowres/mip mode (engine+0x39c). See notes/re/renderer/16bit-color-sites.md.
typedef void* (__thiscall *Tex32LockFn)(void*);
typedef void (__thiscall *Tex32UnlockFn)(void*);
typedef void (__thiscall *Tex32DimsFn)(void*, uint32_t*, uint32_t*, uint32_t*);
typedef void (__thiscall *Tex32BmpFn)(void*, const uint8_t*, const uint8_t*);
typedef void (__thiscall *Tex32TgaFn)(void*, const uint8_t*, int, int);
static uint32_t g_tex32BasesAddr, g_tex32CountAddr;
static void* g_tex32Orig[6];   // trampolines: 0 BMP24-A, 1 BMP8-A, 2 TGA32, 3 BMP24-B, 4 BMP8-B, 5 mip generation

static bool Tex32Registered(const void* bits) {
    if (!g_tex32BasesAddr || !bits) return false;
    const uint32_t* bases = (const uint32_t*)g_tex32BasesAddr;
    uint32_t n = *(const uint32_t*)g_tex32CountAddr;
    uint32_t b = (uint32_t)(uintptr_t)bits;
    for (uint32_t i = 0; i < n; i++)
        if (bases[i] == b) return true;
    return false;
}

static uint8_t* Tex32Lock(void* self) {
    return (uint8_t*)((Tex32LockFn)(uintptr_t)SWAT_FN_SURFACE_LOCK_56B160)(self);
}

static void Tex32Unlock(void* self) {
    ((Tex32UnlockFn)(uintptr_t)SWAT_FN_SURFACE_UNLOCK_56B1C0)(self);
}

static uint32_t (*g_menu32Flip)(uint32_t);   // renderer API v7: flip surface to 8888, returns new base or 0
static void Tex32ResolveMenuFlip() {
    if (!g_menu32Flip && g_qolApi && g_qolApi->version >= 7)
        g_menu32Flip = (uint32_t (*)(uint32_t))(uintptr_t)g_qolApi->menu32Flip;
}
static bool Tex32IsSprite(const void* obj) { return obj && *(void***)obj == (void*)SWAT_VT_SPRITE; }
// Menu art only: while a mission (or its loading world) is active the engine's
// world/server pointers at +0x4d4/+0x4d8 are set, and sprites there are also
// written by the font and HUD paths (which assume 565) - flipping them crashed.
static bool Menu32Allowed() {
    uint8_t* eng = Readable((void*)SWAT_G_ENGINE, 4) ? *(uint8_t**)SWAT_G_ENGINE : nullptr;
    return !(eng && Readable(eng + 0x4d4, 8) && (*(uint8_t**)(eng + 0x4d4) || *(uint8_t**)(eng + 0x4d8)));
}

static void Tex32BmpConvert(void* self, const uint8_t* data, const uint8_t* hdr, bool palette, Tex32BmpFn orig) {
    uint8_t* bits = Tex32Lock(self);
    if (!Tex32Registered(bits)) { Tex32Unlock(self); orig(self, data, hdr); return; }
    uint32_t sw, sh, pitch;
    ((Tex32DimsFn)(uintptr_t)SWAT_FN_GET_DIMS_56B120)(self, &sw, &sh, &pitch);
    {   // which converter handles which surface (once per kind+size)
        static uint32_t seen[32]; static int nSeen;
        uint32_t sig = (sw << 16) ^ sh ^ (palette ? 0x80000000u : 0);
        bool dup = false;
        for (int q = 0; q < nSeen; q++) if (seen[q] == sig) { dup = true; break; }
        if (!dup && nSeen < 32) {
            seen[nSeen++] = sig;
            Log("tex32 conv: %s %ux%u", palette ? "bmp8" : "bmp24", sw, sh);
        }
    }
    int width = *(const int32_t*)(hdr + 4);
    int height = *(const int32_t*)(hdr + 8);
    uint32_t rowBytes = (((uint32_t)*(const uint16_t*)(hdr + 14) * (uint32_t)width + 31) >> 3) & ~3u;
    uint32_t colors = palette ? *(const uint32_t*)(hdr + 0x20) : 0;
    if (palette && !colors) colors = 256;
    // A palette can carry alpha in its reserved 4th byte (sprite shadows); only use
    // it when the file actually has any, otherwise everything would turn invisible.
    bool palAlpha = false;
    if (palette) for (uint32_t i = 0; i < colors; i++) if (data[i * 4 + 3]) { palAlpha = true; break; }
    for (int y = 0; y < height; y++) {
        // BMP rows are stored bottom-up; palette (8-bit) follows the header at data+colors*4.
        const uint8_t* src = data + (palette ? (size_t)colors * 4 : 0) + (size_t)(height - 1 - y) * rowBytes;
        uint32_t* dst = (uint32_t*)(bits + (size_t)y * pitch);
        for (int x = 0; x < width; x++) {
            const uint8_t* p = palette ? data + (size_t)src[x] * 4   // palette entry: B,G,R,A
                                       : src + (size_t)x * 3;        // BMP pixel: B,G,R
            uint32_t a = palette ? (palAlpha ? (uint32_t)p[3] : 0xffu) : 0xffu;
            dst[x] = (a << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
        }
    }
    Tex32Unlock(self);
}
static void __thiscall Tex32ConvBmp24A(void* self, const uint8_t* d, const uint8_t* h) { Tex32BmpConvert(self, d, h, false, (Tex32BmpFn)g_tex32Orig[0]); }
static void __thiscall Tex32ConvBmp8A(void* self, const uint8_t* d, const uint8_t* h) { Tex32BmpConvert(self, d, h, true, (Tex32BmpFn)g_tex32Orig[1]); }
static void __thiscall Tex32ConvBmp24B(void* self, const uint8_t* d, const uint8_t* h) { Tex32BmpConvert(self, d, h, false, (Tex32BmpFn)g_tex32Orig[3]); }
static void __thiscall Tex32ConvBmp8B(void* self, const uint8_t* d, const uint8_t* h) { Tex32BmpConvert(self, d, h, true, (Tex32BmpFn)g_tex32Orig[4]); }

static void __thiscall Tex32ConvTga32(void* self, const uint8_t* src, int w, int h) {
    uint8_t* bits = Tex32Lock(self);
    bool flipped = false, locked = true;
    if (!Tex32Registered(bits)) {
        uint32_t nb = 0;
        if (g_cfg.menu32 && g_menu32Flip && Tex32IsSprite(self) && Menu32Allowed()) {
            Tex32Unlock(self); locked = false;
            nb = g_menu32Flip((uint32_t)(uintptr_t)bits);
            if (nb) { bits = Tex32Lock(self); locked = true; flipped = true; }
        }
        if (!locked || !Tex32Registered(bits)) {
            if (locked) Tex32Unlock(self);
            ((Tex32TgaFn)g_tex32Orig[2])(self, src, w, h);
            return;
        }
    }
    uint32_t sw, sh, pitch;
    ((Tex32DimsFn)(uintptr_t)SWAT_FN_GET_DIMS_56B120)(self, &sw, &sh, &pitch);
    {   // which converter handles which surface (once per size)
        static uint32_t seen[32]; static int nSeen;
        uint32_t sig = (sw << 16) ^ sh;
        bool dup = false;
        for (int q = 0; q < nSeen; q++) if (seen[q] == sig) { dup = true; break; }
        if (!dup && nSeen < 32) { seen[nSeen++] = sig; Log("tex32 conv: tga %ux%u", sw, sh); }
    }
    if (flipped) pitch = (uint32_t)w * 4;   // wrapper pitch is stale 565 after a flip
    for (int y = 0; y < h; y++) {
        const uint32_t* s = (const uint32_t*)(src + (size_t)y * w * 4);   // TGA row (bottom-up): B,G,R,A
        uint32_t* d = (uint32_t*)(bits + (size_t)(h - 1 - y) * pitch);
        // Keep the TGA alpha: 32-bit sprites (shadows, glows) rely on it.
        for (int x = 0; x < w; x++) d[x] = s[x];
    }
    Tex32Unlock(self);
}

// Mip generation (class-B slot +0x38): 2x2 box filter with ushort reads/writes through the
// format globals. Replaced format-aware: mip levels are separate surfaces, forced
// independently (a 256x256 level's 128x128 mip stays 16-bit while its parent is 8888), so
// read/write formats are decided per surface from the registry. Small sources keep the
// original Create+Blt path (the frontend's Blt converts formats).
typedef void (__thiscall *Tex32MipFn)(void*, void*);
static int Tex32MaskPos(uint32_t m) { int s = 0; while (m && !(m & 1)) { m >>= 1; s++; } return s; }
static int Tex32MaskBits(uint32_t m) { while (m && !(m & 1)) m >>= 1; int s = 0; while (m & 1) { m >>= 1; s++; } return s; }
static uint32_t Tex32Expand(uint32_t v, int bits) {
    if (!bits) return 255;
    if (bits >= 8) return v >> (bits - 8);
    uint32_t r = v << (8 - bits);
    for (int b = bits; b < 8; b += bits) r |= r >> bits;
    return r & 255;
}
static void __thiscall Tex32ConvMipGen(void* self, void* srcObj) {
    uint32_t sw, sh, spitch;
    ((Tex32DimsFn)(uintptr_t)SWAT_FN_GET_DIMS_56B120)(srcObj, &sw, &sh, &spitch);
    if (sw < 16) { ((Tex32MipFn)g_tex32Orig[5])(self, srcObj); return; }   // original Create+Blt path
    uint8_t* pe = *(uint8_t**)SWAT_G_PENGINE;
    uint32_t mr = *(uint32_t*)(pe + 0x14), mb = *(uint32_t*)(pe + 0x18), mg = *(uint32_t*)(pe + 0x1c);
    int shR = *(int*)(pe + 0x20) & 31, shB = *(int*)(pe + 0x24) & 31, shG = *(int*)(pe + 0x28) & 31;
    typedef void (__thiscall *Tex32SlotFn)(void*);
    ((Tex32SlotFn)(*(void***)self)[10])(self);   // release any existing dest surface (slot +0x28)
    int flag = (*(const uint8_t*)((const uint8_t*)srcObj + 0x16) & 8) >> 3;
    typedef void (__thiscall *Tex32CreateFn)(void*, int, int, int);
    ((Tex32CreateFn)(*(void***)self)[11])(self, (int)(sw / 2), (int)(sh / 2), flag);   // slot +0x2c
    uint8_t* srcBits = Tex32Lock(srcObj);
    uint8_t* dstBits = Tex32Lock(self);
    bool src32 = Tex32Registered(srcBits), dst32 = Tex32Registered(dstBits);
    // Unregistered sources keep their class format: class B is 565 (display globals),
    // class A is ARGB4444 (texture globals). The vtable tells them apart.
    bool src4444 = !src32 && *(void***)srcObj == (void*)SWAT_VT_TEXBITMAP_4444;
    uint32_t dw, dh, dpitch;
    ((Tex32DimsFn)(uintptr_t)SWAT_FN_GET_DIMS_56B120)(self, &dw, &dh, &dpitch);
    int sbpp = src32 ? 4 : 2, dbpp = dst32 ? 4 : 2;
    for (uint32_t y = 0; y < dh; y++) {
        for (uint32_t x = 0; x < dw; x++) {
            int r = 0, g = 0, b = 0;
            for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 2; dx++) {
                const uint8_t* p = srcBits + (size_t)(2 * y + dy) * spitch + (size_t)(2 * x + dx) * sbpp;
                if (src32) {
                    uint32_t v = *(const uint32_t*)p;
                    r += (v >> 16) & 255; g += (v >> 8) & 255; b += v & 255;
                } else if (src4444) {
                    uint32_t v = *(const uint16_t*)p;
                    r += ((v >> 8) & 15) * 17; g += ((v >> 4) & 15) * 17; b += (v & 15) * 17;
                } else {
                    uint32_t v = *(const uint16_t*)p;
                    r += (int)Tex32Expand((v & mr) >> Tex32MaskPos(mr), Tex32MaskBits(mr));
                    g += (int)Tex32Expand((v & mg) >> Tex32MaskPos(mg), Tex32MaskBits(mg));
                    b += (int)Tex32Expand((v & mb) >> Tex32MaskPos(mb), Tex32MaskBits(mb));
                }
            }
            uint8_t* d = dstBits + (size_t)y * dpitch + (size_t)x * dbpp;
            if (dst32) *(uint32_t*)d = 0xff000000u | ((uint32_t)(r >> 2) << 16) | ((uint32_t)(g >> 2) << 8) | (uint32_t)(b >> 2);
            else *(uint16_t*)d = (uint16_t)(((r >> 2) << shR & (int)mr) | ((g >> 2) << shG & (int)mg) | ((b >> 2) >> shB & (int)mb));
        }
    }
    Tex32Unlock(srcObj);
    Tex32Unlock(self);
}

struct Tex32ConvInfo { uintptr_t addr; const char* name; uint8_t orig[8]; int len; void* repl; int slot; };
static void PatchTexture32() {
    if (!g_qolApi || g_qolApi->version < 6) { Log("texture32: renderer API v6 unavailable - texture converters left unchanged"); return; }
    g_tex32BasesAddr = g_qolApi->tex32BasesAddr();
    g_tex32CountAddr = g_qolApi->tex32CountAddr();
    Tex32ResolveMenuFlip();   // for the TGA sprite flip below (Menu32Bit)
    static const Tex32ConvInfo convs[] = {
        {SWAT_SITE_TEX32_BMP24_A, "BMP 24-bit converter (class A)", {0x83, 0xec, 0x1c, 0x53, 0x8b, 0x5c, 0x24, 0x28}, 8, (void*)Tex32ConvBmp24A, 0},
        {SWAT_SITE_TEX32_BMP8_A, "BMP 8-bit converter (class A)", {0x83, 0xec, 0x24, 0x53, 0x8b, 0x5c, 0x24, 0x30}, 8, (void*)Tex32ConvBmp8A, 1},
        {SWAT_SITE_TEX32_TGA32, "TGA 32-bit converter", {0x6a, 0xff, 0x68, 0xc8, 0x03, 0x65, 0x00, 0x00}, 7, (void*)Tex32ConvTga32, 2},
        {SWAT_SITE_TEX32_BMP24_B, "BMP 24-bit converter (class B)", {0x83, 0xec, 0x1c, 0x53, 0x55, 0x56, 0x57, 0x00}, 7, (void*)Tex32ConvBmp24B, 3},
        {SWAT_SITE_TEX32_BMP8_B, "BMP 8-bit converter (class B)", {0x83, 0xec, 0x24, 0x53, 0x8b, 0x5c, 0x24, 0x30}, 8, (void*)Tex32ConvBmp8B, 4},
        {SWAT_SITE_TEX32_MIPGEN, "mip generation (class B)", {0x83, 0xec, 0x3c, 0x53, 0x56, 0x00, 0x00, 0x00}, 5, (void*)Tex32ConvMipGen, 5},
    };
    int ok = 0;
    for (const Tex32ConvInfo& c : convs) {
        if (!Bytes(c.addr, c.orig, c.len)) { Log("texture32: %s entry bytes not recognised - left unchanged", c.name); continue; }
        uint8_t* tramp = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!tramp) { Log("texture32: trampoline allocation failed"); continue; }
        memcpy(tramp, c.orig, c.len);
        tramp[c.len] = 0xe9;
        *(int32_t*)(tramp + c.len + 1) = (int32_t)((c.addr + c.len) - (uintptr_t)(tramp + c.len + 5));
        FlushInstructionCache(GetCurrentProcess(), tramp, c.len + 5);
        uint8_t patch[8] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
        *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)c.repl - (c.addr + 5));
        g_tex32Orig[c.slot] = tramp;
        if (Patch(c.addr, c.orig, patch, c.len)) ok++;
        else Log("texture32: %s detour failed", c.name);
    }
    if (ok) Log("texture32: %d of 6 texture sites patched for 8888 writes (experimental)", ok);
}

// ---- menu32: 8888 sprite surfaces via the sprite BMP loaders -----------------------------------
// Sprite objects (SWAT_VT_SPRITE) load menu/briefing bitmaps through their own converter
// copies (0x586440 BMP24, 0x5865d0 BMP8; dispatcher 0x586360) that pack 565 ushorts through
// the display globals and set the magenta colour key when the first texel is magenta. With
// Menu32Bit on, the replacements flip the surface to 8888 in the frontend first (menu32Flip
// API), dword-write, replicate the magenta detection on the source pixel, and set the key
// through the same vtable slot (the frontend translates 0xf800f8 to 8888 magenta). Display
// surfaces stay 565. Fonts are untouched (their packer never goes through these loaders).
typedef void (__thiscall *Menu32ConvFn)(void*, const uint8_t*, const uint8_t*);
static void* g_menu32Orig[2];   // trampolines: 0 BMP24, 1 BMP8

static void Menu32BmpConvert(void* self, const uint8_t* data, const uint8_t* hdr, bool palette, Menu32ConvFn orig) {
    uint8_t* bits = Tex32Lock(self);
    bool locked = true;
    if (!Tex32Registered(bits) && g_cfg.menu32 && g_menu32Flip && Menu32Allowed()
        && *(const int32_t*)(hdr + 4) >= 128 && *(const int32_t*)(hdr + 8) >= 128) {   // large art only: text strips stay 565
        Tex32Unlock(self); locked = false;
        uint32_t nb = g_menu32Flip((uint32_t)(uintptr_t)bits);
        if (nb) { bits = Tex32Lock(self); locked = true; }
    }
    if (!Tex32Registered(bits)) {
        if (locked) Tex32Unlock(self);
        orig(self, data, hdr);
        return;
    }
    // the wrapper's cached dims/pitch came from the 16-bit surface: keep them consistent
    int width = *(const int32_t*)(hdr + 4);
    int height = *(const int32_t*)(hdr + 8);
    *(uint16_t*)((uint8_t*)self + 0x14) = (uint16_t)(width * 4);
    *(uint16_t*)((uint8_t*)self + 0x16) &= 0xfffe;   // sprite loaders clear their colour-key flag
    uint32_t rowBytes = (((uint32_t)*(const uint16_t*)(hdr + 14) * (uint32_t)width + 31) >> 3) & ~3u;
    uint32_t colors = palette ? *(const uint32_t*)(hdr + 0x20) : 0;
    if (palette && !colors) colors = 256;
    uint8_t* pe = *(uint8_t**)SWAT_G_PENGINE;
    uint32_t mr = *(uint32_t*)(pe + 0x14), mb = *(uint32_t*)(pe + 0x18), mg = *(uint32_t*)(pe + 0x1c);
    int shR = *(int*)(pe + 0x20) & 31, shB = *(int*)(pe + 0x24) & 31, shG = *(int*)(pe + 0x28) & 31;
    bool isMagenta = false;
    if (width > 0 && height > 0) {
        const uint8_t* fp = palette
            ? data + (size_t)data[(size_t)colors * 4 + (size_t)(height - 1) * rowBytes] * 4
            : data + (size_t)(height - 1) * rowBytes;
        uint32_t firstPack = ((uint32_t)(fp[2] << shR) & mr) | ((uint32_t)(fp[1] << shG) & mg) | ((uint32_t)(fp[0] >> shB) & mb);
        uint32_t magentaPack = ((0xf8u << shR) & mr) | ((0xf8u >> shB) & mb);
        isMagenta = (uint16_t)firstPack == (uint16_t)magentaPack;
    }
    uint32_t dstPitch = (uint32_t)width * 4;   // frontend pitch for 8888 (wrapper pitch may be stale)
    for (int y = 0; y < height; y++) {
        const uint8_t* src = data + (palette ? (size_t)colors * 4 : 0) + (size_t)(height - 1 - y) * rowBytes;
        uint32_t* dst = (uint32_t*)(bits + (size_t)y * dstPitch);
        for (int x = 0; x < width; x++) {
            const uint8_t* p = palette ? data + (size_t)src[x] * 4 : src + (size_t)x * 3;
            dst[x] = 0xff000000u | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
        }
    }
    Tex32Unlock(self);
    if (isMagenta) {
        *(uint16_t*)((uint8_t*)self + 0x16) |= 1;
        typedef void (__thiscall *SetKeyFn)(void*, uint32_t);
        ((SetKeyFn)(*(void***)self)[5])(self, 0xf800f8);
    }
}

static void __thiscall Tex32ConvMenuBmp24(void* self, const uint8_t* d, const uint8_t* h) { Menu32BmpConvert(self, d, h, false, (Menu32ConvFn)g_menu32Orig[0]); }
static void __thiscall Tex32ConvMenuBmp8(void* self, const uint8_t* d, const uint8_t* h) { Menu32BmpConvert(self, d, h, true, (Menu32ConvFn)g_menu32Orig[1]); }

struct Menu32ConvInfo { uintptr_t addr; const char* name; uint8_t orig[8]; int len; void* repl; int slot; };
static void PatchMenu32() {
    if (!g_qolApi || g_qolApi->version < 7) { Log("menu32: renderer API v7 unavailable - sprite loaders left unchanged"); return; }
    Tex32ResolveMenuFlip();
    g_tex32BasesAddr = g_qolApi->tex32BasesAddr();   // Tex32Registered needs these even when Texture32Bit is off
    g_tex32CountAddr = g_qolApi->tex32CountAddr();
    static const Menu32ConvInfo convs[] = {
        {SWAT_SITE_MENU32_BMP24, "sprite BMP 24-bit converter", {0x83, 0xec, 0x24, 0x53, 0x55, 0x56, 0x57, 0x00}, 7, (void*)Tex32ConvMenuBmp24, 0},
        {SWAT_SITE_MENU32_BMP8, "sprite BMP 8-bit converter", {0x83, 0xec, 0x2c, 0x53, 0x8b, 0x5c, 0x24, 0x38}, 8, (void*)Tex32ConvMenuBmp8, 1},
    };
    int ok = 0;
    for (const Menu32ConvInfo& c : convs) {
        if (!Bytes(c.addr, c.orig, c.len)) { Log("menu32: %s entry bytes not recognised - left unchanged", c.name); continue; }
        uint8_t* tramp = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!tramp) { Log("menu32: trampoline allocation failed"); continue; }
        memcpy(tramp, c.orig, c.len);
        tramp[c.len] = 0xe9;
        *(int32_t*)(tramp + c.len + 1) = (int32_t)((c.addr + c.len) - (uintptr_t)(tramp + c.len + 5));
        FlushInstructionCache(GetCurrentProcess(), tramp, c.len + 5);
        uint8_t patch[8] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
        *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)c.repl - (c.addr + 5));
        g_menu32Orig[c.slot] = tramp;
        if (Patch(c.addr, c.orig, patch, c.len)) ok++;
        else Log("menu32: %s detour failed", c.name);
    }
    if (ok) Log("menu32: %d of 2 sprite converters patched for 8888 writes (experimental)", ok);
}

void GameFixApplyDrawDistance() { PatchDrawDistance(); }
void GameFixApplyTextureLimit() { PatchTextureLimit(); }

// ---- keymap display: show full chord (e.g. Shift+E) on in-game Keyboard Mapping buttons -------
// FUN_00460fa0 (generic element set-text, __thiscall ecx=element, arg=text) is cave-hooked:
// QoLKeybindDisplay (hooks.cpp) substitutes the combo string for keymap_btn_key_<action>
// elements that have a [Chords] entry; everything else passes through untouched.
extern "C" const char* QoLKeybindDisplay(void* elem, const char* orig);
extern "C" void QoLAfterCfgSave();
extern "C" void QoLPromptMsg(void* thisObj, int msgId, void* strObj);
static void PatchKeybindDisplay() {
    static const uint8_t origPrologue[5] = {0x53, 0x8b, 0xd9, 0x56, 0x8b};   // push ebx; mov ebx,ecx; push esi; mov esi,...
    if (!Bytes(SWAT_FN_TEXT_SET, origPrologue, 5)) {
        Log("keymap display: this swat.exe build is not recognised - left unchanged");
        return;
    }
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("keymap display: code cave allocation failed"); return; }
    uint8_t code[36] = {
        0x53,                               // 0: push ebx (replicated)
        0x8b, 0xd9,                         // 1: mov ebx,ecx (replicated)
        0x56,                               // 3: push esi (replicated)
        0x83, 0xec, 0x04,                   // 4: sub esp,4 (16-byte alignment for the C++ callee)
        0xff, 0x74, 0x24, 0x10,             // 7: push dword [esp+0x10]  (orig text arg)
        0x51,                               // 11: push ecx               (element)
        0xe8, 0, 0, 0, 0,                   // 12: call QoLKeybindDisplay (rel32 below)
        0x83, 0xc4, 0x08,                   // 17: add esp,8
        0x83, 0xc4, 0x04,                   // 20: add esp,4 (padding)
        0x89, 0x44, 0x24, 0x0c,             // 23: mov [esp+0xc],eax     (replace text arg)
        0x8b, 0x74, 0x24, 0x0c,             // 27: mov esi,[esp+0xc]     (replicated: overwritten by patch tail)
        0xe9, 0, 0, 0, 0};                  // 31: jmp (SWAT_FN_TEXT_SET + 8) (rel32 below; (SWAT_FN_TEXT_SET + 4) is inside the 5-byte patch!)
    memcpy(cave, code, sizeof(code));
    *(int32_t*)(cave + 13) = (int32_t)((uintptr_t)&QoLKeybindDisplay - (uintptr_t)(cave + 17));
    *(int32_t*)(cave + 32) = (int32_t)((SWAT_FN_TEXT_SET + 8) - (uintptr_t)(cave + 36));
    FlushInstructionCache(GetCurrentProcess(), cave, sizeof(code));
    uint8_t patch[5];
    patch[0] = 0xe9;
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (SWAT_FN_TEXT_SET + 5));
    if (!Patch(SWAT_FN_TEXT_SET, origPrologue, patch, 5)) { Log("keymap display: patch failed"); return; }
    Log("keymap display: chord labels on Keyboard Mapping buttons (QoL)");
}

// ---- cfg save post-hook: put encoded chord lines back after the engine rewrites swat.cfg -------
// FUN_004420e0 (keymap object save, __thiscall ecx=keymapObj, no stack args) rewrites swat.cfg
// from codes[] - plain/proxy codes only. QoLAfterCfgSave (hooks.cpp) then rewrites the encoded
// chord lines (modIndex*256+keyVk) for chord actions. Cave calls the original via a trampoline
// (stolen 5-byte prologue) and returns directly to the original caller.
static void PatchCfgSave() {
    static const uint8_t origPrologue[5] = {0x51, 0x56, 0x57, 0x8b, 0xf9};   // push ecx; push esi; push edi; mov edi,ecx
    if (!Bytes(SWAT_FN_CFG_SAVE, origPrologue, 5)) {
        Log("cfg save hook: this swat.exe build is not recognised - left unchanged");
        return;
    }
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("cfg save hook: code cave allocation failed"); return; }
    uint8_t code[35] = {
        0x9c,                               // 0: pushfd
        0x53,                               // 1: push ebx
        0x51,                               // 2: push ecx (this)
        0x56,                               // 3: push esi
        0x57,                               // 4: push edi
        0x55,                               // 5: push ebp
        0x83, 0xec, 0x04,                   // 6: sub esp,4 (16-byte alignment for the C++ callee)
        0xe8, 0, 0, 0, 0,                   // 9: call trampoline (original save)
        0x89, 0x04, 0x24,                   // 14: mov [esp],eax (preserve save's return value)
        0xe8, 0, 0, 0, 0,                   // 17: call QoLAfterCfgSave
        0x8b, 0x04, 0x24,                   // 22: mov eax,[esp]
        0x83, 0xc4, 0x04,                   // 25: add esp,4
        0x5d, 0x5f, 0x5e, 0x59, 0x5b,       // 28: pop ebp/edi/esi/ecx/ebx
        0x9d,                               // 33: popfd
        0xc3};                              // 34: ret (to the original caller)
    memcpy(cave, code, sizeof(code));
    uint8_t* tramp = cave + 48;
    static const uint8_t trampCode[10] = {0x51, 0x56, 0x57, 0x8b, 0xf9, 0xe9, 0, 0, 0, 0};
    memcpy(tramp, trampCode, sizeof(trampCode));
    *(int32_t*)(cave + 10) = (int32_t)((uintptr_t)tramp - (uintptr_t)(cave + 14));
    *(int32_t*)(cave + 18) = (int32_t)((uintptr_t)&QoLAfterCfgSave - (uintptr_t)(cave + 22));
    *(int32_t*)(tramp + 6) = (int32_t)((SWAT_FN_CFG_SAVE + 5) - (uintptr_t)(tramp + 10));
    FlushInstructionCache(GetCurrentProcess(), cave, 64);
    uint8_t patch[5];
    patch[0] = 0xe9;
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (SWAT_FN_CFG_SAVE + 5));
    if (!Patch(SWAT_FN_CFG_SAVE, origPrologue, patch, 5)) { Log("cfg save hook: patch failed"); return; }
    Log("cfg save hook: encoded chord lines are re-asserted after every engine cfg save (QoL)");
}

// ---- prompt-message hook: suppress false "X is no longer mapped." on chord captures --------
// FUN_00536fa0 (promptctrl message dispatch, __thiscall ecx=prompt, args msgId/strObj/size)
// is cave-hooked: QoLPromptMsg (hooks.cpp) records the persistent message element
// (prompt+0x84) and neuters the string when a chord-capture conflict is pending, so the
// false alarm never displays; ChordRestoreVictims later replaces it with our confirmation.
static void PatchPromptMsg() {
    static const uint8_t origPrologue[5] = {0x53, 0x8b, 0x5c, 0x24, 0x08};   // push ebx; mov ebx,[esp+8] (msgId)
    if (!Bytes(SWAT_FN_PROMPT_MSG, origPrologue, 5)) {
        Log("prompt msg hook: this swat.exe build is not recognised - left unchanged");
        return;
    }
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("prompt msg hook: code cave allocation failed"); return; }
    uint8_t code[41] = {
        0x53,                               // 0: push ebx (replicated)
        0x8b, 0x5c, 0x24, 0x08,             // 1: mov ebx,[esp+8] (replicated: msgId)
        0x56,                               // 5: push esi
        0x57,                               // 6: push edi
        0x55,                               // 7: push ebp
        0x51,                               // 8: push ecx (save this: cdecl helper would clobber it, original needs it)
        0x83, 0xec, 0x0c,                   // 9: sub esp,12 (alignment padding)
        0xff, 0x74, 0x24, 0x28,             // 12: push dword [esp+0x28] (strObj)
        0xff, 0x74, 0x24, 0x28,             // 16: push dword [esp+0x28] (msgId)
        0x51,                               // 20: push ecx (prompt this, arg)
        0xe8, 0, 0, 0, 0,                   // 21: call QoLPromptMsg (rel32 below)
        0x83, 0xc4, 0x0c,                   // 26: add esp,12 (args)
        0x83, 0xc4, 0x0c,                   // 29: add esp,12 (padding)
        0x59,                               // 32: pop ecx (this)
        0x5d, 0x5f, 0x5e,                   // 33: pop ebp/edi/esi
        0xe9, 0, 0, 0, 0};                  // 36: jmp (SWAT_FN_PROMPT_MSG + 5) (rel32 below)
    memcpy(cave, code, sizeof(code));
    *(int32_t*)(cave + 22) = (int32_t)((uintptr_t)&QoLPromptMsg - (uintptr_t)(cave + 26));
    *(int32_t*)(cave + 37) = (int32_t)((SWAT_FN_PROMPT_MSG + 5) - (uintptr_t)(cave + 41));
    FlushInstructionCache(GetCurrentProcess(), cave, sizeof(code));
    uint8_t patch[5];
    patch[0] = 0xe9;
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (SWAT_FN_PROMPT_MSG + 5));
    if (!Patch(SWAT_FN_PROMPT_MSG, origPrologue, patch, 5)) { Log("prompt msg hook: patch failed"); return; }
    Log("prompt msg hook: false 'no longer mapped' capture messages are suppressed (QoL)");
}

// ---- keymap reset: let QoL drop its chords when the screen resets to defaults --------------
// FUN_004400a0 zeroes every code and re-applies pcontrol.con. It is called from the keymap
// prompt's reset button. Entry-cave: run QoL's handler, then continue with the original body.
extern "C" void HooksResetChords();
static void PatchResetChords() {
    uint8_t* at = (uint8_t*)SWAT_FN_KEYMAP_RESET;
    static const uint8_t expect[6] = {0x64, 0xa1, 0x00, 0x00, 0x00, 0x00};   // mov eax, fs:[0] (SEH setup comes first)
    if (!Bytes(SWAT_FN_KEYMAP_RESET, expect, 6)) { Log("chord reset: this swat.exe build is not recognised - left unchanged"); return; }
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("chord reset: code cave allocation failed"); return; }
    uint8_t code[32];
    int n = 0;
    memcpy(code + n, expect, 6); n += 6;                    // mov eax, fs:[0] (replicated)
    code[n++] = 0x50;                                      // push eax
    code[n++] = 0x51;                                      // push ecx (this - needed by the body)
    code[n++] = 0x83; code[n++] = 0xec; code[n++] = 0x04;   // sub esp,4 (16-byte alignment for the C callee)
    code[n++] = 0xe8; *(int32_t*)(code + n) = (int32_t)((uintptr_t)&HooksResetChords - (uintptr_t)(cave + n + 4)); n += 4;
    code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x04;   // add esp,4
    code[n++] = 0x59;                                      // pop ecx
    code[n++] = 0x58;                                      // pop eax
    code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(at + 6) - (uintptr_t)(cave + n + 4)); n += 4;
    memcpy(cave, code, n);
    FlushInstructionCache(GetCurrentProcess(), cave, n);
    uint8_t patch[6] = {0xe9, 0, 0, 0, 0, 0x90};
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (uintptr_t)(at + 5));
    if (!Patch(SWAT_FN_KEYMAP_RESET, expect, patch, 6)) { Log("chord reset: patch failed"); return; }
    Log("chord reset: reset-to-defaults notifies QoL (chords dropped)");
}

// ---- bucket index guard: codes must stay VK-sized ----------------------------------------
// FUN_00422a20(configObj, code, bucket, str) computes cfgObj+0x834+(bucket*256+code)*4 and
// set-texts that bucket entry. A code >= 256 (e.g. an encoded chord value that reached
// codes[]) writes far past the 512-entry table and corrupts the config object - later bucket
// walks then crash. Reject out-of-range codes at the choke point.
static void PatchBucketGuard() {
    // Verified against FUN_00422a20 (33 bytes, __thiscall, ret 0xc):
    //   mov eax,[esp+0xc]   ; arg3 str
    //   mov edx,[esp+8]     ; arg2 bucket
    //   push eax            ; str arg for the set-text call
    //   mov eax,[esp+8]     ; (after push) arg1 code
    //   shl edx,8 ; add edx,eax ; lea ecx,[ecx+edx*4+0x834] ; call set-text ; ret 0xc
    // The cave must replicate all three head instructions (incl. the push) and jump to
    // at+9: the entry patch overwrites bytes 0..8, so jumping back to at+8 would execute
    // a NOP in place of the push (wrong stack layout + string arg lost). An earlier
    // version expected 0x8b at byte 8 instead of 0x50, so the guard never installed.
    uint8_t* at = (uint8_t*)SWAT_FN_CFG_SET_BUCKET;
    static const uint8_t expect[9] = {0x8b, 0x44, 0x24, 0x0c, 0x8b, 0x54, 0x24, 0x08, 0x50};
    if (!Bytes(SWAT_FN_CFG_SET_BUCKET, expect, 9)) { Log("bucket guard: this swat.exe build is not recognised - left unchanged"); return; }
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("bucket guard: code cave allocation failed"); return; }
    uint8_t code[48];
    int n = 0;
    code[n++] = 0x8b; code[n++] = 0x44; code[n++] = 0x24; code[n++] = 0x04;   // mov eax,[esp+4] (code)
    code[n++] = 0x3d; *(int32_t*)(code + n) = 0xff; n += 4;                  // cmp eax,0xff
    code[n++] = 0x76; code[n++] = 0x03;                                      // jbe ok
    code[n++] = 0xc2; code[n++] = 0x0c; code[n++] = 0x00;                    // ret 0xc (drop the write)
    code[n++] = 0x8b; code[n++] = 0x44; code[n++] = 0x24; code[n++] = 0x0c;   // ok: replicated head
    code[n++] = 0x8b; code[n++] = 0x54; code[n++] = 0x24; code[n++] = 0x08;
    code[n++] = 0x50;                                                        // push eax (str)
    code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(at + 9) - (uintptr_t)(cave + n + 4)); n += 4;
    memcpy(cave, code, n);
    FlushInstructionCache(GetCurrentProcess(), cave, n);
    uint8_t patch[9] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90};
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (uintptr_t)(at + 5));
    if (!Patch(SWAT_FN_CFG_SET_BUCKET, expect, patch, 9)) { Log("bucket guard: patch failed"); return; }
    Log("bucket guard: key codes outside 0..255 are ignored by the config bucket writer");
}

// ---- blood wall splatter (officers) ------------------------------------------------------------
// The engine's bullet-hit handler already spawns a wall splatter decal behind shot victims
// (world trace along the bullet direction, then the "decal" spawn) - but its block is gated
// on the victim NOT being an officer. QoL hooks the handler entry and replicates that
// trace+spawn for officers when [Misc.Blood] IncludeOfficers=1; suspects keep the engine path.
extern "C" void __cdecl QoLBloodHit(float* bullet, uint8_t* chr, int flag, float wx, float wy, float wz) {
    (void)flag;
    if (!g_cfg.bloodWall || !g_cfg.bloodOfficers) return;
    if (!InMissionSession()) return;   // attract-mode fire during menu scene loads hits half-built actors
    if (!bullet || !Readable(bullet, 0x18) || !chr || !Readable(chr, 0xb31)) return;
    if (*(uint8_t*)(chr + 0xb30) != 1) return;   // officers only (kind 1); suspects get the engine splat + anchored extras (enhanced_shoot)
    float dir[3] = {bullet[3] - bullet[0], bullet[4] - bullet[1], bullet[5] - bullet[2]};
    float dl = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (!(dl > 1e-4f) || dl > 1e7f) return;
    dir[0] /= dl; dir[1] /= dl; dir[2] /= dl;
    float pos[3] = {*(float*)(chr + 0x1c) + wx, *(float*)(chr + 0x20) + wy, *(float*)(chr + 0x24) + wz};
    if (!Bytes(SWAT_FN_WORLD_TRACE, "\x81\xec\x88\x00\x00\x00", 6)) return;   // world trace signature (as in qol.cpp)
    typedef void(__cdecl * TraceFn)(float*, float*, float*, void*, int, int);
    typedef void(__cdecl * DecalFn)(const char*, float*, float*, const char*);
    {
        float res[16];
        for (int i = 0; i < 16; i++) res[i] = 0;
        res[4] = 1e8f;
        float to[3] = {pos[0] + dir[0] * 220, pos[1] + dir[1] * 220, pos[2] + dir[2] * 220};
        ((TraceFn)SWAT_FN_WORLD_TRACE)(res, pos, to, chr, 0x21009a, 1);
        if (res[4] < 1e8f) {   // wall within reach along the shot
            float hit[3] = {res[0] - 2 * dir[0], res[1] - 2 * dir[1], res[2] - 2 * dir[2]};
            float into[3] = {-res[7], -res[8], -res[9]};
            ((DecalFn)SWAT_FN_DECAL_SPAWN)("decal", hit, into, "sprite=splatter_sm, depth=8");
            if (g_cfg.bloodBig && g_cfg.bloodExtra > 0) {
                // one large rotated splat: bleed_preplaced is the static 6-inch blood5
                // sprite from Sprites.dat (splatter_sm is only 2-inch); up= rolls it
                static uint32_t seed2;
                if (!seed2) seed2 = GetTickCount() ^ 0x9e3779b9u;
                seed2 = seed2 * 1664525u + 1013904223u;
                float r1 = (float)(seed2 >> 8) / 16777216.f;
                seed2 = seed2 * 1664525u + 1013904223u;
                float r2 = (float)(seed2 >> 8) / 16777216.f;
                float il = (float)sqrt((double)(into[0] * into[0] + into[1] * into[1] + into[2] * into[2]));
                if (il > 1e-4f) {
                    float bn[3] = {into[0] / il, into[1] / il, into[2] / il};
                    float ref[3] = {0, 1, 0};
                    if ((float)fabs(bn[1]) > 0.9f) { ref[0] = 1; ref[1] = 0; ref[2] = 0; }
                    float t1[3] = {bn[1] * ref[2] - bn[2] * ref[1], bn[2] * ref[0] - bn[0] * ref[2], bn[0] * ref[1] - bn[1] * ref[0]};
                    float tl = (float)sqrt((double)(t1[0] * t1[0] + t1[1] * t1[1] + t1[2] * t1[2]));
                    if (tl > 1e-4f) {
                        t1[0] /= tl; t1[1] /= tl; t1[2] /= tl;
                        float t2[3] = {bn[1] * t1[2] - bn[2] * t1[1], bn[2] * t1[0] - bn[0] * t1[2], bn[0] * t1[1] - bn[1] * t1[0]};
                        seed2 = seed2 * 1664525u + 1013904223u;
                        float r3 = (float)(seed2 >> 8) / 16777216.f;
                        float rv[3] = {r1 - 0.5f, r2 - 0.5f, r3 - 0.5f};
                        float bd = rv[0] * bn[0] + rv[1] * bn[1] + rv[2] * bn[2];
                        rv[0] -= bn[0] * bd; rv[1] -= bn[1] * bd; rv[2] -= bn[2] * bd;
                        float bl = (float)sqrt((double)(rv[0] * rv[0] + rv[1] * rv[1] + rv[2] * rv[2]));
                        float up[3] = {t1[0], t1[1], t1[2]};
                        if (bl > 1e-4f) { up[0] = rv[0] / bl; up[1] = rv[1] / bl; up[2] = rv[2] / bl; }
                        float off = 8.f + r2 * 14.f;
                        float hit2[3] = {res[0] + t1[0] * off - 3 * dir[0], res[1] + t1[1] * off - 3 * dir[1], res[2] + t1[2] * off - 3 * dir[2]};
                        char params[160];
                        _snprintf(params, sizeof(params), "sprite=bleed_preplaced, depth=9, up=%.3f %.3f %.3f", up[0], up[1], up[2]);
                        ((DecalFn)SWAT_FN_DECAL_SPAWN)("decal", hit2, into, params);
                    }
                }
            }
            LogOnce("bloodwall", "blood: wall splatter spawned for a shot officer");
        }
    }
    // (Extra splats are anchored at the bullet's wall hit in enhanced_shoot.cpp, after the
    // loop, where the post-victim segment is known - blind re-traces from here missed
    // doorways and landed embedded/on floors next to walls.)
}

// ---- decal correction --------------------------------------------------------------------------
// Under the ShootDistance TraceAndFire replacement, wall decals and impact effects land about
// 25 degrees off the true hit (the downstream event handler rebuilds the flight direction from
// gun-forward state instead of the bullet ray; stock TraceAndFire is unaffected - verified by
// A/B with ShootDistance=0). This detour rewrites bullet-path DECAL_SPAWN args to the stock
// formula (pos = hit - 2*dir, into = dir) using the first-segment hit recorded by
// enhanced_shoot.cpp; penetration (exit) spawns are reprojected along the true ray at the same
// depth along the shot normal. Victim blood wall-splatter has its own trace and is left alone.
extern "C" float g_decalShotHit[3], g_decalShotDir[3], g_decalShotNormal[3], g_decalShotStart[3];
extern "C" int g_decalShotValid, g_decalShotSerial;
extern "C" float g_decalShotWallHit[3], g_decalShotWallNormal[3];
extern "C" int g_decalShotWallValid, g_decalShotHits;

static bool DecalParamsContain(const char* params, const char* needle) {
    if (!params || !Readable(params, 1)) return false;
    char buf[160]; int n = 0;
    while (n < 159 && Readable(params + n, 1)) { char c = params[n]; if (!c) break; buf[n++] = c; }
    buf[n] = 0;
    return strstr(buf, needle) != nullptr;
}
extern "C" void __cdecl QoLDecalLog(void* retAddr, const char* name, float* pos, float* into, const char* params) {
    uintptr_t r = (uintptr_t)retAddr;
    uintptr_t h = (uintptr_t)SWAT_FN_BULLET_HIT_HANDLER;
    if (r + 0x1000 < h || r >= h + 0x1000) return;   // bullet-path callers only (wall-decal + impact spawns near the handler)
    if (!g_decalShotValid || !pos || !Readable(pos, 12) || !into || !Readable(into, 12)) return;
    if (DecalParamsContain(params, "splatter")) return;   // victim blood splatter: own trace, leave it
    float dir[3] = {g_decalShotDir[0], g_decalShotDir[1], g_decalShotDir[2]};
    float dl = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (!(dl > 1e-4f)) return;
    dir[0] /= dl; dir[1] /= dl; dir[2] /= dl;
    // Anchor by spawn order (decal+effect pairs per surface): first pair = entry surface,
    // later pairs = exit surface. Through a victim, the entry WALL decal (first 'decal'
    // spawn) belongs at the post-victim wall hit, not the victim surface.
    static int seenSerial = -1;
    static int spawnIdx = 0;
    if (seenSerial != g_decalShotSerial) { seenSerial = g_decalShotSerial; spawnIdx = 0; }
    int myIdx = spawnIdx++;
    const float* anchorHit = g_decalShotHit;
    if (g_decalShotWallValid && (myIdx >= 2 || (myIdx == 0 && name && !strcmp(name, "decal") && g_decalShotHits > 0)))
        anchorHit = g_decalShotWallHit;
    float corr[3] = {anchorHit[0] - 2 * dir[0], anchorHit[1] - 2 * dir[1], anchorHit[2] - 2 * dir[2]};
    if (myIdx >= 2 && !g_decalShotWallValid) {
        // Penetration (exit) spawn with no recorded exit hit: reproject onto the true ray at
        // the same depth along the entry normal (back surface assumed parallel to the entry).
        float n[3] = {g_decalShotNormal[0], g_decalShotNormal[1], g_decalShotNormal[2]};
        float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (!(nl > 1e-4f)) return;
        n[0] /= nl; n[1] /= nl; n[2] /= nl;
        float denom = dir[0] * n[0] + dir[1] * n[1] + dir[2] * n[2];
        if (fabsf(denom) < 1e-4f) return;
        float off = (pos[0] - g_decalShotHit[0]) * n[0] + (pos[1] - g_decalShotHit[1]) * n[1] + (pos[2] - g_decalShotHit[2]) * n[2];
        float s = off / denom;
        for (int i = 0; i < 3; i++) { pos[i] = g_decalShotHit[i] + dir[i] * s; into[i] = -dir[i]; }
        return;
    }
    bool exitSpawn = myIdx >= 2;
    for (int i = 0; i < 3; i++) { pos[i] = corr[i]; into[i] = exitSpawn ? -dir[i] : dir[i]; }
}
// Entry detour at SWAT_FN_DECAL_SPAWN: steals mov ecx,[esp+4] + lea eax,[esp+4] (8 bytes),
// runs the correction with the entry stack, replicates both instructions, jumps back to push eax.
static void PatchDecalLog() {
    static const uint8_t expect[8] = {0x8b, 0x4c, 0x24, 0x04, 0x8d, 0x44, 0x24, 0x04};
    if (!Bytes(SWAT_FN_DECAL_SPAWN, (const char*)expect, 8)) { Log("decalfix: DECAL_SPAWN entry not recognised - decal correction skipped"); return; }
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("decalfix: code cave allocation failed"); return; }
    uint8_t* at = (uint8_t*)SWAT_FN_DECAL_SPAWN;
    uint8_t code[64];
    int n = 0;
    code[n++] = 0x83; code[n++] = 0xec; code[n++] = 0x04;          // sub esp,4 (alignment)
    for (int k = 0; k < 5; k++) { code[n++] = 0xff; code[n++] = 0x74; code[n++] = 0x24; code[n++] = 0x14; }   // push [esp+20]: params, into, pos, name, ret (sliding)
    code[n++] = 0xe8; *(int32_t*)(code + n) = (int32_t)((uintptr_t)&QoLDecalLog - (uintptr_t)(cave + n + 4)); n += 4;
    code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x14;          // add esp,20 (logger args)
    code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x04;          // add esp,4 (alignment)
    code[n++] = 0x8b; code[n++] = 0x4c; code[n++] = 0x24; code[n++] = 0x04;   // mov ecx,[esp+4] (replicated)
    code[n++] = 0x8d; code[n++] = 0x44; code[n++] = 0x24; code[n++] = 0x04;   // lea eax,[esp+4] (replicated)
    code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(at + 8) - (uintptr_t)(cave + n + 4)); n += 4;
    memcpy(cave, code, n);
    FlushInstructionCache(GetCurrentProcess(), cave, n);
    uint8_t patch[8] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (uintptr_t)(at + 5));
    if (!Patch(SWAT_FN_DECAL_SPAWN, (const char*)expect, patch, 8)) { Log("decalfix: entry patch failed"); return; }
    Log("decalfix: bullet-path DECAL_SPAWN correction installed (ShootDistance decal offset)");
}
// ---- char_start spawn log ---------------------------------------------------------------------
// PROCESS_607BD0(entity) resolves a char_start entity (Skin/Type/TargetName) into a Char;
// PROCESS_606D60 picks one random duplicate per TargetName and calls it. Entry cave steals
// mov eax,0x14ac (5 bytes), logs the entity through the engine's own field getter, replicates
// the instruction and jumps back. The entity is the first stack arg at [esp+4];
// spawn is thiscall(mission, ent, counter), with a second counter arg and ret 8.
extern "C" void __cdecl QolCharStartLog(uint8_t* ent) {
    if (!ent || !Readable(ent, 0x130)) return;
    // the entity's fields are already parsed into the struct by spawn time (same offsets
    // PROCESS_607BD0 itself reads): +0x44 Skin, +0x5C Type, +0xEC Health, name via helper
    typedef const char* (__thiscall * NameFn)(void*);
    static NameFn nameFn = (NameFn)SWAT_FN_SUBOBJ_NAME_PTR;
    const char* nm = nameFn(ent);
    const char* sk = *(const char**)(ent + 0x44);
    int ty = *(uint8_t*)(ent + 0x5c);
    int hp = *(uint8_t*)(ent + 0xec);
    int wpn = *(uint8_t*)(ent + 0x84), wpn2 = *(uint8_t*)(ent + 0xac);   // PROCESS_607BD0 reads these bytes
    if (ty == 3) {   // suspect: optional fixed loadout ([Gameplay.AISpawn]; -1 = keep the variant's)
        if (g_cfg.suspectWeapon >= 0) { *(uint8_t*)(ent + 0x84) = (uint8_t)g_cfg.suspectWeapon; wpn = g_cfg.suspectWeapon; }
        if (g_cfg.suspectWeapon2 >= 0) { *(uint8_t*)(ent + 0xac) = (uint8_t)g_cfg.suspectWeapon2; wpn2 = g_cfg.suspectWeapon2; }
        if (g_cfg.suspectWeapon >= 0 || g_cfg.suspectWeapon2 >= 0) LogOnce("aiweapon", "AI weapon override applied (suspects): %d/%d", wpn, wpn2);
    }
    LogV(1, "char_start: name '%s' skin '%s' type %d health %d weapon %d/%d at %.0f %.0f %.0f",
         nm && Readable(nm, 1) ? nm : "?", sk && Readable(sk, 1) ? sk : "?", ty, hp, wpn, wpn2,
         *(float*)(ent + 0x1c), *(float*)(ent + 0x20), *(float*)(ent + 0x24));
}
static void PatchCharStartLog() {
    static const uint8_t expect[5] = {0xb8, 0xac, 0x14, 0x00, 0x00};   // mov eax,0x14ac
    uint8_t* at = (uint8_t*)SWAT_FN_CHAR_START_SPAWN;
    if (!Bytes((uintptr_t)at, (const char*)expect, 5)) { Log("charspawn: entry not recognised - spawn log skipped"); return; }
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("charspawn: code cave allocation failed"); return; }
    uint8_t code[64];
    int n = 0;
    code[n++] = 0x51;                                                       // push ecx
    code[n++] = 0x52;                                                       // push edx
    code[n++] = 0xff; code[n++] = 0x74; code[n++] = 0x24; code[n++] = 0x0c;  // push [esp+0xc] = the entity arg
    code[n++] = 0xe8; *(int32_t*)(code + n) = (int32_t)((uintptr_t)&QolCharStartLog - (uintptr_t)(cave + n + 4)); n += 4;
    code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x04;                   // add esp,4 (arg)
    code[n++] = 0x5a;                                                       // pop edx
    code[n++] = 0x59;                                                       // pop ecx
    code[n++] = 0xb8; code[n++] = 0xac; code[n++] = 0x14; code[n++] = 0x00; code[n++] = 0x00;   // mov eax,0x14ac (replicated)
    code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(at + 5) - (uintptr_t)(cave + n + 4)); n += 4;
    memcpy(cave, code, n);
    FlushInstructionCache(GetCurrentProcess(), cave, n);
    uint8_t patch[5] = {0xe9, 0, 0, 0, 0};
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (uintptr_t)(at + 5));
    if (!Patch(SWAT_FN_CHAR_START_SPAWN, (const char*)expect, patch, 5)) { Log("charspawn: entry patch failed"); return; }
    Log("charspawn: char_start spawn log installed");
}
// Mission-wide count modes sample matching char_start records across all TargetName
// groups, without bias toward groups processed first. Selected records are spawned
// once at PROCESS_606D60's epilogue; vanilla spawning is skipped while collecting.
struct CharStartCandidatePool { uint8_t* entries[50]; int seen; int stored; };
static CharStartCandidatePool g_suspectCharStartPool;
static CharStartCandidatePool g_civilianCharStartPool;
static bool g_charStartCountResetInstalled;
static bool g_charStartCountFinishInstalled;
static uint32_t g_charStartRng;

static uint32_t CharStartRandom() {
    uint32_t x = g_charStartRng ? g_charStartRng : 0x9e3779b9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    g_charStartRng = x;
    return x;
}
static void CharStartCandidateAdd(CharStartCandidatePool* pool, uint8_t* ent, int cap) {
    int ordinal = pool->seen++;
    if (cap <= 0) return;
    if (ordinal < cap) {
        pool->entries[ordinal] = ent;
        pool->stored++;
        return;
    }
    uint32_t replacement = CharStartRandom() % (uint32_t)pool->seen;
    if (replacement < (uint32_t)cap) pool->entries[replacement] = ent;
}

extern "C" void __cdecl QolCharStartCountReset() {
    memset(&g_suspectCharStartPool, 0, sizeof(g_suspectCharStartPool));
    memset(&g_civilianCharStartPool, 0, sizeof(g_civilianCharStartPool));
    g_charStartRng = GetTickCount() ^ (uint32_t)(uintptr_t)PROCESS_606D60 ^ (GetCurrentProcessId() << 16);
    if (!g_charStartRng) g_charStartRng = 0x9e3779b9u;
}

extern "C" __attribute__((force_align_arg_pointer)) int __cdecl QolCharPick(int idx, int maxIdx, uint32_t* frame) {
    int count = maxIdx + 1;
    int chosen = idx;
    if (g_cfg.charStartPick == -2) chosen = maxIdx;
    else if (g_cfg.charStartPick >= 0) chosen = g_cfg.charStartPick;
    if (chosen < 0) chosen = 0;
    if (chosen > maxIdx) chosen = maxIdx;
    LogV(1, "char_start pick: %d candidates, chose %d%s", count, chosen, (chosen != idx) ? " (override)" : "");

    uint8_t* ent = (uint8_t*)frame[0x15 + chosen];   // [esp+0x54 + chosen*4]
    int ty = -1;
    if (ent && Readable(ent, 0x100)) {
        ty = *(uint8_t*)(ent + 0x5c);
    }
    int configured = ty == 3 ? g_cfg.suspectCount : (ty == 4 || ty == 2 ? g_cfg.civilianCount : -1);
    if (configured >= 0) {
        if (!g_charStartCountResetInstalled || !g_charStartCountFinishInstalled) {
            LogOnce("charcount_hook_unavailable", "char_start count limits disabled: mission reset/finalize hook unavailable");
            return chosen;
        }
        CharStartCandidatePool* pool = ty == 3 ? &g_suspectCharStartPool : &g_civilianCharStartPool;
        int cap = configured > 50 ? 50 : configured;
        for (int i = 0; i <= maxIdx; i++) {
            uint8_t* candidate = (uint8_t*)frame[0x15 + i];
            if (!candidate || !Readable(candidate, 0x100) || *(uint8_t*)(candidate + 0x5c) != ty) continue;
            CharStartCandidateAdd(pool, candidate, cap);
        }
        LogV(1, "char_start count: collected type %d group (%d entries; %d total candidates)", ty, count, pool->seen);
        return -1;
    }
    return chosen;
}
static void PatchCharStartCountReset() {
    // PROCESS_606D60 is entered once for the mission char_start pass. Preserve its
    // SEH registration pushes after zeroing the two mission counters.
    static const uint8_t expect[7] = {0x6a, 0xff, 0x68, 0xec, 0xa2, 0x65, 0x00};
    uint8_t* at = (uint8_t*)PROCESS_606D60;
    if (!Bytes((uintptr_t)at, (const char*)expect, sizeof(expect))) {
        Log("charcount: PROCESS_606D60 entry not recognised - mission count limits skipped");
        return;
    }
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("charcount: reset cave allocation failed"); return; }
    uint8_t code[64]; int n = 0;
    code[n++] = 0x60; // pushad
    code[n++] = 0xe8; *(int32_t*)(code + n) = (int32_t)((uintptr_t)&QolCharStartCountReset - (uintptr_t)(cave + n + 4)); n += 4;
    code[n++] = 0x61; // popad
    memcpy(code + n, expect, sizeof(expect)); n += sizeof(expect);
    code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(at + sizeof(expect)) - (uintptr_t)(cave + n + 4)); n += 4;
    memcpy(cave, code, n);
    FlushInstructionCache(GetCurrentProcess(), cave, n);
    uint8_t patch[7] = {0xe9, 0, 0, 0, 0, 0x90, 0x90};
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (uintptr_t)(at + 5));
    if (!Patch((uintptr_t)at, (const char*)expect, patch, sizeof(patch))) { Log("charcount: reset entry patch failed"); return; }
    g_charStartCountResetInstalled = true;
    Log("charcount: mission char_start counters reset at PROCESS_606D60 entry");
}
extern "C" __attribute__((force_align_arg_pointer)) void __cdecl QolCharStartCountFinish(void* mission, int* counter) {
    typedef void (__thiscall * SpawnFn)(void* mission, void* ent, int* counter);
    SpawnFn spawn = (SpawnFn)SWAT_FN_CHAR_START_SPAWN;
    if (g_cfg.suspectCount >= 0) {
        int count = g_suspectCharStartPool.stored;
        for (int i = 0; i < count; i++) {
            spawn(mission, g_suspectCharStartPool.entries[i], counter);
            ++*counter;   // the original caller increments after spawn's own update
        }
        Log("char_start count: suspects requested %d, candidates %d, spawned %d",
            g_cfg.suspectCount, g_suspectCharStartPool.seen, count);
    }
    if (g_cfg.civilianCount >= 0) {
        int count = g_civilianCharStartPool.stored;
        for (int i = 0; i < count; i++) {
            spawn(mission, g_civilianCharStartPool.entries[i], counter);
            ++*counter;   // the original caller increments after spawn's own update
        }
        Log("char_start count: civilians requested %d, candidates %d, spawned %d",
            g_cfg.civilianCount, g_civilianCharStartPool.seen, count);
    }
}
static void PatchCharStartCountFinish() {
    static const uint8_t expect[6] = {0x81, 0xc4, 0xe4, 0x0f, 0x00, 0x00};
    uint8_t* at = (uint8_t*)SWAT_FN_CHAR_START_PROCESS_FINISH;
    if (!Bytes((uintptr_t)at, (const char*)expect, sizeof(expect))) {
        Log("charcount: PROCESS_606D60 epilogue not recognised - mission count spawning skipped");
        return;
    }
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("charcount: finalize cave allocation failed"); return; }
    uint8_t code[64]; int n = 0;
    code[n++] = 0x60; // pushad; original esp F is now esp+0x20
    code[n++] = 0x8d; code[n++] = 0x54; code[n++] = 0x24; code[n++] = 0x24; // lea edx,[esp+0x24] = F+4 (counter)
    code[n++] = 0x52; // push counter (arg 2)
    code[n++] = 0x8b; code[n++] = 0x54; code[n++] = 0x24; code[n++] = 0x24; // mov edx,[esp+0x24] = F (mission)
    code[n++] = 0x52; // push mission (arg 1)
    code[n++] = 0xe8; *(int32_t*)(code + n) = (int32_t)((uintptr_t)&QolCharStartCountFinish - (uintptr_t)(cave + n + 4)); n += 4;
    code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x08; // add esp,8 (helper args)
    code[n++] = 0x61; // popad
    memcpy(code + n, expect, sizeof(expect)); n += sizeof(expect);
    code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(at + sizeof(expect)) - (uintptr_t)(cave + n + 4)); n += 4;
    memcpy(cave, code, n);
    FlushInstructionCache(GetCurrentProcess(), cave, n);
    uint8_t patch[6] = {0xe9, 0, 0, 0, 0, 0x90};
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (uintptr_t)(at + 5));
    if (!Patch((uintptr_t)at, (const char*)expect, patch, sizeof(patch))) { Log("charcount: finalize entry patch failed"); return; }
    g_charStartCountFinishInstalled = true;
    Log("charcount: mission-wide candidate selection installed");
}
static void PatchCharPick() {
    static const uint8_t expect[8] = {0x8b, 0x54, 0x84, 0x54, 0x8b, 0x4c, 0x24, 0x1c};   // mov edx,[esp+eax*4+0x54]; mov ecx,[esp+0x1c]
    uint8_t* at = (uint8_t*)SWAT_FN_CHAR_START_PICK;
    if (!Bytes((uintptr_t)at, (const char*)expect, 8)) { Log("charpick: pick site not recognised - count/pick override skipped"); return; }
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("charpick: code cave allocation failed"); return; }
    uint8_t code[128];
    int n = 0;
    code[n++] = 0x51;                                                       // push ecx (save)
    code[n++] = 0x52;                                                       // push edx (save)
    code[n++] = 0x50;                                                       // push eax (save idx)
    code[n++] = 0x53;                                                       // push ebx (save maxIdx)
    code[n++] = 0x8d; code[n++] = 0x54; code[n++] = 0x24; code[n++] = 0x10; // lea edx,[esp+0x10] = original esp S
    code[n++] = 0x52;                                                       // push edx (arg3: frame)
    code[n++] = 0x8b; code[n++] = 0x54; code[n++] = 0x24; code[n++] = 0x04; // mov edx,[esp+4] = saved maxIdx (ebx)
    code[n++] = 0x52;                                                       // push edx (arg2: maxIdx)
    code[n++] = 0x8b; code[n++] = 0x54; code[n++] = 0x24; code[n++] = 0x0c; // mov edx,[esp+0x0c] = saved idx (eax)
    code[n++] = 0x52;                                                       // push edx (arg1: idx)
    code[n++] = 0xe8; *(int32_t*)(code + n) = (int32_t)((uintptr_t)&QolCharPick - (uintptr_t)(cave + n + 4)); n += 4;
    code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x0c;                   // add esp,12 (args)
    code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x08;                   // add esp,8 (discard saved maxIdx, saved idx)
    code[n++] = 0x5a;                                                       // pop edx (restore)
    code[n++] = 0x59;                                                       // pop ecx (restore)
    code[n++] = 0x85; code[n++] = 0xc0;                                     // test eax,eax (-1 means suppress this group's spawn)
    code[n++] = 0x79; code[n++] = 0x08;                                     // jns normal path
    code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x0c;                   // discard all 3 RAND_RANGE args; no spawn remains to clean the third
    code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(at + 0x11) - (uintptr_t)(cave + n + 4)); n += 4; // resume at the original group-loop increment
    // eax = chosen index (possibly overridden)
    code[n++] = 0x8b; code[n++] = 0x54; code[n++] = 0x84; code[n++] = 0x54;   // mov edx,[esp+eax*4+0x54] (replicated)
    code[n++] = 0x8b; code[n++] = 0x4c; code[n++] = 0x24; code[n++] = 0x1c;   // mov ecx,[esp+0x1c] (replicated)
    code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(at + 8) - (uintptr_t)(cave + n + 4)); n += 4;
    memcpy(cave, code, n);
    FlushInstructionCache(GetCurrentProcess(), cave, n);
    uint8_t patch[8] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (uintptr_t)(at + 5));   // E9 rel32 is relative to at+5 (the NOPs after it are padding, not part of the jmp)
    if (!Patch(SWAT_FN_CHAR_START_PICK, (const char*)expect, patch, 8)) { Log("charpick: pick patch failed"); return; }
    Log("charpick: char_start variant pick/count hook installed");
}
// One entry hook at the bullet-hit handler (SWAT_FN_BULLET_HIT_HANDLER) serving both the
// blood-wall splatter (QoLBloodHit) and the ragdoll bullet push (RagOnHit):
//   plain entry + both on  -> merged cave (copies args to a frame, calls
//                             both helpers with the alignments their old
//                             separate caves used, restores ecx, jumps +7)
//   plain entry + blood    -> the original blood-only cave
//   plain entry + ragdoll  -> ragdoll.cpp's standalone detour
//   entry already detoured by a LEFTOVER dsound.dll ragdoll -> chain the
//                             blood cave in front of its stub (the old DLL
//                             keeps doing ragdoll; the ASI copy stays off)
// Entry state: ecx = bullet record; stack args char, flag, wx, wy, wz.
static void PatchHitHooks() {
    bool bloodOn = g_cfg.misc && g_cfg.bloodWall && g_cfg.bloodOfficers;
    bool ragOn = RagdollHitEnabled();
    if (!bloodOn && !ragOn) return;
    uint8_t* at = (uint8_t*)SWAT_FN_BULLET_HIT_HANDLER;
    static const uint8_t expect[7] = {0x6a, 0xff, 0x68, 0x8c, 0xbb, 0x65, 0x00};   // push -1; push SWAT_FN_SEH_BULLET_HIT (SEH prologue)
    if (bloodOn && !Bytes(SWAT_FN_DECAL_SPAWN, "\x8b\x4c\x24\x04", 4)) { Log("blood splatter: decal spawn not recognised - blood left unchanged"); bloodOn = false; }
    if (!bloodOn && !ragOn) return;
    const bool plain = Bytes(SWAT_FN_BULLET_HIT_HANDLER, expect, 7);
    uintptr_t chainTarget = 0;
    uint8_t cur[7];
    memcpy(cur, expect, 7);
    if (!plain) {
        bool legacy = Readable(at, 7) && at[0] == 0xe9 && at[5] == 0x90 && at[6] == 0x90;
        if (legacy) {
            int32_t rel;
            memcpy(&rel, at + 1, 4);
            chainTarget = (uintptr_t)(at + 5 + rel);
            legacy = Bytes(chainTarget, "\x51\x8d\x44\x24\x08", 5);   // push ecx; lea eax,[esp+8] (old RagHitStub)
        }
        if (!legacy) { Log("hit hook (SWAT_FN_BULLET_HIT_HANDLER): entry not recognised - blood/ragdoll bullet reactions left unchanged"); return; }
        Log("hit hook: OLD dsound.dll ragdoll still present - delete dsound.dll from the game folder (ragdoll now lives in SwatLastResortASI.asi)");
        if (!bloodOn) return;   // the old DLL handles ragdoll itself
        memcpy(cur, at, 7);
        uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!cave) { Log("blood splatter: code cave allocation failed"); return; }
        uint8_t code[64];
        int n = 0;
        // Entered with the original entry state: run the helper, restore ecx/esp, jump to the existing stub.
        code[n++] = 0x83; code[n++] = 0xec; code[n++] = 0x04;          // sub esp,4 (alignment)
        code[n++] = 0x51;                                             // push ecx (save bullet record; helper clobbers it)
        for (int k = 0; k < 5; k++) { code[n++] = 0xff; code[n++] = 0x74; code[n++] = 0x24; code[n++] = 0x1c; }   // push dword [esp+28]: wz, wy, wx, flag, char
        code[n++] = 0x51;                                             // push ecx (bullet record arg)
        code[n++] = 0xe8; *(int32_t*)(code + n) = (int32_t)((uintptr_t)&QoLBloodHit - (uintptr_t)(cave + n + 4)); n += 4;
        code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x18;          // add esp,24 (helper args)
        code[n++] = 0x59;                                             // pop ecx (bullet record)
        code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x04;          // add esp,4 (alignment)
        code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(chainTarget - (uintptr_t)(cave + n + 4))); n += 4;
        memcpy(cave, code, n);
        FlushInstructionCache(GetCurrentProcess(), cave, n);
        uint8_t patch[7] = {0xe9, 0, 0, 0, 0, 0x90, 0x90};
        *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (uintptr_t)(at + 5));
        if (!Patch(SWAT_FN_BULLET_HIT_HANDLER, cur, patch, 7)) { Log("blood splatter: entry patch failed"); return; }
        Log("blood splatter: shot officers leave wall splatter too (chained onto the old ragdoll hit hook)");
        return;
    }
    if (!bloodOn) { RagdollInstallHitDetour(); return; }   // ragdoll-only: standalone detour (ragdoll.cpp)
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("hit hook: code cave allocation failed"); return; }
    uint8_t code[160];
    int n = 0;
    if (!ragOn) {
        // blood only: the original cave, plus ecx save/restore in the pad slot
        // (QoLBloodHit is __cdecl and clobbers ecx; the handler body reads its
        // Vec3* from ecx - without the restore it intermittently faults at
        // handler+0x69 fsub [ebx+8] with ebx=0, e.g. attract-mode fire).
        code[n++] = 0x6a; code[n++] = 0xff;                          // push -1 (replicated)
        code[n++] = 0x68; *(int32_t*)(code + n) = SWAT_FN_SEH_BULLET_HIT; n += 4;   // push SEH handler (replicated)
        code[n++] = 0x83; code[n++] = 0xec; code[n++] = 0x04;          // sub esp,4 (alignment for the C callee)
        code[n++] = 0x89; code[n++] = 0x0c; code[n++] = 0x24;          // mov [esp],ecx (save bullet record)
        for (int k = 0; k < 5; k++) { code[n++] = 0xff; code[n++] = 0x74; code[n++] = 0x24; code[n++] = 0x20; }   // push dword [esp+32]: wz, wy, wx, flag, char
        code[n++] = 0x51;                                             // push ecx (bullet record)
        code[n++] = 0xe8; *(int32_t*)(code + n) = (int32_t)((uintptr_t)&QoLBloodHit - (uintptr_t)(cave + n + 4)); n += 4;
        code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x18;          // add esp,24 (helper args)
        code[n++] = 0x8b; code[n++] = 0x0c; code[n++] = 0x24;          // mov ecx,[esp] (bullet record restored)
        code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x04;          // add esp,4 (alignment)
        code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(at + 7) - (uintptr_t)(cave + n + 4)); n += 4;
    } else {
        // Both: frame at [esp] = bullet, [esp+4..20] = char,flag,wx,wy,wz copies.
        // Frame 0x24 keeps both call alignments identical to the old separate caves
        // (blood: esp-68 at call; ragdoll: esp-52 with the +8 pad below).
        code[n++] = 0x6a; code[n++] = 0xff;                          // push -1 (replicated)
        code[n++] = 0x68; *(int32_t*)(code + n) = SWAT_FN_SEH_BULLET_HIT; n += 4;   // push SEH handler (replicated)
        code[n++] = 0x83; code[n++] = 0xec; code[n++] = 0x24;          // sub esp,0x24 (frame)
        code[n++] = 0x89; code[n++] = 0x0c; code[n++] = 0x24;          // mov [esp],ecx (save bullet)
        for (int k = 0; k < 5; k++) {
            code[n++] = 0x8b; code[n++] = 0x44; code[n++] = 0x24; code[n++] = (uint8_t)(48 + 4 * k);   // mov eax,[esp+48+4k] (orig args)
            code[n++] = 0x89; code[n++] = 0x44; code[n++] = 0x24; code[n++] = (uint8_t)(4 + 4 * k);    // mov [esp+4+4k],eax (copies)
        }
        for (int k = 0; k < 5; k++) { code[n++] = 0xff; code[n++] = 0x74; code[n++] = 0x24; code[n++] = 0x14; }   // push dword [esp+20]: wz,wy,wx,flag,char (sliding)
        code[n++] = 0xff; code[n++] = 0x74; code[n++] = 0x24; code[n++] = 0x14;   // push dword [esp+20] (saved bullet)
        code[n++] = 0xe8; *(int32_t*)(code + n) = (int32_t)((uintptr_t)&QoLBloodHit - (uintptr_t)(cave + n + 4)); n += 4;
        code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x18;          // add esp,24
        code[n++] = 0x83; code[n++] = 0xec; code[n++] = 0x08;          // sub esp,8 (pad: ragdoll call alignment)
        code[n++] = 0x8d; code[n++] = 0x44; code[n++] = 0x24; code[n++] = 0x0c;   // lea eax,[esp+12] (&args copy)
        code[n++] = 0x50;                                             // push eax (args)
        code[n++] = 0xff; code[n++] = 0x74; code[n++] = 0x24; code[n++] = 0x0c;   // push dword [esp+12] (saved bullet)
        code[n++] = 0xe8; *(int32_t*)(code + n) = (int32_t)((uintptr_t)&RagOnHit - (uintptr_t)(cave + n + 4)); n += 4;
        code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x08;          // add esp,8 (args)
        code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x08;          // add esp,8 (pad)
        code[n++] = 0x8b; code[n++] = 0x0c; code[n++] = 0x24;          // mov ecx,[esp] (bullet restored for the original body)
        code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x24;          // add esp,0x24 (frame)
        code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(at + 7) - (uintptr_t)(cave + n + 4)); n += 4;
    }
    memcpy(cave, code, n);
    FlushInstructionCache(GetCurrentProcess(), cave, n);
    uint8_t patch[7] = {0xe9, 0, 0, 0, 0, 0x90, 0x90};
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (uintptr_t)(at + 5));
    if (!Patch(SWAT_FN_BULLET_HIT_HANDLER, cur, patch, 7)) { Log("hit hook: entry patch failed"); return; }
    Log(ragOn ? "hit hook: blood-wall splatter + ragdoll bullet push merged on the bullet-hit handler"
              : "blood splatter: shot officers leave wall splatter too (QoL)");
}

// ---- current mission scene name -----------------------------------------------------------
// FUN_00428540 opens the mission scene ("<scene>.scn" through the file manager). Entry cave:
// copy the scene name from the mission info struct (+0x18) before the engine frees it, so
// qol_cells can load the running mission without a file name.
extern "C" void QoLNoteSceneName(const char* name);
static void PatchSceneName() {
    uint8_t* at = (uint8_t*)SWAT_FN_OPEN_SCENE;
    static const uint8_t expect[6] = {0x81, 0xec, 0xfc, 0x00, 0x00, 0x00};   // sub esp,0xfc
    if (!Bytes(SWAT_FN_OPEN_SCENE, expect, 6)) { Log("scene name: this swat.exe build is not recognised - left unchanged"); return; }
    uint8_t* cave = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { Log("scene name: code cave allocation failed"); return; }
    uint8_t code[48];
    int n = 0;
    memcpy(code + n, expect, 6); n += 6;                                  // sub esp,0xfc (replicated)
    code[n++] = 0x8b; code[n++] = 0x84; code[n++] = 0x24;                 // mov eax,[esp+0x104] = param_2
    *(int32_t*)(code + n) = 0x104; n += 4;
    code[n++] = 0x8b; code[n++] = 0x48; code[n++] = 0x18;                 // mov ecx,[eax+0x18] (scene name)
    code[n++] = 0x83; code[n++] = 0xec; code[n++] = 0x0c;                 // sub esp,0xc (16-byte alignment)
    code[n++] = 0x51;                                                   // push ecx
    code[n++] = 0xe8; *(int32_t*)(code + n) = (int32_t)((uintptr_t)&QoLNoteSceneName - (uintptr_t)(cave + n + 4)); n += 4;
    code[n++] = 0x83; code[n++] = 0xc4; code[n++] = 0x10;                 // add esp,0x10
    code[n++] = 0xe9; *(int32_t*)(code + n) = (int32_t)((uintptr_t)(at + 6) - (uintptr_t)(cave + n + 4)); n += 4;
    memcpy(cave, code, n);
    FlushInstructionCache(GetCurrentProcess(), cave, n);
    uint8_t patch[6] = {0xe9, 0, 0, 0, 0, 0x90};
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)cave - (uintptr_t)(at + 5));
    if (!Patch(SWAT_FN_OPEN_SCENE, expect, patch, 6)) { Log("scene name: patch failed"); return; }
    Log("scene name: mission scene name recorded at load (qol_cells works without a file name)");
}

void GameFixInstall() {
    static bool done = false;
    if (done) return;
    done = true;
    if (!g_cfg.gameFixes) { Log("game adjustments skipped ([Game] Enabled=0)"); return; }
    if (g_cfg.argSSW > 0) {   // -screensize: write the globals/fields the engine parser was supposed to (it discards the ints)
        *(int*)SWAT_G_SCREENSIZE_W = g_cfg.argSSW;
        *(int*)SWAT_G_SCREENSIZE_H = g_cfg.argSSH;
        uint8_t* eng = *(uint8_t**)SWAT_G_ENGINE;
        if (eng && Readable(eng, 0x53c)) { *(int*)(eng + 0x534) = g_cfg.argSSW; *(int*)(eng + 0x538) = g_cfg.argSSH; }
        Log("arguments: -screensize %dx%d (native display size)", g_cfg.argSSW, g_cfg.argSSH);
    }
    InstallFovPatch();   // no-op unless Misc kept a field of view (fov is zeroed otherwise)
    if (g_cfg.visualPatches && g_cfg.lightmap32) PatchLightmap32();  // page converter loop must match the flipped surfaces
    if (g_cfg.visualPatches && g_cfg.texture32) PatchTexture32();    // diffuse texture converters (8888)
    if (g_cfg.visualPatches && g_cfg.menu32) PatchMenu32();          // sprite/menu bitmap converters (8888)
    if (g_cfg.gameplay) {   // chord machinery (keybind labels, cfg save, capture messages)
        PatchKeybindDisplay();
        PatchBucketGuard();
        PatchResetChords();
        PatchCfgSave();
        PatchPromptMsg();
    }
    if (g_cfg.debug) PatchSceneName();   // mission scene name for qol_cells
    PatchHitHooks();   // blood-wall + ragdoll bullet push (merged; gates inside)
    PatchDecalLog();   // bullet-path DECAL_SPAWN correction for the ShootDistance replacement
    PatchCharStartCountReset(); // reset mission-wide suspect/civilian char_start counters
    PatchCharStartCountFinish(); // spawn the mission-wide selections at the epilogue
    PatchCharStartLog();   // char_start spawn inventory (Skin/Type/TargetName)
    PatchCharPick();       // random variant pick inside the char_start spawn loop
    if (g_cfg.misc) {
        PatchTextureLimit();
        PatchDrawDistance();
    }
    if (g_cfg.visualPatches) PatchModeFilter();
    HookSetMode();   // menu-mode forcing follows [LastResort] MenuResolution, not VisualPatches (mission forcing inside still respects a forced-to-game missionRes)
    // movie time-format patch: renderer-owned now (api.cpp RendererInstallMovieFix)
}
