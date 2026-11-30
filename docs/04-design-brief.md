# Design brief — eksi6 six-wheeled cargo platform

![eksi6 concept](images/eksi6-concept.png)

*Concept render (ChatGPT): flat anti-slip deck with tie-down holes, grey body, orange edge trims, bumper bars and wheel rims, front lights, tow rings, eksi6 branding.*

## Requirements

| Item | Decision |
|---|---|
| Purpose | Cargo platform: carry all kinds of goods |
| Deck | **~400 × 830 mm** (frame measured 83 cm), completely flat, nothing sticking out above it |
| Wheels | 6× hoverboard hub-motor wheels, 6.5″ (measured ≈ 165 mm), 3 per side, skid steer |
| Colours | **Grey** body, **orange** accents (trim, bumpers, rims) |
| Look | Industrial, like professional material-handling equipment (see concept) |
| Speed | **Max 5 km/h.** Turtle ~2.5 km/h, rabbit ~5 km/h, smooth start/stop ([05](05-speed-and-torque.md)) |
| Payload | **250 kg** (~50 kg per wheel). Straight driving ok; turning on the spot and stopping need attention ([05](05-speed-and-torque.md)) |
| Priority | **Maximum torque at low speed** |
| Power | 2–4× Makita 18 V (36 V), later Milwaukee M18 ([06](06-power-system.md)) |

## As built (30 Nov 2026)

![Build status](images/build-2026-11-30.jpg)

- **Frame:** welded galvanised strut channel (Würth C-41/41), **830 mm** long, about 400 mm wide, one cross member.
- **Ground clearance:** **65 mm** (frame bottom). Fine for floors, paths and low thresholds; anything mounted under the frame must stay inside it.
- **Numbering:** 1 = left front, 2 = left middle, 3 = left rear, 4 = right front, 5 = right middle, 6 = right rear.
- **Wheels:** 3 per side, mounted **outside** the frame, about **240 mm** apart (wheelbase ~480 mm).
- **Controllers:** 6× brushless **36 V / 48 V, 350 W dual-mode** (Hall or sensorless, automatic identification), numbered 1–6 like the wheels, all power-on tested ("OK"); learning procedure still to do.
- **Power distribution:** two green terminal blocks (+ and −).
- **Already on hand:** green power distribution block, Makita battery adapter, ESP32 on its screw-terminal expansion board.

## Top layout (as built)

![Top layout](diagrams/layout-top.svg)

```
  rear                                                         front
  ┌──────────────────────────────────────────────────────────────┐
  │        ███▌██     ███▌██     ███▌██      ◄ wheels L1 L2 L3      │
  │ ┌─────┐       ┌──────────────────┐    ┌────────┐              │▌ e-stop
  │ │L ctrl│      │   BATTERY BAY    │    │ ESP32  │              │▌ lights
  │ ├─────┤       │ 2–4 × 18 V packs │    │ buck   │              │▌
  │ │R ctrl│      └──────────────────┘    │ fuse   │              │
  │ └─────┘                               └────────┘              │
  │        ███▌██     ███▌██     ███▌██      ◄ wheels R1 R2 R3      │
  └──────────────────────────────────────────────────────────────┘
            ◄──── 800 mm ────►                     ▲ 400 mm
```

## Skid-steer geometry: important for turning

A 6-wheel skid steer turns by dragging its wheels sideways. The longer the wheelbase compared with the track width, the harder (and more torque-hungry) it turns.

| Layout | Wheelbase (front–rear axle) | Track (left–right) | Ratio | Turning |
|---|---|---|---|---|
| Wheels spread to the deck ends (like the concept render) | ~600 mm | ~340 mm | 1.8 | heavy, scrubs tyres |
| Wheels close together, 190 mm pitch | ~380 mm | ~340 mm | 1.1 | good |
| **As built: ~240 mm pitch, wheels outside the frame** | **~480 mm** | **~470 mm (to measure)** | **≈ 1.0** | **good** ✅ |

Result: the as-built geometry (wheels outside the frame, ~240 mm apart) turns well. Further:
- If turning on rough ground is still heavy, mount the **middle axle 5–8 mm lower** than the front and rear. The platform then turns on its middle wheels, which is a common trick on 6×6 robots.
- The concept's look (bumpers, side trims, orange rims) still works; only the wheel spacing changes.

## Design rules that follow from the flat top

- Everything (battery, ESP32, controllers, buck converter, wiring) lives **under** the deck.
- E-stop, main switch, charge/battery access, lights and status LED go on the **front or side panels**, never on top.
- Battery packs slide in from the **side or rear**.
- The receiver antenna and, later, the ESP-NOW antenna go on a side panel.
- Wheels stay inside the deck footprint or flush with it, so goods can overhang without touching the tyres.
- Tie-down points along the deck edges (as in the concept).

## Open points

- Max payload in kg
- Deck material (aluminium sheet, plywood with an anti-slip coating, or a composite top)
- Track width: measure centre of left wheel to centre of right wheel
