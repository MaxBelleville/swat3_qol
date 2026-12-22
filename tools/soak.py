#!/usr/bin/env python3
"""Soak-test harness for SWAT 3 boots: deploy a config, boot the game N
times, kill it after a timeout, and report per-run survival + crash
signatures. Backs up everything it touches (DLLs, INIs, swat.cfg,
plugins folder) and restores it all afterwards, even on failure.

Examples (from the repo root, on Windows):
  python3 tools/soak.py --runs 10                     # menu idle, full stack, defaults
  python3 tools/soak.py --runs 6 --mission missiona   # straight into a mission
  python3 tools/soak.py --runs 6 --ini Gameplay.ManualMode.Enabled=0 --ini Multiplayer.RandomMission=0
  python3 tools/soak.py --runs 3 --no-asi             # renderer only
  python3 tools/soak.py --runs 3 --loader-debug --crashdumps   # loader log + minidumps on crash

Exit code 0 iff every run survived the full timeout with no crash lines.
Crashed runs preserve their logs under tools/soak-runs/<timestamp>-run<i>/.
WARNING: this launches the real game (window opens); each run holds it
for --seconds (default 12 menu / 25 mission) then kills it.
"""
import argparse, os, pathlib, re, shutil, subprocess, sys, tempfile, time
from pathlib import Path

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_GAME = Path(r"C:\Games\Steam\steamapps\common\SWAT 3 Tactical Game of the Year Edition")
SNAP_FILES = ["ddraw.dll", "dsound.dll", "winmm.dll", "swat3d11.ini", "swat3ragdoll.ini", "swat.cfg", "Swat.ini"]
EXC_RE = re.compile(r"(UNHANDLED:|=== CRASH:)")
FATAL_RE = re.compile(r"(FATAL: .*)")


def newest_log(path):
    """The fixed-name log if present, else the newest <name>-HHMMSS.log variant."""
    if path.exists():
        return path
    cands = sorted(path.parent.glob(path.stem + "-*" + path.suffix),
                   key=lambda q: q.stat().st_mtime) if path.parent.exists() else []
    return cands[-1] if cands else path


def log_lines(path):
    try:
        return newest_log(path).read_text(errors="replace").splitlines()
    except OSError:
        return []


def crash_signature(game, dump_before):
    """First exception line from ASI/renderer logs, or a fresh loader dump
    summary, or None. (Our vectored crash filter also logs SEH-recovered
    faults the game survives - callers decide by survival, see main.)"""
    for name in ("plugins/SwatLastResortASI.log", "swat3d11.log"):
        for ln in log_lines(game / name):
            if EXC_RE.search(ln):
                return ln.strip()[:160]
    dumps = sorted((game / "CrashDumps").glob("*.log"), key=lambda p: p.stat().st_mtime) if (game / "CrashDumps").exists() else []
    fresh = [d for d in dumps if str(d) not in dump_before]
    if fresh:
        for ln in log_lines(fresh[-1]):
            if ln.strip().startswith(("Crash:", "Location:")):
                return "loaderdump: " + ln.strip()[:150]
        return f"loaderdump: {fresh[-1].name}"
    return None


def fatal_signature(game):
    for name in ("plugins/SwatLastResortASI.log", "swat3d11.log"):
        for ln in log_lines(game / name):
            m = FATAL_RE.search(ln)
            if m:
                return m.group(0).strip()[:160]
    return None


def ini_set(path, section, key, value):
    lines = path.read_text(errors="replace").splitlines()
    cur, done = "", False
    out = []
    for ln in lines:
        s = ln.strip()
        if s.startswith("[") and s.endswith("]"):
            if cur == section and not done:
                out.append(f"{key}={value}")
                done = True
            cur = s[1:-1].strip()
        elif cur == section and not done and re.match(rf"{re.escape(key)}\s*=", s) and not s.startswith(";"):
            out.append(f"{key}={value}")
            done = True
            continue
        out.append(ln)
    if not done:
        if cur == section:
            out.append(f"{key}={value}")
        else:
            out += ["", f"[{section}]", f"{key}={value}"]
    path.write_text("\r\n".join(out) + "\r\n")


def snapshot(game, snap):
    snap.mkdir(parents=True, exist_ok=True)
    state = {}
    for name in SNAP_FILES:
        src = game / name
        state[name] = src.exists()
        if src.exists():
            shutil.copy2(src, snap / name)
    if (game / "plugins").exists():
        shutil.copytree(game / "plugins", snap / "plugins")
        state["plugins"] = True
    else:
        state["plugins"] = False
    return state


def restore(game, snap, state):
    for name in SNAP_FILES:
        dst = game / name
        if state.get(name):
            shutil.copy2(snap / name, dst)
        elif dst.exists():
            dst.unlink()
    plugins = game / "plugins"
    if state.get("plugins"):
        if plugins.exists():
            shutil.rmtree(plugins)
        shutil.copytree(snap / "plugins", plugins)
    elif plugins.exists():
        shutil.rmtree(plugins)


def game_running(exe_name):
    try:
        out = subprocess.run(["tasklist", "/FI", f"IMAGENAME eq {exe_name}", "/NH"],
                             capture_output=True, text=True, timeout=10).stdout
        return exe_name.lower() in out.lower()
    except Exception:
        return False


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game-dir", default=str(DEFAULT_GAME))
    ap.add_argument("--exe", default=None, help="game exe name (default: swat_original.exe if present, else swat.exe)")
    ap.add_argument("--runs", type=int, default=5)
    ap.add_argument("--seconds", type=float, default=None, help="per-run hold time (default 12, or 25 with --mission)")
    ap.add_argument("--mission", metavar="MAP", help="boot straight into this map via [Arguments] Map=")
    ap.add_argument("--ini", action="append", default=[], metavar="Section.Key=Value",
                    help="INI edit applied to the deployed swat3d11.ini (repeatable)")
    ap.add_argument("--ddraw", default=str(ROOT / "renderer" / "build" / "ddraw.dll"), help="renderer DLL to deploy")
    ap.add_argument("--asi", action="store_true", default=True, help="deploy loader + SwatLastResortASI.asi (default)")
    ap.add_argument("--no-asi", dest="asi", action="store_false")
    ap.add_argument("--dsound", choices=["keep", "none"], default="keep",
                    help="keep the folder's dsound.dll, or remove it for the run")
    ap.add_argument("--loader-debug", action="store_true", help="deploy global.ini with DebugLog=1 (WINMM.log)")
    ap.add_argument("--crashdumps", action="store_true", help="create the CrashDumps folder so the loader writes minidumps")
    ap.add_argument("--keep-all-logs", action="store_true", help="preserve logs for survived runs too")
    args = ap.parse_args()

    game = Path(args.game_dir)
    exe_name = args.exe or ("swat_original.exe" if (game / "swat_original.exe").exists() else "swat.exe")
    exe = game / exe_name
    if not exe.exists():
        print(f"soak: game exe not found: {exe}", file=sys.stderr)
        return 2
    if game_running(exe_name):
        print(f"soak: {exe_name} is already running - close it first", file=sys.stderr)
        return 2
    seconds = args.seconds if args.seconds is not None else (25.0 if args.mission else 12.0)

    snap = Path(tempfile.mkdtemp(prefix="swat-soak-"))
    state = snapshot(game, snap)
    results = []
    try:
        # ---- deploy ----
        shutil.copy2(args.ddraw, game / "ddraw.dll")
        if args.dsound == "none" and (game / "dsound.dll").exists():
            (game / "dsound.dll").unlink()
        if args.asi:
            loader = ROOT / "asi" / "loader" / "winmm.dll"
            asi = ROOT / "asi" / "build" / "SwatLastResortASI.asi"
            if not loader.exists() or not asi.exists():
                print("soak: loader/ASI not built (asi/loader/winmm.dll, asi/build/SwatLastResortASI.asi)", file=sys.stderr)
                return 2
            shutil.copy2(loader, game / "winmm.dll")
            (game / "plugins").mkdir(exist_ok=True)
            shutil.copy2(asi, game / "plugins" / "SwatLastResortASI.asi")
            (game / "plugins" / "global.ini").write_text(
                "[GlobalSets]\r\nDebugLog=%d\r\n" % (1 if args.loader_debug else 0))
        ini = game / "swat3d11.ini"
        if not ini.exists():
            shutil.copy2(ROOT / "renderer" / "dist" / "swat3d11.ini", ini)
        for spec in args.ini:
            lhs, _, val = spec.partition("=")
            section, _, key = lhs.rpartition(".")
            if not section or not key:
                print(f"soak: bad --ini {spec!r} (want Section.Key=Value)", file=sys.stderr)
                return 2
            ini_set(ini, section, key, val)
        if args.mission:
            ini_set(ini, "Arguments", "Map", args.mission)
        if args.crashdumps:
            (game / "CrashDumps").mkdir(exist_ok=True)

        stamp = time.strftime("%Y%m%d-%H%M%S")
        for i in range(1, args.runs + 1):
            for lf in ("plugins/SwatLastResortASI.log", "swat3d11.log", "WINMM.log"):
                p = game / lf
                if p.parent.exists():
                    for q in ([p] if p.exists() else []) + list(p.parent.glob(p.stem + "-*" + p.suffix)):
                        q.unlink()
            dumps_before = {str(d) for d in (game / "CrashDumps").glob("*.log")} if (game / "CrashDumps").exists() else set()
            proc = subprocess.Popen([str(exe)], cwd=str(game))
            started = time.time()
            deadline = started + seconds
            while time.time() < deadline and proc.poll() is None:
                time.sleep(0.25)
            survived = proc.poll() is None
            if survived:
                proc.terminate()
                try:
                    proc.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=5)
            elapsed = time.time() - started
            sig = crash_signature(game, dumps_before)
            unhandled = any("UNHANDLED:" in ln
                            for lf in ("plugins/SwatLastResortASI.log", "swat3d11.log")
                            for ln in log_lines(game / lf))
            code = proc.returncode
            if survived:
                status = "survived" + (f" (+logged AV: {sig})" if sig else "")
            elif unhandled or (code not in (0, None)):
                status = "CRASH"
                if not sig:
                    sig = fatal_signature(game)
            else:
                status = "exited early (clean)"
                sig = fatal_signature(game) or sig
            results.append((i, status, sig or ""))
            print(f"run {i}: {status} after {elapsed:.1f}s (code {code})"
                  + (f"  [{sig}]" if sig and status == "CRASH" else ""))
            if not status.startswith("survived") or sig or args.keep_all_logs:
                out = ROOT / "tools" / "soak-runs" / f"{stamp}-run{i}"
                out.mkdir(parents=True, exist_ok=True)
                for lf in ("plugins/SwatLastResortASI.log", "swat3d11.log", "WINMM.log"):
                    src = newest_log(game / lf)
                    if src.exists():
                        shutil.copy2(src, out / src.name)
                if (game / "CrashDumps").exists():
                    for d in (game / "CrashDumps").glob("*"):
                        if str(d) not in dumps_before:
                            shutil.copy2(d, out / d.name)
    finally:
        restore(game, snap, state)
        shutil.rmtree(snap, ignore_errors=True)
        print("soak: folder restored")

    crashed = [r for r in results if r[1] == "CRASH"]
    survived_n = sum(1 for r in results if r[1].startswith("survived"))
    print(f"\nsummary: {args.runs} runs, {survived_n} survived, {len(crashed)} crashed, "
          f"{args.runs - survived_n - len(crashed)} exited early")
    sigs = {}
    for _, st, sig in results:
        if st == "CRASH":
            sigs[sig] = sigs.get(sig, 0) + 1
    for sig, n in sorted(sigs.items(), key=lambda kv: -kv[1]):
        print(f"  x{n}: {sig}")
    all_survived = all(r[1].startswith("survived") for r in results)
    print("soak: " + ("OK" if all_survived else "FAILURES PRESENT"))
    return 0 if all_survived else 1


if __name__ == "__main__":
    sys.exit(main())
