# Hardware

**Status: first wiring attempt destroyed hardware.** On 2026-09-03 a hand-soldered
build — 12 V to the drivers, grounds common, GPIOs straight onto the DIM pads — killed the
ESP32-S3 and one PT4115 module. Two causes are written up below: the modules ship with no
input capacitor, and the DIM pad sits at 8 V. That second number was **confirmed on
2026-09-10** with the NE555 dimmer physically removed. The design lives in `.claude/dev/active/hardware-design/PLAN.md`; this
file is the reference for what was decided and what is still unknown. Treat every number
as provisional until the bench test says otherwise.

## Parts in hand

| Thing | Detail |
|---|---|
| MCU | ESP32-S3 devkit, rev v0.2, 16 MB flash, 8 MB octal PSRAM, CH343 bridge, `/dev/ttyACM0` — **the bench board is dead as of 2026-09-03, a replacement is needed** |
| PSU | 12 V, 2 A (24 W) |
| Drivers | 3 × PT4115 modules, one per colour — **one dead as of 2026-09-03, two left** |
| Driver source | AliExpress "PT4115 LED Driver Module 12V PWM Dimming Constant Current", item `1005009911708005` |
| LEDs | Cree star-mounted emitters, XP-E2 class assumed — exact part not yet identified |

## The shape of it

```
                    ┌─── fuse 1 A ───┬──────────────┬──────────────┬──────────────┐
  12 V 2 A ─────────┤                │              │              │              │
                    │           [PT4115 #1]    [PT4115 #2]    [PT4115 #3]   [12V→5V buck]
                 220 µF bulk    +100µF/100nF  +100µF/100nF  +100µF/100nF          │
                    │            at its pads   at its pads   at its pads          │
                    │             star on A      star on B      star on C     Schottky
                    │                                                            │
                    │              DIM ▲          DIM ▲          DIM ▲       5 V pin
                    │                  │              │              │            │
                    └──── GND ─────────┴──────────────┴──────────────┴──── ESP32-S3 devkit
                         (star point)  │              │              │
                                   GPIO 12        GPIO 13        GPIO 14
                                   220Ω series   220Ω series   220Ω series
                                    + 10k↓         + 10k↓         + 10k↓
```

The LEDs are bare emitters on stars, so they need **current** regulation, not a voltage
switch. That is what the PT4115 is: a step-down constant-current driver. An earlier version
of this design used low-side MOSFETs off a raw 12 V rail — correct for a 12 V strip with
built-in resistors, wrong for these LEDs.

## PT4115 essentials

From the datasheet, the numbers that shape the firmware:

| Parameter | Value |
|---|---|
| VIN range | 6 – 30 V |
| Max output current | 1.2 A |
| `V_DIM_H`, full LED current | ≥ 2.5 V |
| `V_DIM_L`, output off | ≤ 0.3 V |
| DIM absolute maximum | −0.3 to 6 V |
| DIM internal pull-up | to a 5 V rail (table says 200 kΩ, body text says 1.2 MΩ) |
| PWM dimming frequency | 100 Hz – 50 kHz |
| Analog dimming range | 0.5 – 2.5 V on DIM |
| Current setting | `I = 0.1 / Rs`, `Rs ≥ 0.082 Ω` |
| Current under PWM | `I = 0.1 × D / Rs` |
| Recommended inductor | 68 – 100 µH at ≤ 0.4 A, 47 – 68 µH at 0.4 – 0.8 A |

**A 3.3 V GPIO does NOT drive these modules' DIM pad directly.** The datasheet says it
should — 2.5 V threshold, 6 V ceiling — and that is true of the bare chip. It is not true
of the boards in hand. See the next section. This assumption cost one ESP32-S3 and one
driver module on 2026-09-03.

## The NE555 dimmer may have overdriven DIM

The previous control method was an NE555 PWM generator module with a pot. The PT4115's DIM
pin has an **absolute maximum of −0.3 to 6 V**. A bipolar NE555 on a 12 V supply drives its
output to around 10 V. If that module shared the 12 V rail, it was pushing roughly 10 V
into a 6 V pin on every cycle, which degrades or destroys the DIM input.

That is a second, independent fault, and it happened before the ESP32 was ever connected.
Worth knowing which supply the 555 ran from, because a PT4115 with an already-damaged DIM
pin also explains a strange reading on that pad afterwards.

## These modules ship without an input capacitor

The seller's own page and its reviews say it outright: the board has the footprint and the
factory left it empty. Three of eighteen reviews tag the listing "defect ontwerp". One
spells out the fix — fit 100 µF at the input and it works as expected.

This is not a nicety. The PT4115 is a hysteretic buck, so its input current is a pulsed
square wave. With no capacitor at the VIN pads, that current has to come down the supply
leads, and lead inductance turns every switching edge into a voltage spike on VIN. On a
12 V rail those spikes go well above 12 V.

Two consequences, and together they explain 2026-09-03 better than the DIM pad does alone:

- **The spikes stress the PT4115 itself.** Its ceiling is 30 V. This is the likeliest
  reason one module died.
- **The DIM pull-up goes to VIN.** So the pad that already sits at 8 V static rides those
  spikes upward. A GPIO wired to it does not see 8 V, it sees 8 V plus whatever the
  switching node throws. The ESP32-S3's limit is 3.6 V.

**Fit 100 µF electrolytic plus 100 nF ceramic at each module's own VIN and GND pads,
short leads.** The 220 µF bulk at the PSU does not substitute for this — the whole problem
is the inductance of the wire between the two.

## The DIM pad sits at 8 V — confirmed

**2026-09-03: 12 V applied, DIM to GND read 8 V. 2026-09-10: same reading, with the NE555
dimmer physically removed from the build and nothing else on the pad.** The measurement was
provisional for a week because a bipolar NE555 on a 12 V rail swings to roughly 10 V, and a
DC meter on a PWM waveform reads the average — 10 V at about 75% duty reads 8 V. That
explanation is now ruled out. The 555 is gone, the reading did not move, so the module's
pull-up to VIN is real.

That makes the module's DIM pad a hard blocker: **no GPIO goes near it until the pull-up is
dealt with**, and the ESP32 must not be seated in its socket while 12 V is on a channel
whose pad still reads 8 V.

The bare PT4115 pulls DIM up to an internal 5 V rail through 200 kΩ — microamps, harmless
to a GPIO's clamp. These modules fit *their own* pull-up to VIN on top of that, because
they are built for a potentiometer: analog dimming wants 0.5 – 2.5 V on DIM, and the pot
is the bottom leg of that divider. A pot does not care that the top of the divider is 8 V.
An ESP32-S3 GPIO, absolute maximum 3.6 V, cares a great deal. With the ESP unpowered the
pad drove through the I/O cell's ESD clamp diode and tried to supply the whole board
through one pin.

The listing calls this "12 V PWM Dimming", which is what made the pad look like a logic
input. It is not one. It means the pad accepts a PWM waveform, referenced to 12 V. Read
the pad with a meter, never the product title.

### `R_up` is 7.9 kΩ, measured 2026-09-11

One direct reading replaces every derived one. Module unplugged from its header, 12 V off,
meter from the DIM pad to the VIN pad: **7.9 kΩ**. Nothing is in parallel with that, so it
supersedes the in-circuit arithmetic this section used to run. 7.9 kΩ is an E24 value marked
`792`; an 8.2 kΩ marked `822` reading a little low is the other candidate.

The bench readings, newest last:

| Measurement | Reading |
|---|---|
| 12 V on, GND to the GPIO point | 8 V |
| 12 V off, the 10 kΩ pulldown on its own | 10 kΩ |
| 12 V off, GND to the GPIO point, in circuit | 4.5 kΩ |
| 12 V off, module isolated, DIM pad to VIN pad, 20 kΩ range | **7.7 – 7.9 kΩ** |
| 12 V off, module isolated, DIM pad to VIN pad, 200 kΩ range | **21 kΩ** |

The in-circuit reading is the 10 kΩ in parallel with the module's path, which works out at
8.2 kΩ and agrees with the direct one. The live 8 V does not agree: 7.9 kΩ over a 10 kΩ
pulldown predicts 12 × 10/(7.9 + 0.22 + 10) = **6.6 V**. Something else on the module holds
the node higher. A bottom leg of roughly 16 kΩ from DIM to GND would give exactly 8 V and is
the obvious suspect on a board built for a pot. **Open: meter DIM pad to GND pad on an
isolated module.** It changes nothing below, only the arithmetic.

**The DIM-to-VIN path may not be a resistor at all.** Measured 2026-09-11 on the isolated
module, it reads 7.7 kΩ on the 20 kΩ range and 21 kΩ on the 200 kΩ range. A resistor reads
the same on every range. Two candidates: a semiconductor junction in the path, which draws
a different apparent resistance at each range's test current, or the 100 µF input capacitor
still charging through the path on the low-current range, which reads high until it settles.
**Open, and it decides the rework:** reverse the meter leads and read again. Equal both ways
means a real resistor and the plan below stands. Unequal means the pull-up is inside the
PT4115, there is no `792` to desolder, and the MOSFET option two sections down becomes the
only route. Watching the 200 kΩ reading settle for ten seconds separates the capacitor case
from the junction case.

Either way the pad sits at twice the ESP32-S3's 3.6 V absolute maximum.

**This is the mandatory-rework case, and the 220 Ω series resistor is what makes it so.**
That resistor alone against 7.9 kΩ already puts the pad at 12 × 0.22/8.12 = **0.33 V**,
over the 0.3 V off threshold, before any pulldown is fitted. With it in the path the channel
cannot fully extinguish for any `R_down`. Move the pulldown to the DIM pad instead and 200 Ω
does reach 0.30 V — but then the GPIO driving high through 220 Ω into 200 Ω only lifts the
pad to **1.7 V**, under the 2.5 V full-current threshold. Off fails one way, full-on fails
the other. One desolder fixes both.

Standing current is not the objection. An earlier version of this section claimed a stiff
pulldown would draw 100 mA off the 12 V rail; it would not, because the pull-up is in series
with it. 200 Ω under 7.9 kΩ draws 1.5 mA. The rework is mandatory on thresholds, not on
current.

**Lift the 792 on all three modules.** The no-rework alternative below is dead here; it is
kept for reference in case a future batch of boards measures differently.

**Preferred, and for these boards the only option: lift the module's pull-up.** Desolder
that 7.9 kΩ on all three boards. Only the chip's internal 200 kΩ-to-5 V remains, the 10 kΩ
pulldown below holds DIM at 0.24 V, and direct GPIO drive works as the datasheet promises.
Best margin, and the rest of this document stays true. Confirm it before the ESP goes
anywhere near the pad: 12 V on, ESP disconnected, DIM to GND must read about 0.24 V.

**No-rework alternative: stiffer pulldown plus a series resistor.**

```
GPIO ──[ 220 Ω ]──┬── DIM pad
                  │
              [ R_down ]      R_down ≤ R_up / 39
                  │
                 GND
```

Sized for `R_up` = 100 kΩ, `R_down` = 2.2 kΩ: ESP unpowered leaves the pad at 0.26 V, under
the 0.3 V off threshold, and the GPIO sees 0.26 V. GPIO high gives 3.0 V, over the 2.5 V
full-current threshold. GPIO low is near zero. It only works when `R_up` is hundreds of
kilohms, so size it against a measured `R_up`, never an assumed one. At 7.9 kΩ there is no
`R_down` that satisfies both thresholds.

**A MOSFET pull-down is the wrong answer here.** A 2N7002 with GPIO on the gate and the
drain on DIM does isolate the ESP completely, and `CONFIG_LAMP_ACTIVE_LOW` already exists
for the inverted logic — but transistor-off means DIM floats to 8 V, so an unpowered or
resetting ESP32 gives full brightness on all three channels. A dark lamp is a better
failure than a blinding one.

**Unless the gate is biased on independently of the ESP32.** A 100 kΩ from the 12 V rail to
the gate with 47 kΩ below it holds the gate at 3.9 V whenever 12 V is present, so a missing
or resetting ESP32 leaves the transistor on, DIM pulled down and the lamp dark. A push-pull
GPIO overrides 100 kΩ without effort: driving low turns the channel to full brightness,
driving high extinguishes it, which is what `CONFIG_LAMP_ACTIVE_LOW` is for. 2N7002 on-
resistance at 3.3 V is a few ohms against the 200 Ω the 0.3 V off threshold allows, so it
has room to spare. This is the fallback if the pull-up turns out to be inside the chip.

**The two GND pads on a module are one net.** The chip has a single GND pin, broken out
twice for wiring convenience. There is no separate signal ground to isolate, and leaving
the ESP32's ground disconnected does not protect it: it removes the return path for the
DIM signal and lets the two boards float volts apart.

**Floating DIM means full brightness**, because of that internal pull-up. Every channel gets
a 10 kΩ pulldown to GND so the lamp is dark while the ESP32 is in reset or unprogrammed.
10 kΩ against 200 kΩ holds DIM at 0.24 V, under the 0.3 V off threshold.

**PWM frequency trades against dimming depth**, and this is the important one:

| PWM frequency | Minimum duty | Dimming ratio |
|---|---|---|
| 100 Hz | 0.02% | 5000:1 |
| 20 kHz | 4% | 25:1 |

A colour lamp lives at the bottom of that range — every saturated colour needs at least one
channel near zero. Target ~500 Hz, verified on the bench. The firmware's current 4 kHz
default predates this and needs changing.

## Current and power

**As shipped these boards are set to 100 mA.** The listing says the board carries a single
sampling resistor, `1R`, and `I = 0.1 / Rs` makes that 100 mA — well under the 350 mA
target. There are two resistor positions, so the documented options are `1R` (100 mA),
`1R ∥ 1R` (200 mA), `R330` (300 mA), `R200` (500 mA), `R330 ∥ R330` (600 mA),
`R200 ∥ R330` (800 mA), `R200 ∥ R200` (1 A).

For 350 mA, replace the fitted `1R` with a single **0.30 Ω**, which gives 333 mA. Read what
is actually on each board before changing anything; the listing is not a datasheet.

`Rs` sets the per-channel current:

| Target | Rs (E24) | Actual |
|---|---|---|
| 350 mA | 0.30 Ω | 333 mA |
| 500 mA | 0.20 Ω | 500 mA |
| 700 mA | 0.15 Ω | 667 mA |

Starting at **350 mA**: XP-E2 emitters take 1 A, but current is heat and the stars have no
heatsink yet.

Budget at 350 mA per channel, Vf roughly 2.2 / 3.3 / 3.1 V, buck efficiency 90%:

| Load | Current from 12 V |
|---|---|
| Red | 71 mA |
| Green | 107 mA |
| Blue | 101 mA |
| ESP32-S3 (0.5 A at 3.3 V worst case) | 245 mA |
| **Total** | **~0.53 A of 2 A** |

Even at 700 mA per channel the total is around 0.84 A. The supply has headroom to spare;
the binding constraint is heat on the stars.

## Decisions made

| Thing | Choice | Why |
|---|---|---|
| Driver | PT4115 constant-current, one per channel | bare emitters need current regulation |
| Input capacitor | 100 µF + 100 nF at each module's own VIN/GND pads | the factory leaves the footprint empty; without it VIN spikes on every switching edge |
| Sense resistor | replace the fitted `1R` with 0.30 Ω | the boards ship at 100 mA, the target is 350 mA |
| DIM drive | ESP32 GPIO through 220 Ω, and lift the module's 7.9 kΩ pull-up | the 8 V pad was confirmed on 2026-09-10; never wire a GPIO to that pad without metering it first |
| DIM default state | 10 kΩ pulldown to GND | floating DIM is full brightness |
| GPIO series resistor | 220 Ω per channel | caps fault current into the pad at a few mA instead of amps |
| PWM | LEDC, one shared timer, ~500 Hz | dimming depth; 20 kHz would floor at 4% duty |
| Current | 350 mA to start | thermally conservative until there is a heatsink |
| MCU power | 12 V → 5 V buck → devkit 5 V pin → onboard LDO | one plug, uses the board's own regulator |
| USB coexistence | series Schottky on the buck output, trimmed to 5.1–5.2 V | 12 V wins when present, USB when not, no back-feed |
| Grounds | single star point at the PSU input | buck return currents stay off the MCU ground reference |
| Fuse | 1 A inline on the 12 V rail | above the ~0.85 A worst case, under the brick's 2 A |

## Open questions

- **Exact Cree part and bin.** Sets Vf, current ceiling, heatsink size.
- **Heatsinking.** ~1 W per star at 350 mA needs somewhere to go. Also an enclosure question.
- **Bare ICs instead of these modules?** Answered for now: modules, already bought. But the
  8 V DIM pad is confirmed, not suspected, and it is a real argument for bare SOT89-5 on a
  board of our own, where the DIM node is whatever we design it to be. Cost is picking an inductor, Schottky and input caps per
  channel, three times over.
- **Capacitor on the module's DIM pin?** Some boards fit one. It makes PWM sluggish and
  ruins low-duty response. Check and remove.
- ~~**What is `R_up` on these modules?**~~ Answered 2026-09-11: **7.9 kΩ**, marked `792`,
  measured directly on an isolated module from the DIM pad to the VIN pad. Stiff enough that
  lifting it is mandatory, not optional.
- **Is `R_up` a real resistor?** It reads 7.7 kΩ on the 20 kΩ range and 21 kΩ on the
  200 kΩ range, which no resistor does. Reverse the leads and read again. If the two
  directions disagree, the pull-up is inside the PT4115 and the mandatory rework above has
  nothing to desolder.
- **Is there a bottom leg on the module too?** 7.9 kΩ over the 10 kΩ pulldown predicts 6.6 V
  at the GPIO point, but the pad reads 8 V. About 16 kΩ from DIM to GND would explain it.
  Meter DIM pad to GND pad on an isolated module.
- **Red thermal droop.** AlInGaP red fades with heat far more than green or blue. If the
  colour drifts as the lamp warms, that is the cause and the fix is thermal.
- **Is the bench devkit the final board?** Generic, CH343 bridge, 8 MB PSRAM the lamp will
  never use. Fine for development; ship decision is separate.

## Pins that are not free on an ESP32-S3

Do not assign a channel to these:

| Pins | Why |
|---|---|
| 0, 3, 45, 46 | strapping pins, sampled at boot |
| 19, 20 | native USB D-/D+ |
| 26-32 | SPI flash |
| 33-37 | octal PSRAM — the bench board has 8 MB of it, so these are taken |
| 43, 44 | UART0, the serial console (and the CH343 bridge) |

GPIO 12, 13 and 14 are the Kconfig defaults, one per output. They are plain pins with
nothing else attached, unlike the old 40, 41, 42 defaults, which were the JTAG pins. Still
worth a look at the silkscreen before soldering.

## The firmware does not know which star is which

The outputs are called **a, b and c**, not red, green and blue. Channel a is whatever is
on GPIO 12, and nothing in the firmware assumes what colour that is.

This exists because the previous build produced green when the console was asked for red,
and the fix at the time was to swap the Kconfig pin numbers. That is the wrong lever: it
ties "which pin" to "what colour", so learning the colour order means re-deciding the
pinout. They are separate facts and they now live in separate settings.

Three Kconfig values carry the colour map, under "Colour assignment":

| Setting | Means |
|---|---|
| `LAMP_CHANNEL_RED` | which output the red star is on, 0 for a, 1 for b, 2 for c |
| `LAMP_CHANNEL_GREEN` | same for green |
| `LAMP_CHANNEL_BLUE` | same for blue |

Defaults are 0, 1, 2, so out of the box a is red, b is green, c is blue. Bring-up order:

1. Flash as built. Wire the stars in any order.
2. `lamp a 100`, then `lamp b 100`, then `lamp c 100`. Note the colour each one gives.
3. Set the three values in `idf.py menuconfig` to match. Reflash.
4. The colour light endpoint now mixes correctly.

The three must be a permutation of 0, 1 and 2. Anything else would leave one output dark
and double another, so the driver logs a warning and falls back to a, b, c in order rather
than booting into a silently wrong mix.

## Safety notes

- 12 V at 2 A is not a shock risk but is a fire risk. Fuse the rail.
- Never hot-plug an LED with the PSU live. A constant-current driver with an open output
  can drive its output up until something gives.
- Star LEDs get hot enough to burn a fingertip at full current. Mount before running long.
- Never look into the emitter at full current, blue especially.
