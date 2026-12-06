# Flash the firmware (Windows, VS Code + PlatformIO)

Printable version: [pdf/eksi6-esp32-setup-guide.pdf](pdf/eksi6-esp32-setup-guide.pdf)

## One-time setup
1. Install **VS Code**, then the **PlatformIO IDE** extension (`Ctrl+Shift+X`). Restart VS Code when it's done.
2. **Update PlatformIO** (version 6.2 or newer is required):
   `%USERPROFILE%\.platformio\penv\Scripts\pio.exe upgrade`, then restart VS Code.
3. Plug in the ESP32 with a **data** USB-C cable. In **Device Manager → Ports** you should see CH340 or CP210x (COMx). If not, install the CH340 (or CP210x) driver.

## Build and upload
4. `git clone https://github.com/vikgr/eksi6.git` (later: `git pull`).
5. VS Code → **File → Open Folder** → `eksi6\firmware`. The first time, PlatformIO downloads the ESP32 tools (2–5 min).
6. Bottom bar: choose **env:esp32** → **✓ Build** → **→ Upload**. If it hangs at `Connecting…`, hold **BOOT** on the ESP32.
7. **Plug icon** = serial monitor (115200). Close it before the next upload.

Command line (without VS Code), from `eksi6\firmware`:
```
%USERPROFILE%\.platformio\penv\Scripts\pio.exe run -e esp32 -t upload
%USERPROFILE%\.platformio\penv\Scripts\pio.exe device monitor -e esp32
```

## Troubleshooting

| Message | Fix |
|---|---|
| `'pio' is not recognized` | Use the VS Code buttons or the full path above |
| `IncompatiblePlatform … PlatformIO Core >=6.2.0` | Run `pio.exe upgrade` (step 2), then restart VS Code |
| `Could not open port` / `Access is denied` | Close the serial monitor |
| `Failed to connect` | Hold BOOT during "Connecting"; try another cable or port |
| `This chip is ESP32, not ESP32-S3` | Choose env:esp32 |
| `sig 0`, CH values don't move | Check receiver wiring, power, binding |
| CH values jump around | Receiver blue LED must be off (analog mode): hold BIND 3 s |
