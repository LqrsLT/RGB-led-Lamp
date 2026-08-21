# Hardware design — 3-channel 12 V driver

## Why

The firmware scaffold builds and flashes, but there is nothing to light up. Everything
after M1 (colour model, Matter, persistence) can be written blind but cannot be judged
without light. This is the blocking workstream.

## Approach

- One ESP32-S3 board, three low-side N-channel MOSFETs, one 12 V supply shared with the
  board's own power.
- Logic-level MOSFETs so the 3.3 V GPIO drives the gate directly. No gate driver IC.
- Gate resistor per channel to tame the switching edge, pulldown per channel so the lamp
  is dark while the ESP32 boots or is unplugged.
- Build one channel on a breadboard first, measure it, then commit to three on perfboard.
- Firmware side needs nothing new: the hello-world hue sweep in `main/main.cpp` is the
  bench test. Wire it up, flash, watch it fade.

## Steps

- [ ] Pick the LED strips. Three single-colour 12 V runs, or one common-anode RGB strip?
      Record the current draw per channel at full brightness.
- [ ] Pick the MOSFET from that current. Logic-level Vgs(th), Rds(on) low enough that it
      runs cool without a heatsink at the measured current. IRLZ44N or AO3400-class
      depending on scale.
- [ ] Pick the S3 board. DevKitC-1 unless there is a reason not to — it has the USB
      serial path and a 5 V input already.
- [ ] Decide board power: buck off the 12 V rail, or separate USB. USB while developing
      is fine; the final unit should be one plug.
- [ ] Size the fuse for the 12 V rail.
- [ ] Breadboard **one** channel. Confirm: full on is fully bright, full off is fully
      dark, no whine at 4 kHz, MOSFET stays cool after ten minutes at full duty.
- [ ] Confirm the GPIO choice against the real board's silkscreen. Update the Kconfig
      defaults if 4 / 5 / 6 are not free.
- [ ] Build all three channels. Run the hue sweep. Look for: does a red-to-blue fade pass
      through a convincing purple, or does it dip dark in the middle?
- [ ] Measure relative channel brightness at equal duty. Write the numbers into
      `.claude/docs/hardware.md` — M2's per-channel scaling needs them.
- [ ] Update `.claude/docs/hardware.md`: replace every "open question" with a measured
      answer and a part number.

## Decisions

- Low-side switching over high-side, because 3.3 V logic drives a logic-level N-MOSFET
  gate directly and the LED anodes can sit at a constant 12 V. High-side would need a
  P-MOSFET plus level shifting for no gain.
- One LEDC timer for all three channels, so the PWM edges stay aligned and the channels
  cannot tear against each other.
- 13-bit resolution at 4 kHz: 8192 steps keeps the bottom of a fade smooth, and 4 kHz is
  above audible whine while staying well inside the 80 MHz APB budget (freq * 8192 must
  stay under 80 MHz, so 9765 Hz is the hard ceiling).
- Pins default to GPIO 4 / 5 / 6, the S3 pins free of strapping, USB, flash and PSRAM
  duty on every module. Kconfig-overridable because the board is not chosen yet.

## Open questions

- Strip type and current per channel? Everything electrical hangs off this.
- One 12 V rail for both LEDs and board, or two supplies?
- Gate resistor value — start at 100 Ω, confirm against the chosen MOSFET's gate charge.
- Does the lamp need a physical button at all, or is Matter-only genuinely enough? The
  answer changes the enclosure, so decide before M5, not after.
