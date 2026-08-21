# RGB LED Lamp

A colour-mixing lamp: three 12 V LED channels — one red, one green, one blue — driven by
PWM from an **ESP32-S3** and controlled from **Google Home over Matter**. No cloud account,
no vendor app, no web UI. Just a lamp that is the colour you asked for.

## Status

**M0 — scaffold, flashed and booting.** The lamp hardware is not built yet; the firmware
runs on an ESP32-S3 devkit today.

`main/main.cpp` logs a boot banner and sweeps the three channels through a hue cycle. That
sweep doubles as the bench test: wire a channel, flash, watch it fade.

| Milestone | What lands | State |
|---|---|---|
| M0 | Scaffold + hello-world firmware | done |
| M1 | Driver board designed, parts ordered, one channel bench-tested | next |
| M2 | `led_driver`: gamma-corrected colour model, smooth transitions | planned |
| M3 | Matter extended colour light, commissioned into Google Home | planned |
| M4 | State persistence in NVS | planned |
| M5 | Enclosure and permanent wiring | not planned yet |

Plans live in `.claude/dev/` — `active/hardware-design/PLAN.md` is the live one.

## Hardware

| | |
|---|---|
| MCU | ESP32-S3 devkit on the bench (rev v0.2, 16 MB flash, CH343 bridge) |
| Channels | 3 × 12 V, red / green / blue, independently dimmed |
| Switching | Low-side logic-level N-channel MOSFETs, one per channel |
| PWM | LEDC, one shared timer, 13-bit at 4 kHz |
| Default pins | GPIO 4 (red), 5 (green), 6 (blue) — all Kconfig-overridable |

Only the MCU exists so far — no driver board, no strips, nothing measured. `.claude/docs/hardware.md` separates the decided
from the open, including the pins that are not free on an ESP32-S3.

## Build

ESP-IDF 5.5.4. The system Python is 3.14 and the IDF venv is 3.11, so pyenv pins 3.11
before sourcing:

```bash
PATH="/home/lqrslt/.pyenv/shims:$PATH" PYENV_VERSION=3.11.9 bash -c '
  . /home/lqrslt/esp-idf-v5.5.4/export.sh >/dev/null && idf.py build
'
```

Then `idf.py flash monitor`. Pins, polarity and PWM frequency are under
**RGB LED Lamp** in `idf.py menuconfig`.

### Building with Matter

Matter is optional and currently unused. The CMake wiring, the partition table and the
Matter sdkconfig block are already in place but stay inert until `ESP_MATTER_PATH` is
exported:

```bash
. /home/lqrslt/esp-idf-v5.5.4/export.sh
. /home/lqrslt/esp-matter/export.sh
idf.py build
```

Full detail in `.claude/docs/build-and-flash.md`.

## Layout

```
main/                 app: boot, LEDC init, hue sweep
components/           empty for now; led_driver and lamp_store land here
partitions.csv        esp-matter light layout, set from day one
sdkconfig.defaults    base config
sdkconfig.defaults.matter   appended only when building with Matter
.claude/              project knowledge, rules, plans, agents
```
