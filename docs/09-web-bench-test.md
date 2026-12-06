# 09 · Wi-Fi bench test (no RC)

Separate firmware `firmware/web_test/web_test.ino` (PlatformIO env `web`) that drives the
two throttle outputs from a web page. Used to find the throttle voltage at which the wheels
start, and to check the green-wire wiring with a multimeter.

```bash
cd ~/eksi6 && git pull && cd firmware
pio run -e web -t upload
pio device monitor -e web      # first start asks for Wi-Fi name + password (stored in flash)
```

- Page: `http://<IP printed in the monitor>` or `http://eksi6.local`
- Type `w` + Enter within 5 s after reset to change Wi-Fi.
- No Wi-Fi → own network `eksi6-test` / `eksi6test`, page at `http://192.168.4.1`
- Safety: heartbeat every 200 ms; no heartbeat for 0.5 s → outputs ramp to 0 V. Ramp 1.5 V/s.
- Back to RC firmware: `pio run -e esp32 -t upload`

## Page (v2)
- 8 arrows (hold to drive) + turn on the spot, STOP. Speed % slider.
- Tuning: start voltage, voltage at 100 %, ramp time (saved in the browser).
- **Hold: find start** — voltage climbs from 0.9 V at 0.1 V/s; release when the wheels start → becomes the start voltage.
- Measured 2026-12-06: wheels turn at 2.0 V (too abrupt); 1.2 V does nothing.

## Reverse without transistors (diode hack, `REVERSE_WITH_DIODE = true`)
Each controller's reverse plug (white + black) reverses when shorted. Black is already GND.

```
 L1/L2/L3 reverse WHITE (joined) ──►|── screw "GND" #2 on right strip (= GPIO27)
 R1/R2/R3 reverse WHITE (joined) ──►|── screw "P13" on right strip   (= GPIO14)
                                   anode  cathode (stripe towards the ESP)
 Any small diode: 1N4148, 1N5817, 1N400x.
```
ESP pin LOW = reverse, floating = forward; the diode keeps the controller's pull-up voltage
(often 5 V) away from the 3.3 V ESP pin. Firmware stops, waits 0.4 s, then flips direction.

## Over-the-air update (no USB)
One last USB upload (`pio run -e web -t upload`) installs the OTA-capable firmware and new
partition table. After that, either:

**A · From PlatformIO (Fedora):**
```bash
sudo firewall-cmd --add-port=45232/tcp     # once per boot (add --permanent to keep it)
cd ~/eksi6 && git pull && cd firmware
pio run -e web_ota -t upload
```
If `eksi6.local` is not found, set `upload_port` in platformio.ini to the ESP's IP.

**B · From the browser:** `pio run -e web` → open `http://eksi6.local/update`
(user `eksi6`, password `eksi6update`) → choose `firmware/.pio/build/web/firmware.bin` → Upload.

Motors are forced off during an update. The RC firmware (`env:esp32`) has no Wi-Fi yet;
plan: merge the web page + OTA into it so one firmware does RC, web and updates.

## Update from the page (no laptop) — from build v3
Every push to `main` makes GitHub Actions build the web firmware and publish it to the release
**web-latest** (`firmware.bin` + `version.txt` = build number).
On the page: **Firmware → Check for update → Install build N**. The ESP downloads the file from
GitHub, flashes itself and reboots (~60 s). Motors are off during the update.
If the download fails, the old firmware keeps running.

Driving (v3): with "Reverse wires are connected" off, backward commands stop that side
instead of driving forward. Diagonals keep the inner side still.
