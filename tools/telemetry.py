#!/usr/bin/env python3
"""eksi6 telemetry logger for the laptop (Fedora / any Linux, macOS, Windows).

The ESP32 (web firmware build >= 13) broadcasts a small JSON packet every second
on UDP port 4210, plus an extra packet for every event (Wi-Fi lost, page link lost,
reboot, ...). This script:

  * shows one live status line per second,
  * prints every ESP event with a timestamp,
  * checks every 5 s that the ESP web page answers (HTTP),
  * warns when the ESP goes silent, and when it comes back (and whether it rebooted),
  * writes everything to ~/eksi6-logs/  (CSV + event log) so we can look at it later.

Start:   python3 ~/eksi6/tools/telemetry.py
Fedora firewall (once per boot, or add --permanent):
         sudo firewall-cmd --add-port=4210/udp
Stop:    Ctrl+C  (prints a summary)
"""
import csv, datetime, json, os, socket, sys, threading, time, urllib.request

PORT = 4210
SILENT_AFTER_S = 3.0
HTTP_CHECK_EVERY_S = 5.0

LOGDIR = os.path.expanduser("~/eksi6-logs")
os.makedirs(LOGDIR, exist_ok=True)
day = datetime.date.today().isoformat()
csv_path = os.path.join(LOGDIR, f"telemetry-{day}.csv")
ev_path = os.path.join(LOGDIR, f"events-{day}.log")
FIELDS = ["time", "build", "boot", "up", "ip", "rssi", "heap", "minheap", "temp",
          "page", "gap", "lto", "drops", "ws", "ap", "l", "r", "dl", "dr", "reset", "http_ms"]

RED, GRN, YEL, CYN, DIM, RST = "\033[31m", "\033[32m", "\033[33m", "\033[36m", "\033[2m", "\033[0m"

state = {"last_rx": None, "last": None, "silent": False, "ip": None, "http_ms": "",
         "packets": 0, "silences": 0, "reboots": 0, "http_fail": 0, "started": time.time()}
lock = threading.Lock()


def now_s():
    return datetime.datetime.now().strftime("%H:%M:%S")


def event(msg, colour=YEL):
    line = f"{now_s()}  {msg}"
    print("\r\033[K" + colour + line + RST)
    with open(ev_path, "a") as f:
        f.write(line + "\n")


def status_line(t):
    link = f"{GRN}page ok{RST}" if t.get("page") else f"{DIM}no page{RST}"
    rssi = t.get("rssi", 0)
    rc = GRN if rssi > -67 else (YEL if rssi > -78 else RED)
    return (f"{now_s()}  {t.get('ip')}  up {t.get('up')}s  boot #{t.get('boot')}  "
            f"{rc}{rssi} dBm{RST}  heap {t.get('heap', 0)//1024} kB (min {t.get('minheap', 0)//1024})  "
            f"{t.get('temp')}°C  {link}  slowest {t.get('gap')} ms  timeouts {t.get('lto')}  "
            f"drops {t.get('drops')}  pages {t.get('ws', '?')}  direct {t.get('ap', '?')}  L {t.get('l')}V R {t.get('r')}V  "
            f"http {state['http_ms'] or '-'} ms")


def http_checker():
    while True:
        time.sleep(HTTP_CHECK_EVERY_S)
        ip = state["ip"]
        if not ip:
            continue
        t0 = time.time()
        try:
            with urllib.request.urlopen(f"http://{ip}/info", timeout=3) as r:
                r.read()
            state["http_ms"] = int((time.time() - t0) * 1000)
        except Exception as e:
            state["http_ms"] = ""
            state["http_fail"] += 1
            if not state["silent"]:
                event(f"HTTP check failed ({type(e).__name__}) – UDP still alive, web server not answering", RED)


def hello_sender(sock):
    """Tell the ESP where the laptop is, so it sends telemetry straight here (more reliable than broadcast)."""
    while True:
        ip = state["ip"]
        targets = [ip] if ip else []
        targets.append("255.255.255.255")
        for t in targets:
            try:
                sock.sendto(b"hello", (t, PORT))
            except OSError:
                pass
        time.sleep(2)


def watchdog():
    while True:
        time.sleep(0.5)
        with lock:
            lr = state["last_rx"]
            if lr and not state["silent"] and time.time() - lr > SILENT_AFTER_S:
                state["silent"] = True
                state["silences"] += 1
                last = state["last"] or {}
                event(f"!! ESP SILENT – no telemetry for {SILENT_AFTER_S:.0f} s "
                      f"(last: up {last.get('up')}s, {last.get('rssi')} dBm, heap {last.get('heap')})", RED)


def main():
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    sock.bind(("", PORT))
    new_file = not os.path.exists(csv_path)
    f = open(csv_path, "a", newline="")
    w = csv.DictWriter(f, fieldnames=FIELDS, extrasaction="ignore")
    if new_file:
        w.writeheader()
    print(f"{CYN}eksi6 telemetry – listening on UDP {PORT}. Logs: {LOGDIR}{RST}")
    print(f"{DIM}Nothing showing? Fedora firewall: sudo firewall-cmd --add-port={PORT}/udp{RST}")
    threading.Thread(target=watchdog, daemon=True).start()
    threading.Thread(target=http_checker, daemon=True).start()
    threading.Thread(target=hello_sender, args=(sock,), daemon=True).start()
    try:
        while True:
            data, addr = sock.recvfrom(2048)
            try:
                t = json.loads(data.decode())
            except Exception:
                continue
            with lock:
                if t.get("t") == "ev":
                    event(f"ESP {addr[0]} [{t.get('up')} s]: {t.get('msg')}", CYN)
                    continue
                prev = state["last"]
                if state["silent"]:
                    state["silent"] = False
                    gap = time.time() - state["last_rx"]
                    event(f"ESP back after {gap:.0f} s", GRN)
                if prev and t.get("boot") != prev.get("boot"):
                    state["reboots"] += 1
                    event(f"!! ESP REBOOTED (boot #{t.get('boot')}, reason: {t.get('reset')})", RED)
                if state["ip"] != t.get("ip"):
                    event(f"ESP address: http://{t.get('ip')}", GRN)
                state["ip"] = t.get("ip")
                state["last"] = t
                state["last_rx"] = time.time()
                state["packets"] += 1
                row = dict(t, time=datetime.datetime.now().isoformat(timespec="seconds"),
                           http_ms=state["http_ms"])
                w.writerow(row)
                f.flush()
                sys.stdout.write("\r\033[K" + status_line(t))
                sys.stdout.flush()
    except KeyboardInterrupt:
        if state["ip"]:
            tp = os.path.join(LOGDIR, "trace-" + datetime.datetime.now().strftime("%Y-%m-%d_%H%M%S") + ".csv")
            try:
                with urllib.request.urlopen(f"http://{state['ip']}/trace.csv", timeout=10) as r, open(tp, "wb") as fo:
                    fo.write(r.read())
                print(f"\n{GRN}Drive trace (last 90 s) saved: {tp}{RST}")
            except Exception as e:
                print(f"\n{YEL}Could not download the drive trace: {e}{RST}")
        mins = (time.time() - state["started"]) / 60
        print(f"\n\n{CYN}Summary ({mins:.1f} min): packets {state['packets']}, silences {state['silences']}, "
              f"reboots {state['reboots']}, failed HTTP checks {state['http_fail']}{RST}")
        print(f"Logs: {csv_path}\n      {ev_path}")


if __name__ == "__main__":
    main()
