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

## Topology change, 2026-08-21

The user wants per LED control from Google Home: tune the brightness of each of the three
channels, and be able to switch one off. That reverses the "one endpoint is the honest
model" decision below, deliberately and with the reason on record.

```
endpoint 1  extended_color_light   colour, master brightness, master on/off
endpoint 2  dimmable_light         red channel:   on/off + level
endpoint 3  dimmable_light         green channel: on/off + level
endpoint 4  dimmable_light         blue channel:  on/off + level
```

Output per channel, all in linear light:

```
duty = L(master_brightness) x srgb_linear(colour) x L(channel_level)
       x master_on x channel_on
```

`L()` is the CIE lightness curve `led_driver` already uses, so a channel set to 50% looks
half as bright, the same as the master slider. The channel gain is a second multiplier
inside `led_driver`, which is also where the per-channel calibration from M1 will land;
the two multiply and stay separate.

Google Home will show four devices. The three channels arrive as unnamed dimmable lights
and have to be named in the app during setup. Matter has no way to hand a controller a
useful default name for a non-bridge endpoint.

## Steps

- [x] `source ~/esp-matter/export.sh` and confirm a clean build with the Matter deps in.
      This alone is worth doing early — it is a slow first build and a good place for
      surprises.
- [x] `LampState`: on/off, brightness, RGB. Atomics, one owner.
- [x] Endpoint creation: `extended_color_light`, `on_level` explicitly null, HueSaturation
      feature added, deferred persistence on CurrentLevel / CurrentX / CurrentY.
- [x] Attribute update callback: OnOff, LevelControl, ColorControl (xy, hue/sat, mireds),
      each writing into `LampState`.
- [x] Partial-write caching for the xy pair. `PendingHS` turned out to be unnecessary:
      reading the sibling attribute out of the store during the callback gives the same
      answer with no state to keep, and no state the console task can race with.
- [x] Re-entry guard around state mirroring. Replaced by `attribute::report()`, which
      writes the store without firing the callback at all.
- [x] Remove the hue sweep and the raw UART reader from `main.cpp`. Control now comes from
      Matter, with a `lamp` command set on the console as the fallback.
- [x] Flash and boot the Matter build. 2026-08-21: boots, restores state, BLE advertising,
      mDNS commissionable, console up.
- [x] Per channel endpoints: three dimmable lights, level and on/off each, folded into
      `led_driver` as a per channel gain.
- [x] Commission into Google Home. 2026-08-21, via **+ → Set up a device → New device** and
      the QR payload; the brand search under "Works with Google Home" is the wrong path and
      never finds a Matter device. BLE advertising stops afterwards, which is the quickest
      proof a fabric exists.
- [ ] Test from the app: on/off, brightness slider, colour wheel, colour temperature, and
      each channel's own slider and switch.
- [x] Power cycle test: 2026-08-21, over the console. Set colour #ff0000, master 30%, red
      channel 50%, green channel off; hard reset; all four came back exactly. State lives
      in the CHIP attribute store, so this is M4 as well.
- [ ] Test by voice: "turn the lamp blue", "dim the lamp to 20%", "make the lamp warmer".
- [ ] Name the three channel endpoints in the Home app and check they are distinguishable.
- [x] Decide on test setup params vs a real factory partition, and write down which.

## Decisions

- ~~One endpoint, not several.~~ **Reversed 2026-08-21.** One endpoint is the honest model
  for a lamp with one colour, but the user wants to tune and switch the three LEDs
  individually, and Matter has no per channel concept inside a colour light. Three extra
  dimmable lights is the only way a controller can address them. VolumetricDisplay's
  reason for many endpoints was different (no Google Home UI for Mode Select); the shape
  is the same.
- No web UI as a fallback control surface — see `.claude/docs/product.md` non-goals.
- **`attribute::report()` instead of a suppress flag.** esp-matter has `report()`, which
  writes the attribute store and marks the value dirty for subscribers but never calls the
  update callback. VolumetricDisplay's `s_suppress_cb` bool predates that, or ignored it.
  Mirroring a console-driven change can therefore not bounce back into lamp state, and
  there is no flag to get wrong.
- **No deferred `ScheduleWork` needed.** `report()` and `update()` take the stack lock
  themselves, and nothing in the attribute callback writes an attribute, so the nested
  write that costs error 258 never happens. Mirroring runs on the console task instead.
- **The Matter attribute store is the persistence layer.** OnOff, CurrentLevel and the
  colour attributes are already persisted by the CHIP stack, so state survives a power cut
  without a `lamp_store` component. `restore_state()` reads them back after
  `esp_matter::start()` and pushes them into `LampState`. That is what `state-persistence`
  was for in the Matter build; a non-Matter build still boots to the defaults.
- **Console commands go through the chip shell** (`matter esp lamp ...`) when Matter is in
  the build, because the shell owns the console UART and a second reader would fight it.
  Without Matter the same commands are registered on an `esp_console` REPL (`lamp ...`).
  One implementation, two registrations.
- **Test setup parameters, default values.** `CONFIG_ENABLE_TEST_SETUP_PARAMS` defaults to
  `y`, giving passcode 20202021 and discriminator 0xF00, which is manual pairing code
  **34970112332** — the same one VolumetricDisplay commissioned with. No factory partition,
  no provisioning step. Vendor 0xFFF1 / product 0x8000 stay at the test defaults too: the
  test certification declaration is issued for exactly that pair, and changing the product
  id to look tidier is a good way to have Google Home refuse to commission.
- **No hue/saturation cache.** VolumetricDisplay kept a `PendingHS` pair with guessed
  fallbacks. During a `PRE_UPDATE` the sibling attribute still holds its committed value,
  so reading it back is both simpler and more correct, and it removes a piece of state the
  console task would otherwise write from another thread.
- **Boot renders once, after the restore.** `LampState` setters render immediately, but
  nothing calls one until Matter has had its say, so a lamp that was off does not flash
  white for a second on every power-up.

## Open question the first commissioning raised

All three channel switches came back off after setup, while the main light still read on at
100%. The main tile can therefore say "on" with the lamp dark. That is what independent
channel switches mean, but it may not be what a person expects. Options if it grates:
turning the master on could force any all-off channel set back on, or the master's reported
on/off could follow "at least one channel on". Neither is obviously right; decide with the
real lamp in front of you.

## Open questions

- Does colour temperature need to actually work, or is it enough that it does not error?
  An RGB lamp fakes white; how bad it looks depends on the strip.
- Factory reset path: chip-shell `matter esp factoryreset` over serial is enough while
  developing. Does the finished lamp need a physical way to decommission it?
- Google Home shows one lamp; the console can set a colour Google Home did not choose.
  `report_state()` pushes both xy and hue/sat back so either colour mode reads right, but
  it deliberately leaves `ColorMode` alone. Watch whether a controller ever shows a stale
  colour after a console change.

## Verified on the bench, 2026-08-21

- Boots, restores state, BLE advertising and mDNS commissionable, console up.
- `lamp rgb ff0000` zeroes green and blue duty; `lamp red 50` gives duty 546 against
  white's 3045, which is the CIE curve doing what it should; `lamp red off` gives 0 and
  keeps the level for when it comes back.
- Everything survives a hard reset.
- The `Feature map attribute cannot be null` error at boot comes from inside
  `node::create()`, before any of this project's endpoints exist. It is esp-matter's own,
  not the lamp's.

## Blocked on

Nothing in firmware. The remaining steps need M1 hardware and a Google Home account, and
"does the colour look right" cannot be answered until there is light to look at.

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

## What the code ended up doing differently

- Trap 2 does not apply: nothing writes an attribute from inside the callback, so there is
  no deferred `ScheduleWork` and no error 258 to dodge.
- Trap 3's suppress flag is gone, replaced by `attribute::report()`.
- `ColorCapabilities` has to be set by hand (`0x19` = HS | XY | CT). esp-matter fills the
  feature map when a feature is added but leaves that attribute at whatever the config
  says, and Google Home reads it to decide which colour controls to show.
- `ColorTempPhysicalMin/MaxMireds` default to 0, which is not a usable range. Set to
  153..500 mireds (6500 K..2000 K).
