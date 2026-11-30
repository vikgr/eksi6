# Speed and torque — turtle / rabbit

## Requirement

- **Top speed: 5 km/h**, never more.
- **Two modes** on a switch, like on a lawnmower:
  - 🐢 **Turtle: ~2.5 km/h** for heavy loads, slopes and precise manoeuvring
  - 🐇 **Rabbit: ~5 km/h** for driving empty or lightly loaded
- **Goal: maximum pushing force (torque) at low speed.**

## Smooth start and smooth stop (all modes)

Heavy loads must never jerk. The firmware uses an **S-curve motion profile**: the acceleration itself builds up and fades out gradually, so there is no bump when starting, stopping, or switching turtle ↔ rabbit.

![Motion profile](diagrams/motion-profile.svg)

| Situation | Time (default tuning) |
|---|---|
| 0 → 2.5 km/h (turtle, full trigger) | ~2.1 s |
| 0 → 5 km/h (rabbit, full trigger) | ~3.8 s |
| 2.5 → 0 (release trigger) | ~1.8 s |
| 5 → 0 (release trigger) | ~3.1 s |
| Rabbit → turtle while driving | ~1.8 s, smooth |
| Radio lost / disarmed at 5 km/h | ~2.5 s, firm but smooth |
| **E-stop button** | **Instant**: cuts battery power |

```
 speed
  5 ┤            ╭──────────╮            rabbit
    │          ╱              ╲
2.5 ┤      ╭──╱───╮            ╲         turtle
    │    ╱  ╱      ╲            ╲
  0 ┼──╯──╯         ╰──          ╰──
    └─────────────────────────────────► time
       soft start      soft stop
```

Tuning in `firmware/chassis_esp32/chassis_esp32.ino`:

| Setting | Default | Effect |
|---|---|---|
| `ACCEL_KMH_S` | 1.5 | Max acceleration (lower = gentler start) |
| `DECEL_KMH_S` | 2.0 | Max deceleration when releasing the trigger |
| `JERK_KMH_S2` | 3.0 | How softly acceleration builds and fades (lower = softer, longer) |
| `FAILSAFE_DECEL_KMH_S` | 5.0 | Stop on signal loss / disarm |

The same km/h-based profile is used in both modes. The turtle simply has a lower target, so it feels just as soft.

**Note on stopping:** these controllers usually coast when the throttle goes to zero. On a slope with a heavy load the platform could roll, so the brake pin is on the to-do list.

## What sets the torque in a hoverboard hub motor

Hoverboard motors are **direct drive**: no gearbox. So, unlike a lawnmower, slowing down does **not** multiply the torque by itself.

```
 torque per wheel  =  motor constant  ×  current
                                          ▲
                        limited by the controller's current limit
```

- Torque comes from **current**, and the controller's **current limit** caps it.
- At low speed the motor has little back-EMF, so the controller can push its full current at any speed below 5 km/h.
- Six motors add up: 6 × the torque of one wheel.

What turtle and rabbit do in practice:
1. **Limit the top speed.** This makes the platform safe and controllable.
2. **Keep the full current available.** The trigger controls speed, not force.
3. **Later: hold the speed under load (closed loop).** The ESP32 measures wheel speed and adds throttle when the load slows the wheels, up to the controller's current limit. That is how full torque is delivered on a slope or with a heavy load.

## Load check: 250 kg payload (~50 kg per wheel)

![Load check](diagrams/load-check.svg)

Assumptions (rough, to verify): platform ~30 kg + 250 kg load = **280 kg, ~47 kg per wheel**. Wheel radius 82.5 mm, hoverboard motor ≈ 0.6–0.7 Nm per amp, rolling resistance ~3 %, skid-steer side friction ~0.6 (concrete).

| Per side (3 wheels) | Force needed | Verdict |
|---|---|---|
| Rolling on a flat floor | ~41 N | ✅ easy |
| Smooth start (1.5 km/h per s) | ~58 N | ✅ easy |
| 5 % slope + rolling | ~110 N | ✅ ok |
| 10 % slope + rolling | ~178 N | ⚠️ near the 10 A limit |
| **Turning on the spot** | **~560 N** | ❌ more than the motors give, even at 20 A |
| Turning with the middle axle 5–8 mm lower | ~300 N | ⚠️ needs ~15 A per controller |
| **Available** at 10 / 15 / 20 A per controller | ~218 / 345 / 460 N | |

### What this means

1. **Driving straight and gentle curves with 250 kg: fine.** Smooth start, 5 km/h, flat floors and mild slopes are all well within reach.
2. **Turning on the spot with 250 kg: not possible as built.** The front and rear wheels must be dragged sideways under ~47 kg each. Fixes, best first:
   - **Lower the middle axle 5–8 mm.** The middle wheels then carry most of the weight and the outer wheels scrub much less (roughly halves the force).
   - **Turn in arcs**, not on the spot. The firmware can enforce this under load later.
   - Harder, smoother tyres scrub less (but grip less too).
3. **Controller current.** Advertised only as 350 W. At 36 V that is ~10 A continuous; such controllers usually limit at ~15–18 A. **Planning value: 15 A** → straight driving, 5 % slopes and arc turns ok; spot turns with 250 kg not. Verify with an inline DC wattmeter (100 A type) in the battery line, which also measures energy use.
4. **Stopping is the bigger safety question.** These controllers coast when the throttle drops, and 280 kg at 5 km/h rolls about 3 m on a flat floor, further downhill. A loaded platform also needs to stay put on a slope. Options to decide later:
   - controllers with regenerative / electronic braking (EABS)
   - electromagnetic parking brakes
   - at minimum: measure the coasting distance in the first loaded test
5. **Battery current.** Heavy turning can draw 60–90 A from 6 controllers. Two Makita packs in series can't deliver that comfortably: **use 4 packs (2S2P) for heavy loads**, with a 60 A fuse.
6. **Wheel and frame strength.** Hoverboard wheels are made for ~50–60 kg each (a rider on two wheels), so ~47 kg per wheel is at their limit, with no margin for bumps. The motor axle clamps must be solid; the strut-channel frame itself is strong enough.
7. **Heat.** Long periods of high current at low speed heat motors and controllers. Check their temperature during the first loaded tests.

### Run time with 250 kg (rough)

On flat ground at 5 km/h: ~200 W → ~45 min on 2 packs, ~1.5 h on 4 packs. Measure it.

## Wheel speed table

| Wheel (hoverboard) | Diameter | 2.5 km/h | 5 km/h |
|---|---|---|---|
| **6.5″ (ours, measured)** | **~165 mm** | **~80 rpm (1.3 turns/s)** | **~161 rpm (2.7 turns/s)** |
| 8″ | ~200 mm | ~66 rpm | ~133 rpm |
| 10″ | ~254 mm | ~52 rpm | ~104 rpm |

Formula: rpm = (km/h × 1000 / 60) / (π × diameter in m)

## Phase 1: open loop (in firmware now)

```
 CH4 switch ──► turtle: target 0 .. 2.5 km/h
            └─► rabbit: target 0 .. 5 km/h
 trigger 0..100 % ──► target km/h ──► S-curve ──► km/h → throttle (OUT_AT_RABBIT) ──► DAC ──► controllers
```

- Receiver **CH4 → ESP32 D33** (S3: GPIO18).
- Speed still drops somewhat under heavy load, because there is no feedback yet.

**Calibration on stands:** put a tape mark on a wheel and count its turns in 30 s (or use a phone tachometer app). Adjust `OUT_AT_RABBIT` until full trigger in rabbit gives 5 km/h (≈160 rpm on a 6.5″ wheel). Turtle follows automatically at half of that.

## Phase 2: closed loop (next firmware step)

```
              target speed (turtle 2.5 / rabbit 5 km/h × trigger)
                        │
                        ▼
                 ┌─────────────┐   throttle    ┌────────────┐
                 │ ESP32 PI    │──────────────►│ controller │──► motor
                 │ controller  │               └────────────┘      │
                 └─────────────┘                                   │
                        ▲          measured wheel speed            │
                        └──────── hall pulses / speed output ◄─────┘
```

- **Feedback source:** the controller's **instrument wire** (fine green, single) if it turns out to carry a speed signal. Otherwise, tap one hall wire of the middle motor on each side through a voltage divider (the hall signals are 5 V). See [07-controller-wiring.md](07-controller-wiring.md).
- **Hall rate:** a hoverboard motor gives about 90 hall edges per wheel turn, so 160 rpm ≈ 240 Hz, easy for the ESP32.
- **Hard limit:** the ESP32 never commands more than 5 km/h, even at full trigger.

## Things to check on the controllers

- **Current limit.** It sets the maximum torque. Check the label or datasheet; some controllers have a shunt or a setting.
- **Instrument wire.** Measure whether it gives a speed signal (needed for phase 2).
- **Three-speed setting.** Low (brown + black shorted) as a hardware backup limit, if it keeps full torque.
- **Heat.** Long periods of high current at low speed heat the motors and controllers. Watch temperatures during the first loaded tests.
