---
description: Build the project with idf.py
---

Run an ESP-IDF build for the user.

Steps:
1. Always invoke through the pyenv wrapper — system `python3` is 3.14 but the IDF venv is 3.11:
   ```bash
   PATH="/home/lqrslt/.pyenv/shims:$PATH" PYENV_VERSION=3.11.9 bash -c '. /home/lqrslt/esp-idf-v5.5.4/export.sh >/dev/null && idf.py build'
   ```
2. If `$ARGUMENTS` mentions matter, source esp-matter too, before `idf.py`:
   ```bash
   . /home/lqrslt/esp-matter/export.sh >/dev/null
   ```
   Expect a long first build and a binary well over 1 MB. That is normal, not a regression.
3. If the build fails, summarize the first error (not the whole output) and propose a fix
   grounded in the actual error — do not guess. Check `.claude/docs/known-issues.md`, the
   Kconfig-bool-is-undefined and missing-REQUIRES traps both live there.
4. On success, report the binary size and the free space line from the build output.

Do NOT run `idf.py fullclean` unless the user explicitly asks. Incremental builds are the
default. `fullclean` wipes `sdkconfig`, which resets the pin and PWM settings to the
checked-in defaults.
