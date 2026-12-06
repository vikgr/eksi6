# First test wiring — HOTRC DS-600 → ESP32 → 6 BLDC controllers

**Chassis board:** ESP32-WROOM-32 DevKit, 30-pin, CP2102, USB-C, on a screw-terminal expansion board. It has a DAC on GPIO25/26, so the speed signals need no filters.
**Firmware:** [`firmware/chassis_esp32`](../firmware/chassis_esp32/chassis_esp32.ino)
**Fallback board:** ESP32-S3-DevKitC-1 → [`firmware/chassis_esp32s3`](../firmware/chassis_esp32s3/chassis_esp32s3.ino) (see the end of this page).

## Why the ESP32 sits in between

- The receiver outputs servo PWM (50 Hz, 1000–2000 µs). The controllers want an analog throttle (≈0.8–4.2 V) plus a DIR pin, so wiring the receiver directly does not work.
- Skid steer needs mixing, safe reversing (stop → pause → flip DIR) and a failsafe. The ESP32 does all of that and later becomes the receiver for the custom remote.
- The Raspberry Pi Zero W and Orange Pi Zero are **not** used for motor control (Linux, slow boot, not real-time). They may come later as a companion computer over UART.

## Layout and numbering

The numbers 1–6 are written on the frame and on the controllers:

```
            FRONT
   ┌─────────────────────┐
 (1)  L1          R1   (4)
   │                     │
 (2)  L2          R2   (5)
   │                     │
 (3)  L3          R3   (6)
   └─────────────────────┘
            REAR
```

- **Left side:** controllers 1, 2, 3 (L1–L3) share one speed wire and one reverse wire.
- **Right side:** controllers 4, 5, 6 (R1–R3) share the other pair.

## 1 · Power and ground

![Power and ground](diagrams/power-ground.svg)

| From | To | Notes |
|---|---|---|
| Battery: 2× Makita 18 V 5 Ah in series (A1 + → bus, A1 − → B1 +, B1 − → ground) | See [06-power-system.md](06-power-system.md) | 36 V nominal, 42 V full |
| Battery + | Fuse 40 A → main switch / e-stop → V+ bus bar → V+ of all 6 controllers | ≥12 AWG main, ≥14 AWG per controller |
| Battery − | Ground bar → V− of all 6 controllers | Same gauge |
| After main switch | 5 V buck converter, ≥60 V input | Set to 5.0 V **before** connecting anything |
| Buck 5 V / GND | ESP32 VIN / GND, receiver + / − | |
| Controller **switch lock** (fine red, each) | Switched + after the main switch, via a 2 A fuse | Turns the controllers on |
| Controller signal GND (each) | Throttle **black** wire → ground bar | Required, otherwise the throttle signal floats |
| Throttle **red** (5 V out, each) | Leave unconnected | Never join several regulators together |
| + bus → 100 kΩ → **D36** → 6.8 kΩ → GND | Battery total voltage | + 100 nF from D36 to GND |
| Middle of the two packs → 100 kΩ → **D39** → 6.8 kΩ → GND | Lower pack voltage | + 100 nF from D39 to GND |

## 2 · Signals

![Signal wiring](diagrams/signals.svg)

| ESP32 pin | Connects to | Function |
|---|---|---|
| D34 | Receiver CH1 signal | Steering wheel |
| D35 | Receiver CH2 signal | Throttle trigger |
| D32 | Receiver CH3 signal | ARM switch |
| D33 | Receiver CH4 signal | Turtle / rabbit switch |
| D25 (DAC) | 1 kΩ → throttle **green** of L1, L2, L3 joined | Left speed |
| D27 | DIR switch → reverse **white** of L1, L2, L3 joined | Left direction |
| D26 (DAC) | 1 kΩ → throttle **green** of R1, R2, R3 joined | Right speed |
| D14 | DIR switch → reverse **white** of R1, R2, R3 joined | Right direction |
| D23 | BRAKE switch (same circuit) → low-level brake **white** of all 6 joined | Motor power off when parked |
| D36 (VP) | Battery divider, total | Low-voltage protection |
| D39 (VN) | Battery divider, middle | Per-pack protection |
| VIN / GND | Buck 5 V / ground bar | Power |

On the green expansion board use the corrected terminal map in section 2b (the board labels are for a 38-pin ESP32). Full connector map of the controllers: [07-controller-wiring.md](07-controller-wiring.md). Leave cruise, high brake, anti-theft, instrument and LCD wires open and insulated.

## 2b · On the green terminal board — corrected map

The expansion board is labelled for a **38-pin** ESP32; ours is a **30-pin** one. Insert it like this, then use the table, **not** every printed label.

![Insert the ESP32](diagrams/esp32-insert.svg)

![Green board wiring](diagrams/green-board-wiring.svg)

![Corrected terminal map](diagrams/esp32-terminal-board.svg)

Before powering anything, multimeter in beep mode: **ESP32 pin GND ↔ terminal "P13"**, **D25 ↔ "P25"**, **VIN ↔ "SD2"**, **EN ↔ "EN"**. If any of these does not beep, stop and report.

**Step 1, the throttle:**

| Controller wire | Terminal (printed label) |
|---|---|
| Green of controllers 1, 2, 3 (joined) → **1 kΩ** → | **P25** |
| Green of controllers 4, 5, 6 (joined) → **1 kΩ** → | **P26** |
| Black of all 6 (joined) | **P13 ⚠** (this terminal is the real GND) |
| Red of all 6 | not connected, insulate each one |

⚠ Do **not** use the terminal printed "GND" between P12 and P13: with this ESP32 it is D13.

Before connecting: with the ESP32 unplugged and the controllers on, measure green → black on one controller. It should read close to 0 V. If it reads ~5 V, stop.

**Step 2, the receiver (ESP32 on USB):**

![Receiver pins](diagrams/receiver-pins.svg)

| F-06A receiver pin | Terminal (printed label) |
|---|---|
| CH1 row, S (signal) | P34 |
| CH1 row, + | **SD2 ⚠** (= VIN, ~4.7 V from USB) |
| CH1 row, − | **P13 ⚠** (= GND) |
| CH2 S | P35 |
| CH3 S | P32 |
| CH4 S | P33 |

- The receiver's blue LED must be **off** (analog servo mode, 50 Hz). If it is on, hold BIND for 3 s.

## 3 · DIR / BRAKE switch — build three times (D27 → left reverse, D14 → right reverse, D23 → brake of all 6)

![DIR switch](diagrams/dir-switch.svg)

```
                           reverse WHITE of L1+L2+L3 (joined)
                                        ▲
                                        │ D (drain)
 ESP32 D27 ──[100 Ω]──●────── G ──► [ 2N7000 ]
                      │                 │ S (source)
                   [100 kΩ]             │
                      │                 │
                     GND ───────────── GND
```

- ESP32 pin HIGH → transistor ON → DIR pulled to GND → that side reverses.
- The 100 kΩ keeps the transistor off while the ESP32 boots.
- 2N7000 pinout: flat side facing you, legs down → **S · G · D** from left to right.

## Mounting

- ESP32 on its screw-terminal expansion board.
- The resistors and all three 2N7000s go on a small perfboard next to it.
- For the first test on stands, a breadboard with jumper wires is fine.

## Test sequence

0. **Learning procedure** on each controller, so every wheel turns the chassis' forward direction ([07](07-controller-wiring.md)). Then set `INVERT_R = false`.
1. **Bench test one controller.** One motor, wheel in the air, 10 kΩ pot as throttle (ends to throttle red/black, wiper to throttle green). Note the start voltage → `V_START`. Check that shorting reverse white + black reverses the motor, and brake white + black cuts it.
2. **Receiver + ESP32 on USB only.** Bind the transmitter, open Serial Monitor at 115200, check CH1–CH4 read ≈1000–2000, and find which switches are CH3 (ARM) and CH4 (turtle/rabbit).
3. **Left side on stands,** in turtle mode. Flip ARM with the trigger centred, pull gently.
4. **Check directions.** Fix any remaining one with `INVERT_L` / `INVERT_R`.
5. **Add the right side,** check steering.
6. **Smoothness check:** full trigger and release in turtle and rabbit; tune `ACCEL_KMH_S`, `DECEL_KMH_S`, `JERK_KMH_S2`.
7. **Failsafe test:** transmitter off while running → smooth stop within ~2.5 s (the e-stop cuts power instantly).
8. **On the ground:** empty first, then with a load.

## Safety

- Wheels off the ground until directions and failsafe are confirmed.
- Physical e-stop in the battery + line, always reachable.
- Never flip DIR at speed (the firmware already prevents it).

## Fallback: ESP32-S3-DevKitC-1

The S3 has no DAC, so speed is 20 kHz PWM smoothed by an RC filter (4.7 kΩ in series, 4.7 µF to GND) per side.

| Function | S3 pin |
|---|---|
| CH1 / CH2 / CH3 / CH4 | GPIO4 / GPIO5 / GPIO6 / GPIO18 |
| Speed left / right (PWM → filter) | GPIO7 / GPIO15 |
| DIR left / right | GPIO16 / GPIO17 |
| BRAKE (all 6) | GPIO8 |
| Battery total / middle | GPIO1 / GPIO2 |

Avoid GPIO0, 3, 45, 46 (boot), 19/20 (USB), 26–37 (flash/PSRAM), 43/44 (UART0). Needs Arduino-ESP32 core 3.x.
