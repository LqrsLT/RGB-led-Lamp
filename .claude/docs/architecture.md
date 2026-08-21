# Architecture

Small project, deliberately flat. `main/` is the app; `components/` holds anything with a
clean boundary worth reusing or testing on its own.

## Today (M0, scaffold)

```
main/
├── main.cpp             # boot banner + LEDC init + hue sweep smoke test
├── Kconfig.projbuild    # pins, polarity, PWM frequency
├── CMakeLists.txt       # Matter deps appear only when ESP_MATTER_PATH is set
└── idf_component.yml    # just an IDF version floor

components/              # empty
```

`main.cpp` does everything, on purpose. It is a smoke test: flash it, watch the three
channels fade through a hue sweep, and you know the wiring is right.

## Target (M3)

```
main/
├── main.cpp             # wiring only: init, then hand control to Matter
├── lamp_state.hpp       # the one source of truth for colour + brightness + on/off
└── matter_handler.cpp   # Matter endpoint, attribute callbacks, state mirroring

components/
├── led_driver/          # RGB -> three PWM duties. Gamma, transitions, nothing else.
└── lamp_store/          # NVS persistence for the last state
```

Data flow, one direction per hop:

```
Google Home ──Matter──> matter_handler ──> LampState ──> led_driver ──> LEDC ──> MOSFETs
                             │                  │
                             └── mirrors back ──┴──> lamp_store (NVS, debounced)
```

## Rules that shape this

- **Components are leaves.** `led_driver` does not know Matter exists. `lamp_store` does
  not know what a colour means. Cross-component glue lives in `main/`.
- **One state object.** Colour, brightness and on/off live in exactly one place. Matter's
  attribute store is a mirror of it, not the truth. Two sources of truth is how the
  Home app and the lamp end up disagreeing about whether the light is on.
- **The render path never blocks.** No NVS writes, no network, no logging in a loop that
  is driving PWM.
- **Fallible calls return `std::expected`.** See `.claude/rules/error-handling.md`.

## Why no web UI

VolumetricDisplay has one and it was worth it there: seven endpoints, six animations,
plenty to poke at. This lamp has three numbers. Matter covers all three, and a second
control surface means a second copy of the state to keep in sync. The serial console
(`CONFIG_ENABLE_CHIP_SHELL`) covers debugging. Revisit only if commissioning turns out
to be so painful that a fallback is needed.

## Matter shape (planned)

One endpoint: **Extended Color Light**. Clusters:

| Cluster | Carries |
|---|---|
| OnOff | on / off |
| LevelControl | brightness, 1..254 |
| ColorControl | CurrentX/CurrentY, HueSaturation, ColorTemperature |

Google Home writes ColorControl attributes one at a time, so an xy colour change arrives
as two separate writes. Cache the partial value and only recompute RGB once both have
landed — VolumetricDisplay's `matter_handler.cpp` has the working version of this,
`PendingXY` / `PendingHS`. Copy that pattern rather than rediscovering it.
