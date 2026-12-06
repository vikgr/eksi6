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
