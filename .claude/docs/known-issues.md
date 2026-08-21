# Known issues and footguns

Live list. Add to it when something costs more than ten minutes.

## Build

- **A Kconfig `bool` that is `n` is not defined at all.** `CONFIG_LAMP_ACTIVE_LOW ? a : b`
  in C++ is a compile error, not a false. Read it with `#if` and hoist it into a
  `constexpr bool`. Cost this project one failed build on day one; `main.cpp` shows the
  pattern.
- **IDF's include-what-you-require check is strict.** Including `esp_flash.h` means
  `spi_flash` has to be in the component's `REQUIRES`, even though it links fine
  otherwise. The error message names the fix; read it rather than guessing.
- **First Matter build is very slow** and jumps the binary past 1 MB. Not a regression.

## Hardware (anticipated, nothing measured yet)

- **Floating MOSFET gates.** Between power-on and LEDC init the gate is undriven and the
  channel can sit anywhere. Pulldown on every gate.
- **PWM frequency vs whine.** Under ~2 kHz some strips and cheap PSUs are audible. 4 kHz
  is the default for that reason. If it whines anyway, the supply is the suspect.
- **Perceived brightness is not duty.** 50% duty does not look half as bright. Without
  gamma correction the bottom of a fade is steppy and the top is flat. This is `led_driver`'s
  job, see `dev/proposed/led-driver-component`.
- **Channels are not equally bright.** Green LEDs are typically far more efficient than
  red or blue at the same current, so equal duty is not white. Needs per-channel scaling
  measured against the actual strip.

## Matter

See `.claude/docs/matter.md` — partial attribute writes, `on_level`, deferred persistence,
callback re-entry. All four are known VolumetricDisplay bugs; do not rediscover them.
