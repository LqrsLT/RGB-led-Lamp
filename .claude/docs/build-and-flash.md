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
# without Matter: same firmware, console control only
. /home/lqrslt/esp-idf-v5.5.4/export.sh && idf.py build

# with Matter: the real thing
. /home/lqrslt/esp-idf-v5.5.4/export.sh
. /home/lqrslt/esp-matter/export.sh
idf.py build
```

`main/CMakeLists.txt` adds `matter_handler.cpp` and defines `LAMP_MATTER_ENABLED` only in
the second case, so the no-Matter build is a real build, not a stub.

esp-matter lives at `/home/lqrslt/esp-matter` (main branch, `71caf4cf`, 2026-05-12).
The first Matter build is slow — tens of minutes — and the binary jumps from ~190 KB to
well over 1 MB. That is expected, not a regression.

Switching Matter on or off changes the sdkconfig, and an existing `sdkconfig` wins over
`sdkconfig.defaults*`, so a Matter build on top of a plain one keeps the plain one's
answers for anything both define. **Delete `sdkconfig` (or `idf.py fullclean`) when
switching modes.** `dependencies.lock` also gets rewritten each way; that churn is
expected.

The pairing code is the test one, **34970112332**, printed at boot along with the QR
payload. See `.claude/docs/matter.md`.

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

## Known-good builds

Both on 2026-09-09, IDF 5.5.4, esp-matter `71caf4cf`, after the channels went neutral:

| Build | Binary | Free in ota_0 | Hardware |
|---|---|---|---|
| No Matter | ~298 KB (0x48dd0) | 85% | builds, not flashed |
| Matter | ~1.5 MB (0x17b0d0) | 21% | builds; last flashed 2026-08-21 on the now dead board |

The Matter build is what the board is running: boot banner, four Matter endpoints, state
restored from the attribute store, console commands driving all three channels, and state
surviving a hard reset. Not yet commissioned into Google Home.

## The dev board

An ESP32-S3 devkit is on `/dev/ttyACM0`. What the ROM and esptool report:

| | |
|---|---|
| Chip | ESP32-S3 (QFN56), revision v0.2 |
| Flash | 16 MB |
| PSRAM | 8 MB embedded, octal (AP_3v3) |
| USB | CH343 USB-serial bridge (`1a86:55d3`), **not** the S3's native USB |
| MAC | 24:58:7c:da:7a:74 |

Two consequences, both already handled in `sdkconfig.defaults`:

- **Console is UART0** (`CONFIG_ESP_CONSOLE_UART_DEFAULT=y`), on GPIO 43/44, which is what
  the CH343 is wired to. Selecting `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG` instead sends every
  log line to GPIO 19/20, which no cable is attached to — the board boots fine and looks
  dead.
- **The build says 4 MB flash** while the chip has 16 MB, so the bootloader logs
  `Detected size(16384k) larger than the size in the binary image header(4096k)`. Harmless:
  the 4 MB layout is what `partitions.csv` is sized for, and it runs on any module. Grow
  both together if the extra space is ever wanted.

The octal PSRAM occupies GPIO 33-37 on this module, so those are unavailable for channels.
The Kconfig defaults (40, 41, 42) are clear of it.

## Capturing a boot log without an interactive monitor

`idf.py monitor` needs a terminal. To grab the banner from a script, pulse the reset line
and read, since the board has usually finished booting before a plain `cat` starts:

```python
import serial, time
s = serial.Serial("/dev/ttyACM0", 115200, timeout=0.2)
s.dtr = False        # GPIO0 stays high, so it boots normally
s.rts = True         # EN low, chip in reset
time.sleep(0.15)
s.rts = False        # release, chip boots
end = time.time() + 6
out = bytearray()
while time.time() < end:
    out += s.read(4096)
print(out.decode("utf-8", "replace"))
```
