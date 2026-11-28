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
  2026-08-21: 1.5 MB, 21% free in the 1.9 MB app partition. If that gets tight, the
  esp-matter light example's `sdkconfig.defaults` has a long list of
  `CONFIG_SUPPORT_*_CLUSTER=n` lines that this project has not needed yet.
- **`target_compile_features(... cxx_std_23)` does not survive the Matter build.**
  esp-matter appends `-std=gnu++17` to the build wide `CXX_COMPILE_OPTIONS`, and that
  lands *after* anything set on the component target, so the last `-std` wins and
  `std::expected` stops existing. The fix in this project is a source level flag:
  `set_source_files_properties(<srcs> PROPERTIES COMPILE_OPTIONS "-std=gnu++23")`. Cost
  the first Matter build. Note VolumetricDisplay has the same broken pattern and gets
  away with it only because its code is C++17.
- **A stale symbol in `sdkconfig.defaults.matter` is a warning, not an error.**
  `unknown kconfig symbol 'X' assigned` in the build output means esp-matter renamed or
  dropped it and the setting is doing nothing. Read those lines.

- **System CMake 4.x breaks the configure step.** Arch moved to CMake 4.4 and IDF 5.5
  then picks `/usr/bin/clang-cl` as the compiler and fails with "C compiler is broken".
  Fix: `python $IDF_PATH/tools/idf_tools.py install cmake` (3.30.2), and `export.sh` puts
  it ahead of `/usr/bin/cmake`. Hit on 2026-11-28.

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

## Hardware

- **These PT4115 modules ship with the input capacitor footprint empty.** The seller's page
  and its reviews both say so; three of eighteen reviews call the board defective over it.
  A hysteretic buck draws pulsed input current, so with no cap at the VIN pads the supply
  lead inductance turns every switching edge into a spike on VIN — and the DIM pull-up
  goes to VIN, so the 8 V pad below spikes with it. Fit 100 µF plus 100 nF at each
  module's own pads. Bulk capacitance back at the PSU does not help; the wire between
  them is the problem.
- **A DC meter on a PWM line reads the average, not the peak.** The DIM pad measured 8 V on
  2026-09-03 and was written up as a pull-up to VIN. That was doubted for a week, because
  the lamp's previous dimmer was an NE555 module and a bipolar NE555 on 12 V swings to about
  10 V, which at ~75% duty averages to exactly 8 V on a meter. Retaken on 2026-09-10 with
  the 555 physically removed: still 8 V, so the pull-up is real. The lesson survives the
  false alarm — measure a switching node with a scope, or with everything that could be
  driving it disconnected.
- **The PT4115's DIM pin is rated −0.3 to 6 V absolute maximum.** An NE555 dimmer running
  off the same 12 V rail drives roughly 10 V into it. That is out of spec on its own,
  independent of anything the ESP32 does.
- **These PT4115 modules pull their DIM pad up to VIN through 4.7 kΩ, and it will kill an
  ESP32-S3.** Confirmed 8 V on 2026-09-10, 555 removed, nothing else on the pad, and
  cross-checked by resistance: 10 kΩ pulldown in circuit reads 3.3 kΩ to the GPIO point,
  which is 10 kΩ in parallel with 4.9 kΩ. A 220 Ω series resistor cannot save a GPIO from
  that, and it cannot drag DIM under the 0.3 V off threshold either. Desolder the `472`. The
  datasheet's internal pull-up goes to a 5 V rail through 200 kΩ and is
  harmless, but these boards fit *their own* pull-up to VIN, so a potentiometer can act as
  the bottom leg of an analog dimming divider. A pot does not care about 8 V. An
  ESP32-S3 GPIO, absolute maximum 3.6 V, does. With the ESP unpowered the pad drove
  through the I/O cell's ESD clamp diode and tried to supply the whole board through one
  pin. Cost one devkit and one driver module. **Measure the DIM pad against GND, with 12 V
  on and nothing else attached, before a GPIO ever touches it.** Fix is either lifting the
  module's pull-up or a stiffer pulldown, see `hardware.md`.
- **The two GND pads on a PT4115 module are the same net.** The chip has one GND pin;
  modules break it out twice for wiring convenience. There is no separate "signal ground"
  to isolate, and leaving the ESP32 ground disconnected does not protect it — it removes
  the return path for the DIM signal and leaves the two boards free to float volts apart.
  Continuity-test the two pads if in doubt; they beep.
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

- **`E esp_matter_feature: Feature map attribute cannot be null` at boot is esp-matter's,
  not ours.** It fires inside `node::create()`, before this project creates any endpoint,
  so it comes from a root node cluster in esp-matter itself. Confirmed by log order on
  2026-08-21 with markers either side. Harmless. Do not go looking for it in
  `matter_handler.cpp` again.
- **esp-matter prints a banner line per attribute write** (`esp_matter_attribute`, at
  INFO). Mirroring lamp state touches a dozen attributes, and at 115200 baud that is over
  a tenth of a second of blocked console each time. `matter_handler::start()` drops that
  tag to WARN; raise it again with `esp_log_level_set` when you need the trace.
- **One reader per console UART.** With `CONFIG_ENABLE_CHIP_SHELL=y` the chip shell owns
  UART0. A second reader (`uart_read_bytes`, an `esp_console` REPL) eats half the
  characters and both look broken. `lamp_console.cpp` picks one or the other, never both.
- **`attribute::update()` and `attribute::report()` take the stack lock themselves.**
  Wrapping them in a `ScopedChipStackLock` relies on esp-matter's already-taken tracking,
  which is only compiled in when `CHIP_STACK_LOCK_TRACKING_ENABLED` is on. Do not nest.
