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

### `R_up` is 4.7 kΩ, measured 2026-09-10

Two readings on the bench, taken different ways, agree:

| Measurement | Reading |
|---|---|
| 12 V on, GND to the GPIO point | 8 V |
| 12 V off, the 10 kΩ pulldown on its own | 10 kΩ |
| 12 V off, GND to the GPIO point, in circuit | 3.3 kΩ |

The third is the 10 kΩ in parallel with whatever the module presents, so the module's path
is 1/(1/3.3k − 1/10k) ≈ 4.9 kΩ, less the 220 Ω series resistor, giving `R_up` ≈ **4.7 kΩ**.
Put that back into the live divider and it predicts 12 × 10/(4.7 + 0.22 + 10) = **8.04 V**,
which is the first reading. 4.7 kΩ is an E24 value, so the part is marked **472**.

**This is the mandatory-rework case.** Reaching the 0.3 V off threshold against 4.7 kΩ would
need a pulldown near 120 Ω, drawing 100 mA off the 12 V rail continuously. And a 4.7 kΩ
pull-up pushes 2.3 mA through the 220 Ω series resistor, so DIM cannot go below about 0.5 V
even with the GPIO driving low — the channel would never fully extinguish. Safety and
function fail together, and both are fixed by the same desolder.

**Lift the 472 on all three modules.** The no-rework alternative below is dead here; it is
kept for reference in case a future batch of boards measures differently.

Two ways out. **Measure the module's pull-up first** — 12 V off, module isolated, meter
from the DIM pad to VIN. Call it `R_up`.

**Preferred, and for these boards the only option: lift the module's pull-up.** Desolder
that 4.7 kΩ on all three boards. Only
the chip's internal 200 kΩ-to-5 V remains, the 10 kΩ pulldown below holds DIM at 0.24 V,
and direct GPIO drive works as the datasheet promises. Best margin, and the rest of this
document stays true.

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
full-current threshold. GPIO low is near zero. Off-state margin is thin, so size it against
a measured `R_up`, never an assumed one.

**A MOSFET pull-down is the wrong answer here.** A 2N7002 with GPIO on the gate and the
drain on DIM does isolate the ESP completely, and `CONFIG_LAMP_ACTIVE_LOW` already exists
for the inverted logic — but transistor-off means DIM floats to 8 V, so an unpowered or
resetting ESP32 gives full brightness on all three channels. A dark lamp is a better
failure than a blinding one.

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
| DIM drive | ESP32 GPIO through 220 Ω, and lift the module's pull-up | the 8 V pad was confirmed on 2026-09-10; never wire a GPIO to that pad without metering it first |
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
- ~~**What is `R_up` on these modules?**~~ Answered 2026-09-10: **4.7 kΩ**, marked `472`,
  from two agreeing measurements. Stiff enough that lifting it is mandatory, not optional.
  Still worth one confirming reading from an isolated module, DIM pad to VIN pad, because
  the in-circuit reading only exposes a DIM-to-VIN part if VIN had a DC path to ground.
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
