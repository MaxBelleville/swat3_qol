#pragma once
// Opt-in function-entry tracer. Installs INT3 breakpoints on a configurable
// address list and logs target, return address, stack-scan hints, thread id,
// tick count, registers and the first stack arguments to
//   plugins\ASITrace-HHMMSS.log   (one file per launch)
// Configure in swat3d11.ini:
//   [Trace]
//   Enabled=1
//   Addrs=402610,4059d0,41b950      ; absolute VAs (0x optional; < base treated as RVA)
//   MaxHits=100000
// or with environment variables QOL_TRACE=1 / QOL_TRACE_ADDRS=...
// No-op when disabled. Safe with the game running normally (no debugger).
void TraceInstall();

// Drain queued trace-hit notices into the game console. Call from a safe
// per-frame context (QolPresentFrame); never from the exception handler.
void TracePumpNotices();

// Draw the on-screen hit list (one line per distinct traced target).
// Call from the present callback, after TracePumpNotices.
void TraceDrawOverlay();

// Live control (qol_trace console command). Addresses below the exe base are
// treated as RVAs. TraceList fills up to max armed targets and their hits.
bool TraceArm(uintptr_t addr);
bool TraceDisarm(uintptr_t addr);
void TraceDisarmAll();
int TraceList(uintptr_t* addrs, LONG* hits, int max);

// Nearest registered function symbol for an address ("NAME" or "NAME+off").
// buf must hold at least 64 bytes; buf itself is returned.
const char* TraceSymName(uintptr_t va, char* buf, int n);

// All-function sampler (qol_fn_dump): records unique function starts seen
// in live stack scans, in first-seen order. FnDumpRecord runs from the
// present callback (10 Hz cap). The cursor marks entries already reported
// by `qol_fn_dump recent`.
void FnDumpRecord();
int FnDumpCount();
uintptr_t FnDumpAt(int i);
int FnDumpCursor();
void FnDumpSetCursor(int c);
