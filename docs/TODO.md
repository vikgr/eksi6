# eksi6 — to-do

## 📋 Vik to provide

| # | What | Why it matters | Status |
|---|---|---|---|
| 1 | ~~Wheel diameter~~ → measured ≈ 165 mm (6.5″) | 2.5 km/h ≈ 80 rpm, 5 km/h ≈ 160 rpm | ✅ done |
| 2 | ~~Controller terminal photo~~ → manual received, wires mapped ([07](07-controller-wiring.md)) | Throttle green, reverse white, brake white, switch lock | ✅ done |
| 3 | Controllers: **36/48 V, 350 W** (advertised, no current figure). Assumed **~10 A continuous, ~15 A limit**. Verify with an inline DC wattmeter during the loaded test | Decides slopes and turning with 250 kg | ⏳ assumed |
| 4 | **Instrument wire test**: with one wheel spinning, measure the fine green instrument wire (V and Hz) at 2 speeds | Speed feedback for holding speed under load | ⏳ open |
| 5 | ~~Battery~~ → 2× Makita 18 V 5 Ah in series (later 4, Milwaukee on a new model); has adapters for both | Power system designed ([06](06-power-system.md)) | ✅ done |
| 6 | ~~Deck size~~ ~400 × 830 mm · ~~ground clearance~~ 65 mm · ~~payload~~ **250 kg** (~50 kg per wheel) | Load check done ([05](05-speed-and-torque.md)) | ✅ done |
| 7 | ~~Concept image~~ | Added as `docs/images/eksi6-concept.png` | ✅ done |
| 8 | **Order the parts** in the shopping list ([02](02-bill-of-materials.md)) | ESP32 steering | ⏳ ordering |
| 9 | **Which DS-600 switches are CH3 and CH4** (read in the Serial Monitor) | ARM and turtle/rabbit mapping | ⏳ at first test |
| 10 | **Track width**: centre of left wheel to centre of right wheel | Confirms turning geometry (≈ 1:1 looks good) | ⏳ open |
| 11 | ~~Wheel spacing~~ → as built: ~240 mm pitch, wheels outside the 830 mm frame | Turning ratio ≈ 1, good | ✅ done |
| 12 | ~~Numbering~~ 1–3 left (front → rear), 4–6 right ✅ · "OK" marks = power-on test only, **learning still to do** (see build steps) | Direction setup | ✅ answered |
| 13 | **Where will it drive?** Floors only, or outdoor paths? Steepest slope? Does it need to turn on the spot when loaded? | Turning, braking and tyre choice for 250 kg | ⏳ open |

## 🔧 Build / test steps

- [x] Power-on test of all 6 controllers ("OK" marks)
- [x] Throttle test controllers 1–3: 1 and 2 forward, **3 backwards** (2 Dec)
- [x] All 6 wheels on the scooter throttle: driving forward and backwards works (4 Dec)
- [ ] Learning procedure on all 6 controllers (wheels turn chassis-forward); fixes controller 3
- [ ] Label every small wire pair (reverse vs brake are both white/black)
- [ ] Bench test one controller with a potentiometer; test the three-speed LOW setting
- [ ] Flash the firmware (PlatformIO: `pio run -e esp32 -t upload`)
- [ ] Receiver + ESP32 on USB, check the channels
- [ ] Left side on stands → fix directions → right side
- [ ] Calibrate `OUT_AT_RABBIT` so full trigger in rabbit = 5 km/h (≈160 rpm on 6.5″)
- [ ] Check the smooth start/stop feel, tune `ACCEL_KMH_S` / `DECEL_KMH_S` / `JERK_KMH_S2`
- [ ] Check the battery voltage reading against a multimeter (`DIV_RATIO`)
- [ ] Failsafe test (transmitter off)
- [ ] First drive on the ground: empty → 50 kg → 150 kg → 250 kg; measure coasting distance, motor temperature, battery use
- [ ] Lower the middle axle 5–8 mm (easier turning under load)

- [x] Reverse found: pad F3 → GND (7 Dec), verified on 2nd controller
- [ ] Solder F3 wire on all 6 controllers → BS107 L (1-2-3) / R (4-5-6)
- [ ] Redo learning on controller 1

## 💻 Claude to do (after inputs above)

- [ ] Closed-loop input: pick the speed signal (instrument wire or hall tap) after test #4
- [ ] Closed-loop speed control (hall / speed-pulse feedback): holds 2.5 / 5 km/h under load
- [ ] Deck plate and battery bay drawing (deck size, clearance and payload now known)
- [ ] Custom remote: ESP-NOW protocol, joystick/button layout, housing concept
- [ ] Braking concept for 250 kg: regen/EABS controllers or electromagnetic parking brakes (after the coasting test)
- [ ] Firmware: limit spot turns under heavy load (turn in arcs)
- [ ] 3D-printed battery bay with swappable Makita / Milwaukee adapter plates
- [ ] Stage 2 batteries: ideal-diode modules for 2S2P

## ✅ Done

- [x] Wiring plan, diagrams, whiteboard, tablet PDF
- [x] Firmware: skid steer, ARM, failsafe, turtle/rabbit (max 5 km/h)
- [x] Smooth S-curve start/stop in both modes
- [x] GitHub repo set up
- [x] Concept image, deck 400 × 800 mm, top layout and skid-steer geometry
- [x] Power system: Makita 2S / 2S2P, per-pack low-voltage protection in firmware
- [x] Controller wiring mapped from the manual; brake line in firmware (D23)
- [x] Wheel 165 mm, frame 830 mm, as-built layout
- [x] Firmware compiles (esp32 + s3), PlatformIO project + GitHub Actions build

## HOTRC remote on web firmware (build 23, 2026-12-13)
- [x] Receiver input on left strip: CH1→P0, CH2→P4, CH3→P17, CH4→P5, + → 5V, − → SD0 (docs/10-hotrc-remote.md)
- [x] Turtle 1 km/h / rabbit 3 km/h, ARM on CH3, failsafe on signal loss, remote has priority over the page
- [x] Page settings saved in ESP flash
- [ ] Wire receiver, test with wheels in the air, check wheel/trigger direction
- [ ] Do the km/h check (count wheel turns in 10 s)
- [ ] Later: speed feedback from the controllers' speed-pulse wire for real km/h
