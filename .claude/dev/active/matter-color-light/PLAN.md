# Matter extended colour light

## Why

The product is "control the lamp from Google Home". This is that. Everything else is
plumbing that makes this look good.

## Approach

- One endpoint, `extended_color_light`, with HueSaturation added explicitly on top of the
  default XY + colour temperature. Google Home's voice colour handling wants HS.
- `main/matter_handler.cpp`, modelled on VolumetricDisplay's, minus the multi-endpoint
  mode-switching machinery. Take its colour conversion helpers verbatim — they are tested
  against a real Google Home.
- Matter provisions Wi-Fi during commissioning. No `wifi_manager`, no Kconfig credentials.
- `LampState` in `main/` is the single source of truth. The Matter attribute store mirrors
  it, and `led_driver` renders it.

## Steps

- [ ] `source ~/esp-matter/export.sh` and confirm a clean build with the Matter deps in.
      This alone is worth doing early — it is a slow first build and a good place for
      surprises.
- [ ] `LampState`: on/off, brightness, RGB. Atomics, one owner.
- [ ] Endpoint creation: `extended_color_light`, `on_level` explicitly null, HueSaturation
      feature added, deferred persistence on CurrentLevel / CurrentX / CurrentY.
- [ ] Attribute update callback: OnOff, LevelControl, ColorControl (xy, hue/sat, mireds),
      each writing into `LampState`.
- [ ] Partial-write caching for xy and hue/sat pairs. Copy `PendingXY` / `PendingHS`.
- [ ] Re-entry guard around state mirroring.
- [ ] Commission into Google Home. Test from the app: on/off, brightness slider, colour
      wheel, colour temperature.
- [ ] Test by voice: "turn the lamp blue", "dim the lamp to 20%", "make the lamp warmer".
- [ ] Decide on test setup params vs a real factory partition, and write down which.

## Decisions

- One endpoint, not several. VolumetricDisplay needed seven because Google Home has no UI
  for the Mode Select cluster and each animation had to be its own addressable thing. A
  lamp has no modes. One endpoint is the honest model.
- No web UI as a fallback control surface — see `.claude/docs/product.md` non-goals.

## Open questions

- Does colour temperature need to actually work, or is it enough that it does not error?
  An RGB lamp fakes white; how bad it looks depends on the strip.
- Factory reset path: chip-shell `matter esp factoryreset` over serial is enough while
  developing. Does the finished lamp need a physical way to decommission it?

## Blocked on

M2 (`led_driver`) for the output side, M1 for anything worth looking at.

## Implementation notes lifted from VolumetricDisplay

Read out of `/home/lqrslt/Projects/Zelf/VolumetricDisplay/main/matter_handler.cpp` on
2026-08-21. These are the non-obvious parts — the ones that cost that project real time.

**Helpers to copy verbatim** (they are tested against a real Google Home):

| Function | Does |
|---|---|
| `xy16_to_rgb(x16, y16)` | CIE xyY with Y=1 to sRGB, normalised so the brightest channel is 1 |
| `hue_sat_to_rgb(hue8, sat8)` | Matter's 0..254 hue/sat encoding to sRGB |
| `mireds_to_rgb(mireds)` | colour temperature, Tanner Helland black-body approximation |
| `rgb_to_xy16(rgb, &x, &y)` | the way back, for mirroring state to controllers |
| `srgb_gamma` / `srgb_inv_gamma` | the sRGB transfer function both directions |

Note the deliberate split in those helpers: colour is normalised to full brightness and
LevelControl carries intensity separately. That matches `led_driver` exactly — colour in
sRGB, brightness through the CIE curve — so the two layers compose without a second
gamma being applied by accident.

**Three API traps:**

1. `push_level` must build its value with `esp_matter_nullable_uint8(nullable<uint8_t>(v))`.
   CurrentLevel is a nullable uint8 in the spec, and pushing a plain `esp_matter_uint8`
   is a type mismatch the chip stack rejects with `ESP_ERR_INVALID_ARG`.
2. **Writing an attribute from inside a `PRE_UPDATE` callback is rejected** as a nested
   write (error 258). Anything that needs to write back has to be deferred with
   `chip::DeviceLayer::PlatformMgr().ScheduleWork(fn, arg)`, which runs on the CHIP thread
   under the stack lock but outside the original write's call chain.
3. The callback fires as `PRE_UPDATE`; ignore every other `callback_type_t`. Guard
   re-entry with a plain `bool` suppress flag — safe unlocked because both the callback
   and the mirroring run on the CHIP thread.

**Mapping onto this project's layers:**

```
Matter OnOff        -> LampState.on
Matter CurrentLevel -> LampState.brightness   (1..254 -> 0..255 perceived, linear)
Matter ColorControl -> LampState.rgb          (xy / hue-sat / mireds -> sRGB)
                       LampState -> led_driver::set_rgb + set_brightness
```

The level mapping stays linear on purpose. Matter's level is what the Home app shows as a
percentage, and the perceptual curve already lives one layer down in `led_driver`, so
bending it here would apply the curve twice.

## Next session starts here

1. `source ~/esp-matter/export.sh` and run a build with no code changes, to pay the first
   Matter compile and flush out any IDF 5.5.4 incompatibility before writing anything.
2. `main/lamp_state.hpp` — atomics for on/off, brightness, rgb. One owner.
3. `main/matter_handler.cpp` — endpoint plus the callbacks, using the notes above.
4. Keep the serial console commands working alongside Matter. They are the fallback when
   commissioning misbehaves, and this project has no web UI.
