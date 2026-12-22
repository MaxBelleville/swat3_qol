#pragma once
// Crash minidump capture. When enabled, the unhandled-exception filter
// writes a minidump (MiniDumpNormal) of the crashing process to
//   <game>\dumps\crash_<date>_<time>_<pid>_<code>.dmp
// so the crash can be analysed statically (Rizin opens minidumps; map
// addresses with the named project).
// Configure in swat3d11.ini:
//   [Crash]
//   MiniDump=1        ; 0 (default) = off
// Called from the plugin's unhandled-exception filter; the ASI log still
// receives the register/stack dump as before.
void CrashDumpInit();                                  // read [Crash] MiniDump (after ConfigLoad)
void CrashDumpWrite(EXCEPTION_POINTERS* e, const char* tag);
