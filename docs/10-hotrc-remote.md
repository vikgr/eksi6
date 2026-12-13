# HOTRC DS-600 on the web firmware (build 23+)

The web firmware also reads the HOTRC F-06A receiver. You don't need a separate firmware.

## Wiring (left screw strip)
| Receiver | Screw on green board | Real pin |
|---|---|---|
| CH1 S (wheel) | P0 | GPIO16 |
| CH2 S (trigger) | P4 | GPIO17 |
| CH3 S (ARM switch) | P17 | GPIO18 |
| CH4 S (speed switch) | P5 | GPIO19 |
| + (any channel) | right strip 5V | VIN |
| − (any channel) | left strip SD0 | GND |

- Only one + and one − wire are needed.
- The receiver's signal is 3.3 V, so it is safe for the ESP.
- **Don't** use the left screw labelled "GND": it is really TX0.

## Use
1. Switch the transmitter ON **before** powering the robot. Leave the wheel and trigger released for 2 s; the ESP learns their centres.
2. CH3 switch to ON (2000) = ARMED. It only arms while the wheel and trigger are centred.
3. CH4 switch = speed mode: **turtle = 1 km/h**, **rabbit = 3 km/h**.
4. Driving:
   - trigger forward/back drives;
   - wheel alone turns on the spot;
   - wheel plus trigger drives in an arc.
5. On signal loss (transmitter off or out of range), the robot ramps down to stop.
6. While the remote is driving, the web page shows "REMOTE (HOTRC) is driving" and its buttons are ignored.

## km/h calibration (one time)
There is no speed sensor yet, so km/h is estimated from the voltage.
1. Put the wheels in the air and drive straight with the page.
2. Note the LEFT voltage and count the wheel turns in 10 s.
3. Press **km/h check** on the page and enter both numbers.

Calculation: speed = turns/10 × 0.518 m × 3.6. The factor is saved in flash.

Settings saved in the ESP's flash: start voltage, vMax, ramp, limit and km/h factor. They are kept after a reboot, so the remote drives with the same tuning without a page open.

If the wheel or trigger works the wrong way, change `RC_INVERT_STEER` / `RC_INVERT_THR` in web_test.ino.
