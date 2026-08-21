# Architecture

Small project, deliberately flat. `main/` is the app; `components/` holds anything with a
clean boundary worth reusing or testing on its own.

## Today

```
main/
├── main.cpp             # glue: banner, NVS, driver, Matter, console. No logic.
├── lamp_state.hpp/.cpp  # the one source of truth for colour + brightness + on/off
├── matter_handler.hpp/.cpp  # Matter endpoint, attribute callbacks, state mirroring
├── lamp_console.hpp/.cpp    # `lamp` commands, the fallback control surface
├── Kconfig.projbuild    # pins, polarity, PWM frequency
├── CMakeLists.txt       # matter_handler.cpp joins only when ESP_MATTER_PATH is set
└── idf_component.yml    # just an IDF version floor

components/
└── led_driver/          # colour + perceived brightness to three PWM duties
```

Data flow, one direction per hop:

```
Google Home ──Matter──> matter_handler ──> LampState ──> led_driver ──> LEDC ──> PT4115s
                             │                  ▲
                             └── mirrors back ──┴── lamp_console (serial fallback)
```

Matter writes attributes, the handler turns them into lamp state, the state renders. A
console command goes straight into lamp state and then asks the handler to mirror it back,
so a controller never shows a colour the lamp is not showing.

## Persistence

There is no `lamp_store` component. The CHIP attribute store already persists OnOff,
CurrentLevel and the colour attributes in NVS, and `matter_handler::restore_state()` reads
them back after `esp_matter::start()` and pushes them into `LampState`. One copy of the
truth on flash, written by the layer that owns it.

The cost is that the restore happens after the Matter stack is up rather than in the first
100 ms of boot. The lamp renders once, after the restore, so the wait is dark rather than
a flash of the wrong colour. A build without Matter has no persistence and comes up on the
defaults in `lamp_state.hpp`.

## Rules that shape this

- **Components are leaves.** `led_driver` does not know Matter exists, or what a lamp is.
  Cross-component glue lives in `main/`.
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

## Matter shape

Four endpoints: an **Extended Color Light** for the lamp, and a **Dimmable Light** per
colour channel so each emitter can be trimmed or switched on its own.

| Endpoint | Cluster | Carries |
|---|---|---|
| 1 | OnOff | on / off |
| 1 | LevelControl | brightness, 1..254, linear into the driver's 0..255 |
| 1 | ColorControl | CurrentX/CurrentY, HueSaturation, ColorTemperature |
| 2, 3, 4 | OnOff + LevelControl | one channel's switch and trim, multiplying the colour |

HueSaturation is added on top of the device type, which only brings xy and colour
temperature, because Google Home's voice colours want it. `ColorCapabilities` is set by
hand to match, since esp-matter does not derive it from the feature map.

Google Home writes ColorControl attributes one at a time, so an xy colour change arrives as
two separate writes; `matter_handler.cpp` holds the halves until both land. Hue and
saturation do not wait, because a hue slider only ever writes hue: the other half is read
back out of the attribute store, which still holds its committed value during the callback.

Mirroring uses `attribute::report()`, which writes the store without firing the update
callback, so a console-driven change cannot loop back in as a fake controller write. That
replaces the suppress flag VolumetricDisplay needed.
