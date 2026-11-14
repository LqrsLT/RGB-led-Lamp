# Hardware design — one 12 V rail, three PT4115 channels

## Why

The firmware runs on a bare devkit and there is nothing to light. This plan defines the
electrical design end to end: one 12 V brick feeds both the LEDs and the ESP32-S3, three
PT4115 constant-current drivers set the current per colour, and three GPIOs dim them by
PWM. No code changes until this is settled and one channel is measured on the bench.

## What we have

| Thing | Detail |
|---|---|
| PSU | 12 V, 2 A (24 W) |
| Drivers | 3 × PT4115, one per colour |
| LEDs | Cree, star-mounted — high-power emitters, XP-E2 class assumed |
| MCU | ESP32-S3 devkit, CH343 bridge, on `/dev/ttyACM0` |

The star mounting confirms these are bare emitters, not 12 V strips, so the PT4115 is the
right part: it is a step-down constant-current driver and wants an LED string well below
the input voltage. A 12 V strip would have been the wrong load for it.

## Architecture

```
                    ┌─── fuse 1 A ───┬──────────────┬──────────────┬──────────────┐
  12 V 2 A ─────────┤                │              │              │              │
                    │           [PT4115 #1]    [PT4115 #2]    [PT4115 #3]   [12V→5V buck]
                 220 µF bulk         │              │              │         (MP1584 etc)
                    │             RED star      GREEN star     BLUE star         │
                    │                                                        Schottky
                    │                                                            │
                    │              DIM ▲          DIM ▲          DIM ▲       5 V pin
                    │                  │              │              │            │
                    └──── GND ─────────┴──────────────┴──────────────┴──── ESP32-S3 devkit
                         (star point)  │              │              │      (onboard LDO
                                   GPIO 40        GPIO 41        GPIO 42    makes 3.3 V)
                                    + 10k↓         + 10k↓         + 10k↓
```

One ground, one star point at the PSU input. The PT4115 is a switching buck; its return
currents should not travel down the same wire the ESP32 uses as its ground reference.

## The DIM drive — answering the 3.3 V question

3.3 V is enough. From the PT4115 datasheet:

| Parameter | Value |
|---|---|
| `V_DIM_H`, full LED current | ≥ 2.5 V |
| `V_DIM_L`, output off | ≤ 0.3 V |
| DIM absolute maximum | −0.3 to 6 V |
| PWM dimming frequency | 100 Hz to 50 kHz |
| LED current under PWM | `I = 0.1 × D / Rs` |

A 3.3 V push-pull GPIO sits above the 2.5 V threshold and well under the 6 V limit. No
level shifter, no transistor, direct connection.

Two consequences that are not optional:

**Every DIM pin gets a 10 kΩ pulldown to GND.** DIM has an internal pull-up to a 5 V rail
(this datasheet quotes 200 kΩ in the parameter table and 1.2 MΩ in the body text — either
way it pulls up). A floating DIM means **full brightness**, which is what happens between
power-on and the moment the firmware configures its GPIOs, and any time the ESP32 is in
reset. A 10 kΩ pulldown against a 200 kΩ pull-up holds DIM at 5 × 10/210 = **0.24 V**,
under the 0.3 V off threshold. Against 1.2 MΩ it is 0.04 V. Costs the GPIO 0.33 mA when
driving high. Cheap insurance against a lamp that blinds you on every reset.

**PWM frequency must be low.** The dimming ratio collapses as frequency rises:

| PWM frequency | Minimum duty | Dimming ratio |
|---|---|---|
| 100 Hz | 0.02% | 5000:1 |
| 20 kHz | 4% | 25:1 |

At 20 kHz the dimmest a channel can go is 4%, which kills every deep or subtle colour —
saturated blue needs red and green near zero, and a dim warm white needs blue near zero.
Target **~500 Hz**: deep enough to dim properly, fast enough not to flicker visibly or on
a phone camera. The firmware default is currently 4 kHz and is wrong; changing it is the
first code task after this plan lands, not part of it.

## Setting the current

`I_LED = 0.1 / Rs`, with `Rs ≥ 0.082 Ω`.

| Target | Rs (E24) | Actual | Rs dissipation |
|---|---|---|---|
| 350 mA | 0.30 Ω | 333 mA | 33 mW |
| 500 mA | 0.20 Ω | 500 mA | 50 mW |
| 700 mA | 0.15 Ω | 667 mA | 67 mW |

A 1/4 W resistor covers all three. If the PT4115s are pre-built modules, Rs is already
fitted — read it off the board before assuming anything, 0.15 Ω and 0.33 Ω are both common.

Start at **350 mA**. XP-E2 emitters are rated to 1 A, but current is heat, and heat on a
20 mm star with no heatsink is how you cook an LED. Raise it later with a thermal answer,
not before.

## Power budget

Cree XP-E2 forward voltages, from the datasheet at 1 A: red 2.65 V, green 3.7 V, blue
3.4 V. At 350 mA they sit lower — roughly 2.2 / 3.3 / 3.1 V. Buck efficiency taken as 90%.

At 350 mA per channel:

| Load | Power | Current from 12 V |
|---|---|---|
| Red | 0.77 W → 0.86 W in | 71 mA |
| Green | 1.16 W → 1.28 W in | 107 mA |
| Blue | 1.09 W → 1.21 W in | 101 mA |
| ESP32-S3 (0.5 A at 3.3 V worst case, through LDO + buck at 85%) | 2.9 W | 245 mA |
| **Total** | | **~0.53 A** |

That is 26% of the 2 A brick. Even at 700 mA per channel the total lands near 0.84 A. The
supply is not the constraint here — **thermal management on the stars is**. Size the fuse
at 1 A, comfortably above the real draw and well under the brick's rating.

## Powering the ESP32 from the same rail

12 V → 5 V buck module (MP1584EN or similar adjustable, 3 A rating is plenty) → Schottky
diode → the devkit's 5 V pin → the board's own LDO makes 3.3 V.

Why through the 5 V pin rather than 3.3 V directly: it uses the board's existing regulator
and protection, and it is the path the devkit is designed for. Feeding 3V3 directly
back-drives the LDO and fights with USB.

**The Schottky matters.** During development USB is plugged in for flashing while the 12 V
rail is also live — two sources on one node. A series Schottky (SS34 class) from the buck
output to the 5 V pin stops USB back-feeding the buck. Trim the buck so that after the
~0.4 V drop the board sees **5.1–5.2 V**, slightly above USB's ~4.9 V, so the 12 V rail
wins whenever it is present and USB takes over when it is not.

## Optocoupler drive, proposed 2026-11-06

Target: a working lamp by **2026-11-27**. Both failures so far came from an ESP32 pin wired
to a DIM pad nobody understood. This takes the wire away. The ESP32 lights a small LED, a
phototransistor on the 12 V side sees it, and nothing conducts across the gap. It replaces
the 2N7002 gate-bias drive and the 10 kΩ pulldown, provided test 0 below passes.

```
 ESP32 side, own USB supply      ┊   12 V side, the PSU
                                 ┊
                                 ┊               12 V
                                 ┊                │
                                 ┊            [ 10 kΩ ]
                 PC817C          ┊                │
 GPIO ─[ 1 kΩ ]─ 1 anode         ┊ collector 4 ──┴── 2N7000 gate
 ESP GND ─────── 2 cathode       ┊ emitter   3 ───── 12 V GND
                                 ┊
                                 ┊   2N7000 drain  ── DIM pad
                                 ┊   2N7000 source ── 12 V GND
```

One per channel. The two grounds are never joined.

| ESP32 pin | Opto | Gate | 2N7000 | DIM | Star |
|---|---|---|---|---|---|
| high | lit, conducting | ~0.2 V | off | released, the module pulls it up | **on** |
| low | dark | 12 V | on | ~0 V | off |
| ESP32 unplugged, resetting or dead | dark | 12 V | on | ~0 V | **off** |

- **Fail-safe dark.** No ESP32 means no light in the opto, so the MOSFET holds DIM low. An
  opto straight onto DIM, without the MOSFET, would do the opposite: full brightness every
  time the ESP32 resets.
- **Active high, so the firmware does not change.** `CONFIG_LAMP_ACTIVE_LOW` stays off.
- **It does not care what the DIM pad does.** 8 V, 0.24 V, a damaged input, whatever
  sources the 800 µA. A MOSFET pulling to ground handles all of them, and the opto's
  collector is rated 35 V.
- **Drive.** 1 kΩ gives ~2 mA through the opto's LED. PC817C has a CTR of 200–400%, so the
  collector can sink ~4 mA against the 1.2 mA the 10 kΩ asks for. The 2N7000 gate is rated
  ±20 V, so 12 V straight onto it is fine.
- **Speed.** The PC817 takes tens of µs to switch off with a 10 kΩ load. At 500 Hz that
  stretches every on pulse a little, so the dimmest step is a couple of percent rather than
  the PT4115's 0.02%. Fine for a lamp. If the bottom of the fade is too coarse, drop
  `LAMP_PWM_FREQ_HZ` to 200. The 6N137 is the fast part, but it needs a 5 V rail on the
  12 V side.
- **Worst case is the same circuit.** If PWM misbehaves, the firmware drives each channel at
  0 or 100 and the lamp is on/off per colour. Nothing to rebuild.

**Not an LDR.** An LED onto an LDR was the first idea, and it is the right idea in the wrong
part. LDRs take tens of ms to respond, so they cannot pass a 500 Hz PWM, only its average.
That needs a 555 or comparator per channel to turn the resistance back into PWM, and LDRs
differ part to part and drift with heat, so every channel needs calibrating. The PT4115
already turns PWM into brightness. An optocoupler is an LED shining on a sensor, sealed
light-tight, fast enough to pass the PWM straight through.

**Power.** A true air gap means the ESP32 runs off its own USB charger and the lamp has two
plugs. A 12 V → 5 V buck would join the grounds again. The GPIO would still never touch DIM,
so the failure that killed the last board stays impossible, but the isolation would be gone.
Stay on USB until the lamp works, decide after.

### Test 0, before soldering anything

Needs no ESP32. Do it on each surviving module.

1. 100 µF across the module's own VIN and GND pads, a star on the output, 12 V on, DIM
   untouched. The star must light, at ~100 mA as shipped.
2. Touch a wire from DIM to GND through 100 Ω. The star must go dark.

Both pass: this circuit will work, because the opto and 2N7000 are that wire, switched by
light. Star never lights: the module is dead. Lit but will not go dark: the DIM input is
damaged, most likely by the NE555, and that module cannot be dimmed at all. Either way, swap
the module.

**Result 2026-11-12, channel a on GPIO 12.** The opto drive works. With the lamp off,
the 2N7000 gate measured 12 V, drain 0 V, the DIM pad 0 V and module GND 0 V against the 12 V
rail, yet the star stayed lit: that module fails "will not go dark" and is set aside. A
different module in the same spot, wiring unchanged, switches dark and lit from the console.

### Pins moved, 2026-11-14

The bench wiring moved so each opto takes two adjacent header pins: a signal and a return.

| Channel | Signal | Opto LED return |
|---|---|---|
| a | GPIO 11 | GPIO 10 |
| b | GPIO 46 | GPIO 3 |
| c | GPIO 18 | GPIO 17 |

- The return pins are GPIOs driven low at boot. They sink ~2 mA each, the opto LED's
  cathode current, never anything from the 12 V side.
- 46 and 3 are strapping pins. 46 only matters with GPIO0 held low at reset, 3 only with a
  JTAG eFuse burned. Both float at reset, so the opto stays dark until the firmware runs.
- [x] Kconfig: signal defaults to 11, 46, 18, three return pins (10, 3, 17, -1 for none)
- [x] `main.cpp` drives the return pins low before the driver starts, warns and carries on
  if that fails
- [x] Build, flash, confirm the banner: `channels: a=11 b=46 c=18`, `returns: a=10 b=3 c=17`
- [ ] Measure on the bench

### Parts from school, the TI-lab shop

Three channels plus one spare.

| Part | Qty | Each | Drawer | For |
|---|---|---|---|---|
| PC817C optocoupler, DIP-4 | 4 | 0.20 | LA15 | the light gap |
| 2N7000 N-channel MOSFET, TO-92 | 4 | 0.10 | LA13 | holds DIM low |
| 1 kΩ resistor | 4 | 0.01 | LA13 | opto LED current |
| 10 kΩ resistor | 4 | 0.01 | LA13 | gate pull-up to 12 V |
| 100 Ω resistor | 1 | 0.01 | LA13 | test 0 |
| 470 µF 25 V electrolytic | 4 | 0.20 | LA17 | one per module input, one bulk at the PSU |
| 100 nF MLCC | 4 | 0.20 | LA17 | beside each 470 µF |
| Perfboard 90 × 70 mm | 1 | 1.00 | LA19 | room to keep the two sides apart |
| KF301-2P screw terminal | 4 | 0.10 | LA17 | 12 V in, star leads |
| Breadboard 400 holes | 1 | 2.00 | LA7 | the first channel, skip if owned |
| Light heatsink aluminium | 3 | 1.00 | LA19 | one per star, check it fits a 20 mm star |
| ESP32-S3 Dual Type-C | 1 | 8.00 | LA1 | replaces the dead devkit |
| DC power plug connector | 1 | 1.00 | LA4 | only if the brick ends in a barrel plug |

About €17. The 470 µF is the module input capacitor. The shop's 1000 µF is rated 16 V, too
close to a 12 V rail that spikes. BS170 works in place of the 2N7000 but its pinout is
reversed, so check before soldering. The ESP32-S3 Dual Type-C should carry a CH343 or
CH340 beside one of its ports, as the old one did. The Supermini is native USB only and
needs `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG`. A new board has no Matter fabric, so the lamp
gets commissioned into Google Home again.

### Parts from AliExpress

Shipping is the slow part of the deadline. Order these first.

| Part | Qty | Why |
|---|---|---|
| PT4115 module, item `1005009911708005` | 5 | one is dead, the two survivors may have a damaged DIM input |
| Inline 5 × 20 mm fuse holder plus 1 A fast fuses | 1 + 5 | the shop has fuses but only 2 A, which is the brick's own rating |
| `R330` sense resistor, the size of the board's `1R` | 5 | optional, 100 mA to 300 mA |
| 3 W star LED, one each of red, green, blue | 2 sets | spares, the three Cree stars were in the circuit that killed two parts |

Without the `R330` the lamp runs at the boards' shipped 100 mA, which is dim. Measure the
footprint of the fitted `1R` before ordering, 1206 is common. Order the spare stars even if
the Cree ones pass test 0. Waiting for a replacement would cost more than the stars.

**Use what is already owned before buying.** These lists assume nothing is in the box.

| Already owned | In this design |
|---|---|
| 2 surviving PT4115 modules | use them if test 0 passes, so only one new one is strictly needed |
| 3 Cree stars | use them if they light in test 0, the spares are insurance |
| 2N7002 or BSS138 | same job as the 2N7000, SOT-23, pins are gate, source, drain |
| 10 kΩ | the gate pull-up |
| 220 Ω | in place of the 1 kΩ, ~9 mA through the opto LED, fine for a GPIO |
| 100 µF 25 V | in place of the 470 µF |
| MP1584 buck | later, if one plug matters more than the isolation |

The only part new to this design is the PC817C. The LDRs and the NE555 stay out.

### Three weeks

- [ ] **By 2026-11-13.** Test 0 on both surviving modules. Buy the shop parts. Order PT4115
      modules if needed. One channel on a breadboard: `lamp a 100`, `lamp a 0`, then levels
      5 to 100. Unplug the ESP32 with 12 V on and confirm the star goes dark.
- [ ] **By 2026-11-20.** Three channels on perfboard, ESP32 side and 12 V side at opposite
      ends. Work out the colour map with `lamp a|b|c 100`. Find the dimmest step that still
      lights. Ten minutes at full duty, feel the stars.
- [ ] **By 2026-11-27.** Printed enclosure and star mounts, with a wall between the ESP32
      half and the 12 V half. Commission into Google Home again.

## Shopping list

Written 2026-09-03, after the first build destroyed the devkit and one driver module.

**To light one channel.** Items 3 and 4 are the whole difference between a working channel
and the last attempt.

| # | Part | Qty | Why |
|---|---|---|---|
| 1 | ESP32-S3 devkit, USB-UART bridge, 4 MB+ flash | 2 | one to use, one spare |
| 2 | PT4115 module, same listing | 5 | replace the dead one, plus spares at €0.69 |
| 3 | 100 µF electrolytic, 25 V+, low-ESR | 5 | across VIN/GND at each module's own pads |
| 4 | 10 kΩ resistor, 1/4 W | 5 | DIM pulldown, keeps the lamp dark at boot |
| 5 | 220 Ω resistor, 1/4 W | 5 | series on each GPIO |

Get a devkit with a **USB-UART bridge** (CH340/CH343/CP2102), as the old one had. The
console is configured for UART0; a native-USB-only board needs
`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG` and looks dead until you work that out. PSRAM is
irrelevant, the lamp never uses it.

**To finish the lamp.**

| Part | Qty | Why |
|---|---|---|
| 100 nF ceramic | 5 | pairs with the 100 µF |
| `R330` (0.33 Ω) SMD sense resistor | 3 | 100 mA → 303 mA. Check the footprint size first |
| Inline fuse holder + 1 A fuses | 1 | so the next fault costs €0.10 |
| MP1584EN buck module | 1 | 12 V → 5 V, one plug for the whole lamp |
| SS34 or 1N5819 Schottky | 1 | stops USB back-feeding the buck |
| 220 µF electrolytic, 25 V | 1 | bulk at the PSU input |
| Aluminium plate or heatsink | 3 | ~1 W per star above 100 mA |
| 2N7002 or BSS138 MOSFET | 5 | one per channel, keeps the GPIO off the 8 V DIM pad |
| 100 kΩ, 47 kΩ, 1 kΩ resistors | 5 each | gate bias, so a missing ESP32 leaves the lamp dark |

`R330` rather than the 0.30 Ω quoted earlier in `docs/hardware.md`: it is a value the
seller lists for these boards, so it matches the footprint, and 303 mA is near enough.

**Already owned, but verify before trusting:** the 12 V brick; the three Cree stars, which
were in the circuit that killed two other things — test each at ~2.5 V current-limited to
20 mA; the two surviving PT4115 modules, checked for a VIN-to-GND short.

**Not needed:** the NE555 dimmer, the pot, any level shifter. Skip the buck during bring-up
and run the ESP32 from USB.

## Steps

Bench first, then build. Do not skip to three channels.

- [ ] Identify the exact Cree part on the stars. XP-E2? XP-G? The bin code sets Vf and the
      current ceiling. Photograph the star and record it in `.claude/docs/hardware.md`.
- [x] Read Rs off one PT4115 module and work out what current it is already set to.
      Per the listing: one `1R` fitted, so **100 mA**. Two resistor positions on the board.
      For 350 mA fit a single 0.30 Ω. Verify against the actual silkscreen.
- [ ] **Fit 100 µF + 100 nF at each module's VIN/GND pads.** The factory leaves the
      footprint empty and the reviews confirm the board misbehaves without it. Likeliest
      cause of the dead module on 2026-09-03.
- [ ] Inspect the module's DIM pin for a fitted capacitor. Some boards add one for analog
      dimming or soft start; it makes PWM sluggish and destroys low-duty response. Remove
      it if present.
- [x] **Re-measure the DIM pad against GND with 12 V applied, the NE555 dimmer physically
      unwired, and the meter the only thing on the pad.** Done 2026-09-10: **still 8 V**.
      The 555 was gone and connected to nothing, so the averaging explanation is dead and
      the module's pull-up to VIN is real. See `docs/hardware.md`.
- [x] Find out what supply the NE555 dimmer ran from. Moot — the module is out of the build
      entirely. It remains the likeliest cause of the damaged DIM pin, since on 12 V it was
      driving ~10 V into a pin rated to 6 V, and that predates the ESP32.
- [x] **Measure `R_up` on each module: 12 V off, module isolated, meter from DIM to VIN.**
      Done 2026-09-11: **there is no `R_up`.** The path is a diode inside the chip, 0.841 V
      forward and open in reverse, so the ohms readings were a meter dividing that drop by
      its own test current. Nothing to lift. See `docs/hardware.md`.
- [ ] **Repeat the reverse-direction reading on the 2 MΩ range.** Open on 200 kΩ only proves
      the path is above 200 kΩ. A real few-hundred-kΩ resistor there would bring the plain
      divider back and save the transistors.
- [ ] **Meter a PT4115 fresh from the bag: 12 V on, a 10 kΩ from DIM to GND, nothing else.**
      About 0.24 V means the two survivors are NE555 damage and a GPIO can drive DIM
      directly. Still 8 V means the boards are built that way. This decides the whole DIM
      question.
- [ ] **Fit the 2N7002 and its gate bias on one channel**, unless the fresh module comes up
      clean. Then check the pad with 12 V on and no ESP32: it must read under 0.3 V, held
      there by the transistor the bias turns on.
- [ ] Fit the 10 kΩ pulldown and confirm the pad reads under 0.3 V with 12 V applied and
      the ESP32 disconnected. **Do not connect a GPIO before this passes.**
- [ ] Replace the dead ESP32-S3 devkit and the dead PT4115 module.
- [ ] Wire **one** channel: 12 V → PT4115 → one star, DIM driven per whatever the two
      tests above settled, grounds common with the ESP32.
- [ ] Power up with the ESP32 held in reset, then with it unplugged entirely. Confirm the
      channel stays **dark** both times.
- [ ] Flash and drive the channel from the console: `lamp rgb ff0000`, then `lamp level`
      at 5, 25, 50, 75, 100. Confirm it fades rather than steps. (With Matter in the
      build the same commands are `matter esp lamp ...`.)
- [ ] Sweep PWM frequency by hand: 200 Hz, 500 Hz, 1 kHz, 4 kHz. At each, find the lowest
      duty that still lights. Record the numbers — they decide the firmware default.
- [ ] Check for flicker at the chosen frequency: by eye, in peripheral vision, and through
      a phone camera at a few shutter speeds.
- [ ] Ten minutes at full duty. Feel the star, the PT4115, and the inductor. If the star is
      too hot to hold, current is too high or the heatsink too small.
- [ ] Wire the 12 V → 5 V buck and the Schottky. Confirm the board runs on 12 V alone, on
      USB alone, and on both without the buck being back-fed.
- [ ] Build channels two and three. Step a red-to-blue fade by hand with `lamp rgb`: does
      it pass through a convincing purple, or dip dark in the middle?
- [ ] Measure relative perceived brightness at equal duty across the three colours, and
      write the ratios into `.claude/docs/hardware.md`. The colour model needs them.
- [ ] Replace every open question in `.claude/docs/hardware.md` with a measured answer.

## Decisions

- **PT4115 constant-current per channel** rather than MOSFET PWM off a raw 12 V rail. The
  LEDs are bare emitters — they need current regulation, not a voltage switch. This
  supersedes the low-side MOSFET design in the original version of this plan.
- **3.3 V drives DIM through a 220 Ω series resistor, and only after the module's own
  pull-up is lifted.** The datasheet's 2.5 V threshold and 6 V ceiling describe the bare
  chip. The modules in hand present 8 V on that pad — measured 2026-09-03, confirmed
  2026-09-10 with the NE555 gone — because they are built for a potentiometer. This supersedes the direct-connection decision, which was
  read off the datasheet and cost a devkit and a driver module.
- **10 kΩ pulldown per DIM pin**, because floating means full brightness and the ESP32
  spends real time with its GPIOs undriven.
- **~500 Hz PWM**, chosen for dimming depth. The datasheet's 5000:1 at 100 Hz versus 25:1
  at 20 kHz is the whole argument.
- **350 mA to start**, thermally conservative, raise once there is a heatsink answer.
- **One 12 V rail for everything**, via a 5 V buck into the devkit's 5 V pin, so the
  finished lamp has one plug.
- **Series Schottky on the buck output**, so USB and the 12 V rail can coexist on the bench.

## Open questions

- **Exact Cree part and bin.** Sets Vf, maximum current, and how much heatsink is needed.
- **Heatsinking.** Star LEDs at 350 mA each need somewhere for ~1 W to go. Aluminium plate?
  Extrusion? This is also an enclosure question, so it wants answering early.
- **Are these boards worth keeping?** At €0.69 each they ship with no input capacitor and a
  DIM pad pulled to VIN. Both are fixable with a soldering iron, but three fixes per board
  across three boards is most of the work of building the thing properly.
- **Modules or bare ICs?** Modules mean wiring. Bare SOT89-5 means choosing an inductor
  (68–100 µH at 350 mA, saturation 1.3–1.5× the current), a Schottky, and the input caps
  per channel, then building three of them. The 8 V DIM pad is an argument for bare ICs:
  on a board of our own the DIM node is whatever we design it to be.
- **Red thermal droop.** AlInGaP red loses output as it heats far more than green or blue
  does. If the lamp drifts colour as it warms up, that is why — worth checking during the
  ten-minute soak, because the fix is thermal, not firmware.
- **Does the lamp need a physical button?** Changes the enclosure. Decide before M5.
