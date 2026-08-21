# Hardware

**Status: not built.** No driver board, no strips, nothing measured. The MCU side does
exist: an ESP32-S3 devkit is on the bench and runs the firmware — see "The dev board" in
`.claude/docs/build-and-flash.md` for its specifics. Everything below the MCU line is
either a decision made on paper or an open question. Treat numbers as provisional
until the bench test in `.claude/dev/active/hardware-design/PLAN.md` says otherwise.

## The shape of it

```
 12 V PSU ──┬─────────────────────────────── LED strip common anode (+12 V)
            │
            │   ┌─── red   segment ──┐
            ├───┤─── green segment ──┤   (three separate single-colour runs,
            │   └─── blue  segment ──┘    or one common-anode RGB strip)
            │            │  │  │
            │            D  D  D          low-side N-channel MOSFETs
            │           [Q1][Q2][Q3]
            │            S  S  S
            └─────────────┴──┴──┴──────── GND (shared with the ESP32-S3)

 ESP32-S3 ── gate resistor ──> each gate, plus a pulldown to GND
```

Low-side switching is the default: the ESP32's 3.3 V logic can drive a logic-level
N-MOSFET gate directly, and the LED anodes sit at a constant 12 V. High-side switching
would need a gate driver or a P-MOSFET with level shifting, which buys nothing here.

## Decisions made

| Thing | Choice | Why |
|---|---|---|
| MCU | ESP32-S3 devkit, rev v0.2, 16 MB flash, 8 MB octal PSRAM | Matter needs Wi-Fi + BLE; on the bench and flashed |
| Channels | 3 (R, G, B), independent PWM | the whole point: mix colour, not switch presets |
| Switching | low-side N-channel MOSFET, logic level | 3.3 V gate drive with no extra parts |
| PWM | LEDC, one timer, 13-bit, 4 kHz | 8192 steps for a smooth low end, no flicker, no whine |
| Grounds | PSU ground tied to ESP32 ground | the MOSFET source needs the same reference as the gate |

## Open questions (blocking M1)

- **Is the bench devkit the final board?** It works and it flashes, but it is a generic
  devkit with a CH343 bridge and 8 MB of PSRAM the lamp will never use. Fine for
  development; decide separately whether the lamp ships on it or on a bare module.
- **Which strip?** Three single-colour 12 V runs, or one common-anode RGB strip? Changes
  the wiring but not the firmware.
- **Current per channel.** Sets the MOSFET (Rds(on), package) and whether a heatsink is
  needed. Unknown until the strip is picked.
- **12 V → board power.** Buck converter off the same 12 V rail, or a second USB supply?
  One rail is tidier; USB is simpler while developing.
- **Gate resistor value.** ~100 Ω is the usual starting point; confirm against the chosen
  MOSFET's gate charge and the 4 kHz switching rate.
- **Pinout.** Defaults are GPIO 4 / 5 / 6, chosen because they are free of every special
  function on the S3. Confirm against the actual board.

## Pins that are not free on an ESP32-S3

Do not assign a channel to these:

| Pins | Why |
|---|---|
| 0, 3, 45, 46 | strapping pins, sampled at boot |
| 19, 20 | native USB D-/D+ |
| 26-32 | SPI flash |
| 33-37 | octal PSRAM — the bench board has 8 MB of it, so these are taken |
| 43, 44 | UART0, the serial console |

GPIO 4, 5, 6 are clean on every S3 module and are the Kconfig defaults. Confirmed free on
the bench board; still worth a look at the silkscreen before soldering.

## Safety notes

- 12 V at a few amps is not a shock risk but is very much a fire risk. Fuse the supply.
- Never hot-plug the strip with the PSU live.
- A floating MOSFET gate can turn the channel on at random. Every gate gets a pulldown
  to GND so the lamp is dark while the ESP32 boots.
