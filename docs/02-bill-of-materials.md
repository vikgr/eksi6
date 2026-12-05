# Bill of materials

## Have

| Item | Qty | Use |
|---|---|---|
| Hoverboard hub motors (hall sensors) | 6 | Drive |
| BLDC hall controllers (bought separately) | 6 | One per motor, model to be confirmed |
| HOTRC DS-600 + F-06A receiver | 1 | First tests |
| ESP32-WROOM-32 DevKit 30-pin, USB-C, CP2102 (3-pack) + expansion boards | 3 | Chassis, custom remote, spare |
| ESP32-S3-DevKitC-1 + expansion board | 1 | Fallback / experiments |
| Raspberry Pi Zero W, Orange Pi Zero | 1 each | Later: companion computer (camera, dashboard) |
| Arduino | 1 | Spare / experiments |

## Exact quantities for the ESP32 steering

| Part | Exact qty |
|---|---|
| DC-DC buck converter, input ≥60 V, output 5 V | 1 |
| 2N7000 MOSFET (or BS107: works, but its pin order depends on the maker, so check with a multimeter diode test) | 3 |
| Resistor 1 kΩ | 2 |
| Resistor 100 Ω | 3 |
| Resistor 100 kΩ | 5 |
| Resistor 6.8 kΩ | 2 |
| Capacitor 100 nF | 2 |
| Fuse 40 A + holder | 1 + 1 |
| Fuse 2 A + holder | 1 + 1 |
| Main switch ≥100 A DC | 1 |

## Shopping list: ESP32 steering (with spares)

| # | Part | Qty to order | Used for |
|---|---|---|---|
| 1 | DC-DC buck converter, **input up to 60–80 V**, output 5 V (e.g. XL7015 / LM2596HV module) | 2 (1 spare) | Powers ESP32 + receiver from 36 V |
| 2 | **2N7000** N-MOSFET (TO-92) | 10-pack | Reverse left, reverse right, brake (3 used) |
| 3 | Resistor kit ¼ W (E12 values) — or loose: **1 kΩ ×2, 100 Ω ×3, 100 kΩ ×5, 6.8 kΩ ×2** | 1 kit | Speed lines, MOSFET gates, battery sensing |
| 4 | Ceramic capacitors **100 nF** | 10-pack | Battery sensing noise filter |
| 5 | Perfboard ~5 × 7 cm + screw terminals 2-pin (5 mm) | 2 boards, 10 terminals | Interface board next to the ESP32 |
| 6 | Wago 221 lever connectors (3- and 5-way) | 20 | Joining the 3 controllers per side without cutting wires |
| 7 | Fuse **40 A** + holder (midi / ANL / large blade) | 1 (+ spare fuses) | Battery + line |
| 8 | Fuse **2 A** blade + inline holder | 1 | Switch-lock wires of the 6 controllers |
| 9 | **Main switch**: battery disconnect switch ≥100 A DC (marine type) | 1 | Main power on/off |
| 10 | Emergency-stop mushroom button | 1 | Later via a relay/contactor; for the first test the main switch is the e-stop |
| 11 | Silicone wire 12 AWG red + black (2 m each), 22 AWG signal wire (assorted) | – | Power and signals |
| 12 | Inline DC wattmeter, 100 A (recommended) | 1 | Measures current and battery use |

**Already have:** ESP32 boards + expansion boards, HOTRC DS-600 + receiver, Makita adapters, distribution blocks, controllers and wheels. The 10 kΩ potentiometer is no longer needed (the throttle test is done).

## Later (custom remote)

| Item | Qty | Note |
|---|---|---|
| Analog joysticks (industrial style or thumb) | 2 | Drive + auxiliary |
| Momentary buttons, toggle switches, key switch | – | ARM, modes, horn, lights |
| Mushroom e-stop button | 1 | Remote kill |
| Li-ion cell + charger board | 1 | Remote power |
| Small OLED display | 1 | Battery, link status |
