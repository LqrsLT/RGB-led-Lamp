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

## Flashing

- **Console on the wrong USB path.** The bench board reaches the host through a CH343
  UART bridge, not the S3's native USB. With `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y` the
  logs go out GPIO 19/20 and the board looks dead while running perfectly. Console must
  stay `CONFIG_ESP_CONSOLE_UART_DEFAULT=y`. Cost this project one silent flash.
- **A plain `cat /dev/ttyACM0` misses the banner** — the board has already booted by the
  time the read starts. Pulse RTS to reset while reading; snippet in
  `.claude/docs/build-and-flash.md`.
- **`Detected size(16384k) larger than ... (4096k)`** is expected: 16 MB chip, 4 MB build
  config, 4 MB partition layout. Not a fault.

## Hardware (anticipated, nothing measured yet)

- **Floating PT4115 DIM pin means FULL BRIGHTNESS.** DIM has an internal pull-up to a 5 V
  rail, so an undriven GPIO — during reset, before LEDC init, on an unprogrammed board —
  turns the channel fully on. Every DIM pin needs a 10 kΩ pulldown to GND.
- **PWM frequency vs dimming depth.** The PT4115 manages 5000:1 dimming at 100 Hz but only
  25:1 at 20 kHz, where the minimum duty is 4%. Too fast and every saturated colour and
  every dim setting becomes impossible. Target ~500 Hz, verify on the bench.
- **A capacitor on the module's DIM pin** (some PT4115 boards fit one) makes PWM sluggish
  and destroys low-duty response. Check before blaming the firmware.
- **Perceived brightness is not duty.** 50% duty does not look half as bright. Without
  gamma correction the bottom of a fade is steppy and the top is flat. This is `led_driver`'s
  job, see `dev/proposed/led-driver-component`.
- **Channels are not equally bright.** At equal current the three Cree emitters differ in
  both efficiency and how the eye weights them, so equal duty is not white. Needs
  per-channel scaling measured against the real LEDs.
- **Red thermal droop.** AlInGaP red loses output as it heats far more than green or blue.
  A lamp that drifts colour as it warms up is a thermal problem, not a firmware one.

## Matter

See `.claude/docs/matter.md` — partial attribute writes, `on_level`, deferred persistence,
callback re-entry. All four are known VolumetricDisplay bugs; do not rediscover them.
