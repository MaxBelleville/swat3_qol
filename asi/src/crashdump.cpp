// Crash minidump capture for the exception filters.
//
// Writes a minidump (threads, stacks, module list, exception) through
// dbghelp.dll loaded at crash time, so the plugin keeps no hard dependency
// on it. The write runs on a helper thread with a timeout: dbghelp can hang
// or fault inside an already-corrupt process, and that must not stop the
// register/stack log or leave no trace at all.
//
// Rizin can open the .dmp directly; with the named project (swat-namedNNN)
// the crashing stack maps to our function names statically.
#include "common.h"
#include "symbols.h"
#include "crashdump.h"
#include <dbghelp.h>
#include <stdio.h>

static int g_dumpEnabled;

typedef BOOL (WINAPI *MiniDumpWriteDumpFn)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE,
    PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);

void CrashDumpInit() {
    g_dumpEnabled = IniInt("Crash", "MiniDump", 0) != 0;
    if (g_dumpEnabled) Log("crash: minidump capture enabled");
    else Log("crash: minidump capture off ([Crash] MiniDump)");
}

struct DumpJob {
    HANDLE file;
    EXCEPTION_POINTERS* e;
    DWORD threadId;
    MiniDumpWriteDumpFn write;
    BOOL ok;
    DWORD err;
};

static DWORD WINAPI DumpThread(void* p) {
    DumpJob* j = (DumpJob*)p;
    MINIDUMP_EXCEPTION_INFORMATION mei;
    mei.ThreadId = j->threadId;
    mei.ExceptionPointers = j->e;
    mei.ClientPointers = FALSE;
    j->ok = j->write(GetCurrentProcess(), GetCurrentProcessId(), j->file,
                    (MINIDUMP_TYPE)(MiniDumpNormal | MiniDumpWithThreadInfo),
                    (j->e && j->e->ExceptionRecord) ? &mei : nullptr, nullptr, nullptr);
    j->err = j->ok ? 0 : GetLastError();
    return 0;
}

void CrashDumpWrite(EXCEPTION_POINTERS* e, const char* tag) {
    if (!g_dumpEnabled) return;
    static volatile LONG busy;
    if (InterlockedExchange(&busy, 1)) { Log("crash: %s dump skipped (one already in progress)", tag); return; }

    char dir[MAX_PATH];
    strcpy(dir, g_dir);
    strcat(dir, "dumps");
    CreateDirectoryA(dir, nullptr);

    SYSTEMTIME st;
    GetLocalTime(&st);
    DWORD code = e && e->ExceptionRecord ? e->ExceptionRecord->ExceptionCode : 0;
    char path[MAX_PATH];
    for (int i = 0; i < 100; i++) {
        if (i == 0)
            sprintf(path, "%s\\crash_%04d%02d%02d_%02d%02d%02d_%lu_%08lx.dmp", dir,
                    st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                    (unsigned long)GetCurrentProcessId(), (unsigned long)code);
        else
            sprintf(path, "%s\\crash_%04d%02d%02d_%02d%02d%02d_%lu_%08lx_%d.dmp", dir,
                    st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                    (unsigned long)GetCurrentProcessId(), (unsigned long)code, i);
        path[sizeof(path) - 1] = 0;
        if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) break;
    }
    Log("crash: writing %s minidump to %s", tag, path);   // logged first: a hang still leaves a trace

    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        Log("crash: cannot create dump %s (error %lu)", path, GetLastError());
        InterlockedExchange(&busy, 0);
        return;
    }
    HMODULE dbg = LoadLibraryA("dbghelp.dll");
    MiniDumpWriteDumpFn write = dbg ? (MiniDumpWriteDumpFn)GetProcAddress(dbg, "MiniDumpWriteDump") : nullptr;
    if (!write) {
        Log("crash: dbghelp/MiniDumpWriteDump unavailable - no dump written");
        CloseHandle(file);
        InterlockedExchange(&busy, 0);
        return;
    }
    DumpJob job = { file, e, GetCurrentThreadId(), write, FALSE, 0 };
    bool done = false;
    HANDLE th = CreateThread(nullptr, 0, DumpThread, &job, 0, nullptr);
    if (th) {
        if (WaitForSingleObject(th, 20000) == WAIT_OBJECT_0) done = true;
        else { Log("crash: minidump write for %s timed out - abandoning it", tag); TerminateThread(th, 0); }
        CloseHandle(th);
    } else {
        DumpThread(&job);
        done = true;
    }
    CloseHandle(file);
    if (done) {
        if (job.ok) Log("crash: %s minidump written to %s", tag, path);
        else Log("crash: MiniDumpWriteDump failed (error %lu) for %s", job.err, path);
    }
    InterlockedExchange(&busy, 0);
}
