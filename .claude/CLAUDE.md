# RGB LED Lamp — ESP32-S3 Matter colour lamp

ESP-IDF C++ project. Three **12 V LED channels** (one red, one green, one blue) driven by
PWM off an **ESP32-S3**, controlled from **Google Home over Matter**. The point is good
colour mixing, locally, with no cloud account and no vendor app.

**Read `.claude/docs/product.md` first** — what it is, what "done" means, and what is
deliberately out of scope. Architecture and rules are downstream of product intent.

**The lamp hardware does not exist yet.** An ESP32-S3 devkit is on the bench and runs the
firmware, but there is no driver board, no strips, and nothing measured.
`.claude/docs/hardware.md` separates what is decided from what is still open, and
`.claude/dev/active/hardware-design/PLAN.md` is the live workstream. Don't write code that
assumes a pinout, a strip, or a current.

## Quick context

- **MCU:** ESP32-S3 devkit on `/dev/ttyACM0` — rev v0.2, 16 MB flash, 8 MB octal PSRAM,
  CH343 bridge. Built for a 4 MB layout so it runs on any module. Console is UART0.
- **Output:** 3 × LEDC PWM channels, one shared timer, into the DIM pin of a **PT4115**
  constant-current driver each, feeding Cree star LEDs. The channels are **a, b and c**,
  on GPIO 11, 46 and 18 (opto LED returns on 10, 3 and 17, held low): which star is which colour is a Kconfig map, not a pin choice,
  because the wiring order is not known until the lamp is lit. 3.3 V drives DIM directly.
  PWM must run **slow** (~500 Hz) — the PT4115's dimming ratio collapses from 5000:1 at
  100 Hz to 25:1 at 20 kHz. The Kconfig default is 500 Hz, to be confirmed on the bench.
- **Framework:** ESP-IDF 5.5.4 at `/home/lqrslt/esp-idf-v5.5.4`. No Arduino.
- **C++ standard:** C++23 (`std::expected`, `std::optional`, ranges).
- **Matter:** esp-matter at `/home/lqrslt/esp-matter` (main, `71caf4cf`). **Optional in the
  build** — the CMake wiring only activates when `ESP_MATTER_PATH` is exported, so a plain
  `idf.py build` works today without it.
- **Style enforcement:** `.clang-format` (LLVM base, Allman braces, 4-space indent, 100 col),
  applied by the `esp-idf@claude-kit` plugin's post-edit hook.

## Current state (M3 on hardware, not yet commissioned)

The firmware is the lamp. `main/` boots the driver, brings up Matter and hands over;
Google Home is the control surface and the serial console is the fallback. The M0 hue
sweep and its raw UART reader are gone.

| Piece | Does |
|---|---|
| `main/main.cpp` | glue only: banner, NVS, driver, Matter, console |
| `main/lamp_state.cpp` | the one source of truth. Lamp on/off, brightness, colour, plus each channel's own on/off and trim |
| `main/matter_handler.cpp` | four endpoints, attribute callbacks, mirroring, restore at boot |
| `main/lamp_console.cpp` | `lamp on \| off \| level <0-100> \| rgb <rrggbb> \| a\|b\|c on\|off\|<0-100> \| status` |
| `components/led_driver/` | colour, perceived brightness and a per channel gain to three PWM duties |

Matter topology: endpoint 1 is the Extended Color Light (colour + master brightness),
endpoints 2, 3 and 4 are Dimmable Lights, one per channel, so a single emitter can be
dimmed or switched off. Details in `.claude/docs/matter.md`.

**Flashed, exercised and commissioned into Google Home on 2026-08-21**: boots, restores
state, console commands drive all three channels, colour and levels survive a hard reset,
and the four endpoints show up in the Home app as four devices. State persists in the CHIP
attribute store, so there is no separate NVS component. Still no LEDs attached, so nothing
about how it *looks* is known.

Builds both ways, which is the point of the `ESP_MATTER_PATH` switch: **297 KB without
Matter**, **1.5 MB with it** (2026-08-21, IDF 5.5.4).

## Where to read before acting

| Task type | Read first |
|---|---|
| Understanding the project | `.claude/docs/product.md` |
| Any code change | `.claude/rules/coding-style.md`, `.claude/rules/error-handling.md` |
| Anything electrical, pins, MOSFETs | `.claude/docs/hardware.md` |
| Stand, enclosure, 3D printing | `.claude/dev/active/lamp-stand/PLAN.md` |
| New component | `.claude/docs/architecture.md` |
| Matter work | `.claude/docs/matter.md` — read it all, it is a list of bugs already paid for |
| ESP-IDF / RTOS / drivers | `.claude/rules/esp-idf.md` |
| Build / flash / Matter build | `.claude/docs/build-and-flash.md` |
| Multi-session feature work | `.claude/dev/` (`proposed/` → `active/` → `closed/`) |
| Something surprising broke | `.claude/docs/known-issues.md` |

## Hard rules (do not violate)

1. **Never invent ESP-IDF or esp-matter APIs.** Grep `/home/lqrslt/esp-idf-v5.5.4/components/`
   or `/home/lqrslt/esp-matter/components/` first. esp-matter examples on the web are stale.
2. **All fallible ops return `std::expected<T, E>`** — no exceptions, no out-params, no
   sentinel returns.
3. **Components are leaves.** They do not include other project components. Glue lives in
   `main/`. `led_driver` must not know Matter exists.
4. **One source of truth for lamp state.** Colour, brightness and on/off live in exactly one
   place; the Matter attribute store mirrors it. Two sources of truth is how the Home app
   and the lamp end up disagreeing.
5. **Every pin comes from Kconfig.** The hardware is not built. No pin literals in function
   bodies. See `main/Kconfig.projbuild`.
6. **No Wi-Fi credentials in Kconfig.** Matter commissioning provisions the network.
7. **Naming is non-negotiable.** See `.claude/rules/coding-style.md`.
8. **No new dependencies** without explicit approval. Check `main/idf_component.yml` first.
9. **Always write plans to disk before executing.** Multi-step work goes to
   `.claude/dev/active/<slug>/PLAN.md` **before** implementation, and gets updated as
   decisions land. Not in chat. Lifecycle: `proposed/` → `active/` → `closed/`, moved with
   `git mv`. See `.claude/dev/README.md`.
10. **Nothing hard-fails at boot.** A missing or miswired peripheral logs and degrades. The
    lamp being dark is a bug; the lamp panicking in a boot loop is worse.
11. **Verify with a build.** Every non-trivial change ends with `idf.py build` before it is
    reported done. A green build is the proof. Say so when it fails.
12. **Git.** `main` is the working branch. Commit in small units, one commit per unit,
    one-line Conventional Commits messages, no scope parens, no emojis, no Claude
    attribution. Pushing is allowed here — private repo, full rights on every branch.
    See `.claude/rules/git.md`.

## Build flow

System `python3` is 3.14 but the IDF 5.5 venv is 3.11, so pyenv pins 3.11 before sourcing:

```bash
PATH="/home/lqrslt/.pyenv/shims:$PATH" PYENV_VERSION=3.11.9 bash -c '
  . /home/lqrslt/esp-idf-v5.5.4/export.sh >/dev/null && idf.py build
'
```

Swap the final command for `flash monitor`, `menuconfig`, etc. Add
`. /home/lqrslt/esp-matter/export.sh` before `idf.py` to pull Matter into the build.

Slash commands: `/build`, `/flash`, `/monitor`, `/menuconfig`, plus `/clean` and `/size`
from the `esp-idf@claude-kit` plugin.

## Folder map (.claude/)

```
.claude/
├── CLAUDE.md          # this file — always loaded
├── README.md          # human-facing overview
├── settings.json      # shared (tracked) — claude-kit plugins, perms
├── settings.local.json# personal (gitignored)
├── agents/            # specialised subagents
├── commands/          # slash commands
├── dev/               # feature notes: proposed/ → active/ → closed/
├── docs/              # project knowledge Claude reads
└── rules/             # hard coding rules
```

Hooks, formatting and the comment-style skill come from `claude-kit`, not from a local
`hooks/` folder. `/plugin` syncs them.
