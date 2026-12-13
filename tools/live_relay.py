#!/usr/bin/env python3
"""eksi6 live relay: ESP32 -> Fedora laptop -> GitHub branch "live-logs" -> Claude.

Claude cannot reach the ESP32 on your home network, but it can read GitHub.
This script runs on the laptop (same Wi-Fi as the ESP32). Every 20 s it fetches
from the ESP32:
    /trace.csv   last 90 s of commands and outputs per side (10 samples per second)
    /log         the ESP32 event log
    /info        status (IP, Wi-Fi signal, memory, build, link stats)
and force-pushes them as one small commit to the branch "live-logs" of your repo.
Nothing on "main" is touched. The branch never grows (it always holds one commit).

Start:   python3 ~/eksi6/tools/live_relay.py             (ESP found as eksi6.local)
         python3 ~/eksi6/tools/live_relay.py 192.168.0.172
Stop:    Ctrl+C

Needs: git push rights on ~/eksi6 (test: cd ~/eksi6 && git push --dry-run).
"""
import datetime, os, shutil, subprocess, sys, time, urllib.request

ESP = sys.argv[1] if len(sys.argv) > 1 else "eksi6.local"
REPO = os.path.expanduser("~/eksi6")
WORK = os.path.expanduser("~/.eksi6-live")
EVERY_S = 20
FILES = {"trace.csv": "/trace.csv", "events.txt": "/log", "info.json": "/info"}


def run(cmd, cwd):
    return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)


def remote_url():
    r = run(["git", "remote", "get-url", "origin"], REPO)
    if r.returncode != 0:
        sys.exit(f"Cannot read the git remote of {REPO}: {r.stderr.strip()}")
    return r.stdout.strip()


def fetch(path):
    with urllib.request.urlopen(f"http://{ESP}{path}", timeout=8) as r:
        return r.read()


def push_snapshot(url, note):
    if os.path.isdir(os.path.join(WORK, ".git")):
        shutil.rmtree(os.path.join(WORK, ".git"))
    run(["git", "init", "-q", "-b", "live-logs"], WORK)
    run(["git", "add", "-A"], WORK)
    r = run(["git", "-c", "user.name=eksi6-relay", "-c", "user.email=relay@eksi6.local",
             "commit", "-q", "-m", note], WORK)
    if r.returncode != 0:
        return False, r.stderr.strip()
    r = run(["git", "push", "-q", "-f", url, "live-logs:live-logs"], WORK)
    return r.returncode == 0, r.stderr.strip()


def main():
    os.makedirs(WORK, exist_ok=True)
    url = remote_url()
    print(f"eksi6 live relay: ESP {ESP} -> {url} (branch live-logs), every {EVERY_S} s. Ctrl+C stops.")
    n = 0
    while True:
        stamp = datetime.datetime.now().isoformat(timespec="seconds")
        ok_files, errs = 0, []
        for name, path in FILES.items():
            try:
                data = fetch(path)
                with open(os.path.join(WORK, name), "wb") as f:
                    f.write(data)
                ok_files += 1
            except Exception as e:
                errs.append(f"{path}: {type(e).__name__}")
        with open(os.path.join(WORK, "relay.txt"), "w") as f:
            f.write(f"relayed {stamp} from {ESP}\nerrors: {', '.join(errs) or 'none'}\n")
        ok, err = push_snapshot(url, f"live {stamp}")
        n += 1
        status = "pushed" if ok else f"PUSH FAILED: {err[:200]}"
        print(f"{stamp}  got {ok_files}/3 from ESP{'  (' + ', '.join(errs) + ')' if errs else ''}  {status}")
        if not ok and n == 1:
            print("Fix git push rights first (e.g. 'gh auth login' or a personal access token), then start again.")
            sys.exit(1)
        time.sleep(EVERY_S)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nstopped")
