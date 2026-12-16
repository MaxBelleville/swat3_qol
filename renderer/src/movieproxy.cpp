// Movie player proxy: plays transcoded copies of the game's movies.
//
// The game builds its movie player on DirectShow's AMMultiMediaStream
// (amstream.dll). Every game movie is Indeo 5 (IV50), whose codec modern
// Windows no longer ships, so the graph never decodes anything (blank movie
// area; the time-format call also fails, which gamefix.cpp silences).
// tools/transcode_movies.py converts the movies to MPEG-4 AVI, which the
// stock pipeline plays fine. This proxy sits between the game and the real
// AMMultiMediaStream: everything forwards unchanged except OpenFile, which
// looks for a transcoded copy - first in the extracted cache folder
// swat3_qol_movies\ next to swat.exe, then inside swatavifix.res next to
// swat.exe (a plain zip with a .res name, extracted to the cache on first
// use). With none present - or MovieFix=0 - the behaviour is exactly the
// stock one.
#include "movieproxy.h"
#include "inflate.h"
#include <objbase.h>

CoCreateInstanceFn g_realCoCreateInstance = CoCreateInstance;   // IID_IUnknown body lives in frontend.cpp

// CLSID_AMMultiMediaStream, IID_IAMMultiMediaStream, IID_IMultiMediaStream
static const GUID kClsidAmMultiMediaStream = {0x49c47ce5, 0x9ba4, 0x11d0, {0x82, 0x12, 0x00, 0xc0, 0x4f, 0xc3, 0x2c, 0x45}};
static const GUID kIidIamMultiMediaStream = {0xbebe595c, 0x9a6f, 0x11d0, {0x8f, 0xde, 0x00, 0xc0, 0x4f, 0xd9, 0x18, 0x9d}};
static const GUID kIidImMultiMediaStream = {0xb502d1bc, 0x9a57, 0x11d0, {0x8f, 0xde, 0x00, 0xc0, 0x4f, 0xd9, 0x18, 0x9d}};

// ---- finding / extracting a transcoded copy ---------------------------------------------

static bool FileExists(const wchar_t* path) { return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES; }

static bool NameEqCI(const uint8_t* name, size_t len, const wchar_t* base) {
    size_t blen = wcslen(base);
    if (len != blen) return false;
    for (size_t i = 0; i < len; i++) {
        wchar_t c = (wchar_t)name[i];
        if (c >= L'A' && c <= L'Z') c += 32;
        wchar_t d = base[i];
        if (d >= L'A' && d <= L'Z') d += 32;
        if (c != d) return false;
    }
    return true;
}

static uint16_t Rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t Rd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

// Extracts the entry whose file name matches base from zipPath to destPath.
static bool ExtractFromZip(const wchar_t* zipPath, const wchar_t* base, const wchar_t* destPath) {
    HANDLE h = CreateFileW(zipPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 22 || sz.QuadPart > 128 * 1024 * 1024) { CloseHandle(h); return false; }
    size_t size = (size_t)sz.QuadPart;
    uint8_t* buf = (uint8_t*)malloc(size);
    if (!buf) { CloseHandle(h); return false; }
    DWORD got = 0;
    bool read = ReadFile(h, buf, (DWORD)size, &got, nullptr) && got == size;
    CloseHandle(h);
    if (!read) { free(buf); return false; }
    // End of central directory record, scanned from the tail.
    size_t eocd = SIZE_MAX;
    for (size_t i = size - 22;; i--) {
        if (!memcmp(buf + i, "PK\x05\x06", 4)) { eocd = i; break; }
        if (i == 0 || i < size - 66000) break;
    }
    bool done = false;
    if (eocd != SIZE_MAX) {
        size_t count = Rd16(buf + eocd + 10);
        size_t off = Rd32(buf + eocd + 16);
        for (size_t k = 0; k < count && off + 46 <= size && !done; k++) {
            if (memcmp(buf + off, "PK\x01\x02", 4)) break;
            uint16_t method = Rd16(buf + off + 10);
            uint32_t comp = Rd32(buf + off + 20), uncomp = Rd32(buf + off + 24);
            uint16_t nlen = Rd16(buf + off + 28), elen = Rd16(buf + off + 30), clen = Rd16(buf + off + 32);
            uint32_t local = Rd32(buf + off + 42);
            const uint8_t* name = buf + off + 46;
            size_t baseOff = 0;
            for (size_t i = 0; i < nlen; i++) if (name[i] == '/' || name[i] == '\\') baseOff = i + 1;
            if (NameEqCI(name + baseOff, nlen - baseOff, base) && uncomp > 0 && uncomp < 256 * 1024 * 1024 &&
                (size_t)local + 30 <= size && !memcmp(buf + local, "PK\x03\x04", 4)) {
                size_t dataOff = (size_t)local + 30 + Rd16(buf + local + 26) + Rd16(buf + local + 28);
                if (dataOff + comp <= size) {
                    uint8_t* outBuf = (uint8_t*)malloc(uncomp);
                    bool ok = false;
                    if (outBuf) {
                        if (method == 0 && comp == uncomp) { memcpy(outBuf, buf + dataOff, uncomp); ok = true; }
                        else if (method == 8) ok = inflate_raw(buf + dataOff, comp, outBuf, uncomp) == (int)uncomp;
                    }
                    if (ok) {
                        static wchar_t dir[MAX_PATH * 2]; // static: keeps this frame small (no stack probe needed)
                        lstrcpyW(dir, destPath);
                        wchar_t* bs = dir;
                        for (wchar_t* p = dir; *p; p++) if (*p == L'\\') bs = p;
                        *bs = 0;
                        CreateDirectoryW(dir, nullptr);
                        HANDLE hf = CreateFileW(destPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
                        if (hf != INVALID_HANDLE_VALUE) {
                            DWORD wr = 0;
                            done = WriteFile(hf, outBuf, uncomp, &wr, nullptr) && wr == uncomp;
                            CloseHandle(hf);
                        }
                    }
                    free(outBuf);
                }
            }
            off += 46 + nlen + elen + clen;
        }
    }
    free(buf);
    return done;
}

// Finds a transcoded copy of base (a plain file name). On success outPath
// (MAX_PATH*2 wchar buffer) holds the full path to open. Buffers are static:
// OpenFile only runs on the game thread, and big stack arrays here previously
// faulted past the stack guard page when the first search location missed.
static bool FindMovieFile(const wchar_t* base, wchar_t* outPath) {
    if (!g_cfg.movieFix) return false;
    static wchar_t dir[MAX_PATH];
    static wchar_t cand[MAX_PATH * 2];
    MultiByteToWideChar(CP_ACP, 0, g_dir, -1, dir, MAX_PATH);
    // 1) extracted cache next to swat.exe: swat3_qol_movies\<base>
    lstrcpyW(cand, dir); lstrcatW(cand, L"swat3_qol_movies\\"); lstrcatW(cand, base);
    if (FileExists(cand)) { lstrcpyW(outPath, cand); return true; }
    // 2) extract from swatavifix.res (a zip) next to swat.exe into the cache
    lstrcpyW(outPath, dir); lstrcatW(outPath, L"swat3_qol_movies\\"); lstrcatW(outPath, base);
    lstrcpyW(cand, dir); lstrcatW(cand, L"swatavifix.res");
    if (FileExists(cand) && ExtractFromZip(cand, base, outPath)) {
        Log("movie proxy: extracted %ls from %ls", outPath, cand);
        return true;
    }
    return false;
}

// IAMMultiMediaStream layout (IMultiMediaStream + the AM* methods), with
// opaque pointer types: only the slot order matters for the ABI.
struct IAMMultiMediaStreamIface : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetInformation(DWORD*, int*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMediaStream(const GUID*, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE EnumMediaStreams(long, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetState(int*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetState(int) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTime(long long*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDuration(long long*) = 0;
    virtual HRESULT STDMETHODCALLTYPE Seek(long long) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetEndOfStreamEventHandle(HANDLE*) = 0;
    virtual HRESULT STDMETHODCALLTYPE Initialize(int, DWORD, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetFilterGraph(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetFilter(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE AddMediaStream(IUnknown*, const GUID*, DWORD, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE OpenFile(LPCWSTR, DWORD) = 0;
    virtual HRESULT STDMETHODCALLTYPE OpenMoniker(void*, void*, DWORD) = 0;
    virtual HRESULT STDMETHODCALLTYPE Render(DWORD) = 0;
};

struct MovieProxy : IAMMultiMediaStreamIface {
    IAMMultiMediaStreamIface* real;
    LONG ref = 1;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID r, void** o) override {
        if (!o) return E_POINTER;
        if (r == IID_IUnknown || r == kIidImMultiMediaStream || r == kIidIamMultiMediaStream) {
            *o = static_cast<IAMMultiMediaStreamIface*>(this);
            AddRef();
            return S_OK;
        }
        return real->QueryInterface(r, o);
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref); }
    ULONG STDMETHODCALLTYPE Release() override {
        LONG n = InterlockedDecrement(&ref);
        if (n == 0) {
            real->Release();
            delete this;
            return 0;
        }
        return n;
    }
    HRESULT STDMETHODCALLTYPE GetInformation(DWORD* a, int* b) override { return real->GetInformation(a, b); }
    HRESULT STDMETHODCALLTYPE GetMediaStream(const GUID* a, void** b) override { return real->GetMediaStream(a, b); }
    HRESULT STDMETHODCALLTYPE EnumMediaStreams(long a, void** b) override { return real->EnumMediaStreams(a, b); }
    HRESULT STDMETHODCALLTYPE GetState(int* a) override { return real->GetState(a); }
    HRESULT STDMETHODCALLTYPE SetState(int a) override { return real->SetState(a); }
    HRESULT STDMETHODCALLTYPE GetTime(long long* a) override { return real->GetTime(a); }
    HRESULT STDMETHODCALLTYPE GetDuration(long long* a) override { return real->GetDuration(a); }
    HRESULT STDMETHODCALLTYPE Seek(long long a) override { return real->Seek(a); }
    HRESULT STDMETHODCALLTYPE GetEndOfStreamEventHandle(HANDLE* a) override { return real->GetEndOfStreamEventHandle(a); }
    HRESULT STDMETHODCALLTYPE Initialize(int a, DWORD b, void* c) override { return real->Initialize(a, b, c); }
    HRESULT STDMETHODCALLTYPE GetFilterGraph(void** a) override { return real->GetFilterGraph(a); }
    HRESULT STDMETHODCALLTYPE GetFilter(void** a) override { return real->GetFilter(a); }
    HRESULT STDMETHODCALLTYPE AddMediaStream(IUnknown* a, const GUID* b, DWORD c, void** d) override { return real->AddMediaStream(a, b, c, d); }
    HRESULT STDMETHODCALLTYPE OpenFile(LPCWSTR name, DWORD flags) override {
        if (name) {
            const wchar_t* base = name;
            for (const wchar_t* p = name; *p; p++) if (*p == L'\\' || *p == L'/') base = p + 1;
            wchar_t found[MAX_PATH * 2];
            if (FindMovieFile(base, found)) {
                Log("movie proxy: opening %ls instead of %ls", found, name);
                return real->OpenFile(found, flags);
            }
        }
        return real->OpenFile(name, flags);
    }
    HRESULT STDMETHODCALLTYPE OpenMoniker(void* a, void* b, DWORD c) override { return real->OpenMoniker(a, b, c); }
    HRESULT STDMETHODCALLTYPE Render(DWORD a) override { return real->Render(a); }
};

HRESULT WINAPI MovieHookCoCreateInstance(REFCLSID rclsid, LPUNKNOWN pUnkOuter, DWORD dwClsContext, REFIID riid, LPVOID* ppv) {
    if (!g_cfg.movieFix || pUnkOuter || !(dwClsContext & CLSCTX_INPROC_SERVER) ||
        rclsid != kClsidAmMultiMediaStream || riid != kIidIamMultiMediaStream)
        return g_realCoCreateInstance(rclsid, pUnkOuter, dwClsContext, riid, ppv);
    HRESULT hr = g_realCoCreateInstance(rclsid, pUnkOuter, dwClsContext, riid, ppv);
    if (FAILED(hr) || !ppv || !*ppv) return hr;
    MovieProxy* proxy = new MovieProxy();
    proxy->real = static_cast<IAMMultiMediaStreamIface*>(*ppv);
    *ppv = static_cast<IAMMultiMediaStreamIface*>(proxy);
    Log("movie proxy: AMMultiMediaStream wrapped");
    return hr;
}
