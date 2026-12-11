# Controller wiring — from the controller's own manual

The controllers are typical e-bike brushless (BLDC) controllers with a learning wire. Photos of the manual: [page 1](images/controller-manual-1.jpg), [page 2](images/controller-manual-2.jpg).

## Box information (translated)

- **Product:** 电动车智能控制器, "e-vehicle intelligent controller". Model printed on the box: **350W**. No current or voltage-cutoff figures.
- **Maker:** 天长市逊亿雅电子有限公司 (Tianchang Xunyiya Electronics Co., Ltd.), Qinlan Town Industrial Park, Tianchang, China.
- **Selling points:** new imported MOSFETs; built-in smart chip, smoother start without hall sensors; matches special-function motors.
- **Tips on the box:**
  1. Never swap + and − on the power or the throttle: red is +, black is −.
  2. Read the setup instructions and wiring diagram before use.
  3. **Do not cut the wires and do not open the cover, otherwise no return or exchange.** → join wires with connectors (Wago / spade / JST), not by cutting the original plugs.
  4. **After wiring, always short the learning wire once**, to match the motor and get full power.
- **Current limit:** not stated anywhere. Planning value **~15 A peak, ~10 A continuous** (typical for 350 W). Measure with an inline wattmeter.

## Numbering

| Controller / wheel | Position | Group |
|---|---|---|
| 1 | left front | L1 |
| 2 | left middle | L2 |
| 3 | left rear | L3 |
| 4 | right front | R1 |
| 5 | right middle | R2 |
| 6 | right rear | R3 |

## What goes where (same for all 6)

![Controller connectors](diagrams/controller-connectors.svg)

| # (manual) | Connector | Wires | Our use |
|---|---|---|---|
| 1 | Motor phases | coarse yellow / green / blue | → motor phases (already done) |
| 2 | Battery power | coarse red / black | → + bus after fuse / ground bar |
| 2 | Switch lock (ignition) | fine red | → **switched +** after the main switch, via a small 2 A fuse. The controller is off without it. |
| 3 | Learning wire | 2 × fine white | short once per motor during setup, then unplug (see below) |
| 4 | Hall connector | red, black, yellow, green, blue | → motor hall plug (already done) |
| 5 | **Throttle ("handle")** | fine red / green / black | **green ← ESP32 speed** (D25 left, D26 right, via 1 kΩ) · **black → common GND** · **red (5 V out): not connected** |
| 6 | **Low-level brake** | fine white / black | **white ← BRAKE 2N7000 (D23)** · black → GND. Shorting cuts motor power. |
| 6 | High-level brake | fine yellow | leave open, insulate |
| 7 | Instrument | fine green (single) | **measure**: possible speed signal for closed-loop control |
| 8 | Cruise control | fine orange / black | **leave open, insulate!** Cruise would hold speed by itself. |
| 9 | Three-speed | fine blue / brown / black | brown + black shorted = **low** (test, see below) |
| 10 | Anti-theft | red/black + red/yellow/blue | leave open, insulate |
| 11 | ~~Reverse~~ | not present on our controllers | **Reverse = pad F3 inside the controller** (see below) |
| 12 | LCD instrument | fine purple | leave open, insulate |

⚠️ Reverse and low-level brake both use a **white + black** pair. Tell them apart by the connector shape and label each wire **before** cutting anything.

## Wiring per side

```
                    ┌──────────── controller L1 ────────────┐
 ESP32 D25 ─[1 kΩ]──┼─► throttle GREEN                      │
 GND ───────────────┼─► throttle BLACK      throttle RED: NC │
 DIR switch (D27) ──┼─► reverse WHITE   (reverse BLACK → GND)│
 BRAKE switch (D23)─┼─► brake WHITE     (brake BLACK  → GND) │
 switched +  ─[2 A]─┼─► switch lock FINE RED                 │
                    └────────────────────────────────────────┘
          L2 and L3: the same wires joined to the same signals.
          Right side: D26 (speed) and D14 (reverse); BRAKE D23 is shared by all 6.
```

## Learning procedure: also fixes the wheel directions

The learning wire teaches the controller its motor's phase and hall order **and which way is "forward"**. Use it to make every wheel turn the chassis' forward direction:

1. Chassis on stands, battery connected, ESP32 **not** connected yet.
2. On one controller: plug the two white learning wires together, switch on.
3. The wheel starts turning. If it turns **forward for the chassis**, unplug the learning wires. If it turns backwards, unplug, plug in again and wait until it turns forward.
4. Switch off, repeat for the next controller.

Because the right-hand wheels are mirrored, "forward for the chassis" means the opposite motor direction on that side. After learning this way, set `INVERT_R = false` in the firmware.

## Troubleshooting: wheel turns the right way while learning, but the wrong way on the throttle

Seen on controller 3 (2 Dec). Try in this order:

1. **Reverse plug.** Check that controller 3's reverse pair (white + black) is **not** plugged together. Some harnesses come with this loop closed. Compare with controllers 1 and 2.
2. **Learn the "wrong" way.** Some controllers store the opposite of what they show while learning. Short the learning wires, wait until the wheel spins **backwards**, then unplug and test the throttle.
3. **Hall plug.** These controllers fall back to sensorless mode if the hall plug is loose. Check it is pushed in fully; in sensorless mode the start is shaky and the direction can be random.
4. **Swap wires.** Swap two motor phase wires (e.g. yellow ↔ blue) **and** the same two hall wires (yellow ↔ blue). Then run the learning again.
5. **Firmware workaround (last resort).** Give controller 3 its own reverse transistor on a free ESP32 pin with inverted logic. This works, but it's better to fix it in the hardware.

## Three-speed setting

- Default (nothing shorted) is **medium**. Brown + black shorted = **low**, blue + black = high.
- We only need 5 km/h, so **low** is likely best: the controller's own top speed is then lower (a hardware backup limit), and the ESP32's throttle range gets finer control.
- **Test on stands:** check that low still gives full pushing force. Some controllers also reduce current in low; if it feels weaker, stay on medium.

## Speed feedback (for holding speed under load)

Two candidates, to measure with a multimeter (frequency/Hz mode) or a logic analyser while a wheel spins:
1. **Instrument wire** (fine green, single): often a pulse or voltage proportional to speed.
2. **A hall wire** (yellow, green or blue in the hall connector): 5 V pulses, about 90 per wheel turn. Needs a voltage divider (10 kΩ / 20 kΩ) before an ESP32 pin.

## Things to check

- **Reverse speed.** Many of these controllers limit reverse speed (e.g. to 50 %). If reverse feels slow, the firmware can compensate.
- **Throttle range.** The manual doesn't say; typical is ~0.8 V start to ~4.2 V full. Our ESP32 gives up to 3.2 V, which is plenty for 5 km/h.
- **Brake behaviour.** "Braking power failure" means the brake input cuts motor power (it may not actively brake). The firmware holds it on whenever the platform is disarmed and standing still.
- **Current and undervoltage cutoff.** Not on the box or the housing label. Measure the current with an inline wattmeter; find the cutoff by watching the battery voltage when the controllers stop on an almost empty pack.


## Reverse = pad F3 (found 7 Dec 2026)

Our controllers have **no reverse plug** (manual No. 11 is missing), but the board has an unwired input:

| Pad row inside the controller | Function |
|---|---|
| XX | learning (white plug) — never touch while testing |
| F1 / F2 | three-speed blue / brown |
| **F3** | **reverse: connect to GND = reverse** (reads 5 V when open) |
| F4 / F5 / F6 | not used (0 V) |
| DC | not reverse on this board (open) |

Verified on a second controller: forward/reverse switch reliably. **Only switch F3 with the wheel stopped** (firmware waits).

Wiring: solder a wire to F3 on every controller → F3 of 1+2+3 joined → D of BS107 left (gate from screw "GND" #2 = pin 27 via 100 Ω);
F3 of 4+5+6 joined → D of BS107 right (gate from screw P13 = pin 14). S → GND, 100 kΩ G–S. Web firmware build ≥ 9 (transistor mode).

Controller 1 lost its learning during the tests (drives once, then locks until power-cycle): redo the learning procedure before reuse.

### Second controller type: "MG CON" (Wuxi Meige Huafeng, board K-A1.3, MGDZ 2016-09)

Two of our controllers use this board. Here **F3 is not reverse — reverse is pad F4** (bottom row: PWM · GND · 48V · H+ · GND · F5 · **F4**).
Verified 11 Dec 2026. Wire F4 exactly like F3 on the other type (to the D leg of the BS107 of that side).
⚠️ On this board the pads **48V** and **H+** carry battery voltage — never touch them. **X** (next to DS) is probably learning.
