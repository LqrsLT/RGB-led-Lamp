---
description: Flash firmware to the ESP32-S3 (auto-detect port) and optionally start monitor
---

Run `idf.py flash` through the pyenv wrapper (system python3 is 3.14, IDF venv is 3.11):

```bash
PATH="/home/lqrslt/.pyenv/shims:$PATH" PYENV_VERSION=3.11.9 bash -c '. /home/lqrslt/esp-idf-v5.5.4/export.sh >/dev/null && idf.py flash'
```

Port auto-detection is the default — do not pass `-p` unless the user has said which port.

If the user said "flash and monitor" or `$ARGUMENTS` contains `monitor`, swap `flash` for
`flash monitor`.

What a good flash looks like right now (M0): the boot banner logs the chip info and the
configured pins, then the three channels sweep through a hue cycle. If a channel never
lights, that is a wiring or a pin-assignment question before it is a firmware question —
check `idf.py menuconfig` under "RGB LED Lamp".

On failure:
- "Failed to connect" / "Wrong boot mode" → hold BOOT, press RESET, release BOOT.
- "Permission denied" on `/dev/ttyACM*` → user is not in the `uucp` / `dialout` group.
- "No serial ports found" → board not plugged in, or the kernel didn't enumerate it.

Never `sudo` the flash command — fix the permissions properly instead.
