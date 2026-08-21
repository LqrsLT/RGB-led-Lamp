---
description: Start idf.py serial monitor (Ctrl+] to exit)
---

Run `idf.py monitor` in the foreground via the pyenv wrapper:

```bash
PATH="/home/lqrslt/.pyenv/shims:$PATH" PYENV_VERSION=3.11.9 bash -c '. /home/lqrslt/esp-idf-v5.5.4/export.sh >/dev/null && idf.py monitor'
```

Backtraces auto-decode against `build/RGBLedLamp.elf`. If the user pastes a crash decoded
against a stale ELF, tell them to rebuild first.

Once Matter is in the build, this console also carries the chip-shell: `matter esp
factoryreset`, `matter esp wifi`, and the diagnostics commands.

Exit sequence: `Ctrl+]`. Do not background this — the user needs the live stream.
