---
description: Open idf.py menuconfig
---

Run `idf.py menuconfig` via the pyenv wrapper:

```bash
PATH="/home/lqrslt/.pyenv/shims:$PATH" PYENV_VERSION=3.11.9 bash -c '. /home/lqrslt/esp-idf-v5.5.4/export.sh >/dev/null && idf.py menuconfig'
```

This is interactive — tell the user to switch to the terminal; you cannot drive the TUI.

The project's own settings live under **RGB LED Lamp**:
- `LED channels → Red / Green / Blue channel GPIO` — pin assignment
- `LED channels → Channels are active low` — for high-side or inverting gate drivers
- `PWM frequency (Hz)` — default 4000, ceiling 9765 at 13-bit resolution

After exit, `sdkconfig` is regenerated. It is gitignored, so nothing to stage — but if a
setting should be the new default for everyone, put it in `sdkconfig.defaults` and say so.
