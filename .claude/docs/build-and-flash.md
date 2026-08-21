# Build & flash

## The wrapper

System `python3` is 3.14; the IDF 5.5 venv is Python 3.11. Plain `source export.sh`
fails, so pyenv pins 3.11 first. Every `idf.py` call runs inside this:

```bash
PATH="/home/lqrslt/.pyenv/shims:$PATH" PYENV_VERSION=3.11.9 bash -c '
  . /home/lqrslt/esp-idf-v5.5.4/export.sh >/dev/null && idf.py build
'
```

Swap the final command:

| Action | Final command |
|---|---|
| Incremental build | `idf.py build` |
| Flash + monitor | `idf.py flash monitor` |
| Flash explicit port | `idf.py -p /dev/ttyACM0 flash` |
| Menuconfig | `idf.py menuconfig` |
| Binary footprint | `idf.py size` |
| Remove objects, keep sdkconfig | `idf.py clean` |
| Remove everything | `idf.py fullclean` |

`fullclean` wipes `sdkconfig`, so menuconfig settings (pins, polarity, PWM frequency) go
back to the `sdkconfig.defaults` values. That is survivable here precisely because the
defaults are checked in — keep them honest.

Slash commands wrap the wrapper: `/build`, `/flash`, `/monitor`, `/menuconfig`, plus
`/clean` and `/size` from the `esp-idf@claude-kit` plugin.

## Building with Matter

Matter is **off** unless `ESP_MATTER_PATH` is exported. The top-level `CMakeLists.txt`
checks for it and, when present, adds the esp-matter component dirs and appends
`sdkconfig.defaults.matter`. So:

```bash
# without Matter (what the scaffold builds today)
. /home/lqrslt/esp-idf-v5.5.4/export.sh && idf.py build

# with Matter (once matter_handler.cpp exists)
. /home/lqrslt/esp-idf-v5.5.4/export.sh
. /home/lqrslt/esp-matter/export.sh
idf.py build
```

esp-matter lives at `/home/lqrslt/esp-matter` (main branch, `71caf4cf`, 2026-05-12).
The first Matter build is slow — tens of minutes — and the binary jumps from ~190 KB to
well over 1 MB. That is expected, not a regression.

Switching Matter on or off changes the sdkconfig, so `idf.py fullclean` between the two
modes if the build does something strange.

## Target

```bash
idf.py set-target esp32s3
```

Set once after a fresh checkout. `CMakeLists.txt` also pins `IDF_TARGET` so a wrong-target
build is hard to do by accident.

## Artifacts

`project(RGBLedLamp)` in the top-level `CMakeLists.txt`, so the build produces
`build/RGBLedLamp.elf` / `.bin` / `.map`. Manual backtrace decoding:

```bash
xtensa-esp32s3-elf-addr2line -e build/RGBLedLamp.elf 0x40123456
```

## Troubleshooting

| Symptom | First thing to check |
|---|---|
| `Failed to connect... Wrong boot mode` | Hold BOOT, press RESET, release BOOT, retry |
| `Permission denied: '/dev/ttyACM0'` | User not in `uucp` / `dialout` group |
| `'CONFIG_FOO' was not declared in this scope` | Kconfig `bool` that is off is undefined — read it with `#if` |
| `fatal error: 'xxx.h' file not found` | Missing entry in `main/CMakeLists.txt`'s `reqs` |
| `undefined reference to ...` | Same — component not linked |
| `ESP_MATTER_PATH not set` in cmake output | Expected, unless you meant to build with Matter |
| Backtrace doesn't decode | Stale ELF, rebuild before re-running monitor |

## Known-good build

2026-08-21, IDF 5.5.4, no Matter: `RGBLedLamp.bin` = 0x2de40 (~187 KB), 90% free in the
1.9 MB ota_0 partition.
