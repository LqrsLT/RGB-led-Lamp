# Matter

Implemented in `main/matter_handler.cpp`. Written, flashed, exercised and **commissioned
into Google Home on 2026-08-21**, on the dev board with no LEDs attached. This is how it
works and what VolumetricDisplay learned the hard way, so this project does not relearn it.

`/home/lqrslt/Projects/Zelf/VolumetricDisplay/main/matter_handler.cpp` is the older
implementation it was cribbed from. It is a harder case (seven endpoints), so the helpers
were taken and the topology was not.

## Setup

esp-matter is at `/home/lqrslt/esp-matter`, main branch `71caf4cf` (2026-05-12), with
connectedhomeip vendored under `connectedhomeip/connectedhomeip`. Build with:

```bash
. /home/lqrslt/esp-idf-v5.5.4/export.sh
. /home/lqrslt/esp-matter/export.sh
idf.py build
```

The wiring is already in `CMakeLists.txt` and `sdkconfig.defaults.matter` — both are
inert until `ESP_MATTER_PATH` is exported.

## Topology

Four endpoints: the lamp, and one per colour channel.

| Endpoint | Device type | Carries |
|---|---|---|
| 1 | `extended_color_light` | colour, master brightness, master on/off |
| 2 | `dimmable_light` | channel a: on/off + level |
| 3 | `dimmable_light` | channel b: on/off + level |
| 4 | `dimmable_light` | channel c: on/off + level |

Endpoints 2, 3 and 4 are the driver's three outputs, not three named colours. Which star
each one lights is a Kconfig setting, see `hardware.md`. The order is fixed for good: the
endpoint ids live in the fabric, so renumbering them would point every controller at the
wrong emitter.

The channel endpoints exist because Matter has no per channel concept inside a colour
light, and the lamp needs each emitter dimmable and switchable on its own. Output is the
product of both layers, all in linear light:

```
duty = L(master_brightness) x srgb_linear(colour) x L(channel_level)
       x master_on x channel_on
```

`L()` is the CIE lightness curve, so a channel at 50% looks half as bright, the same as
the master slider. Verified on the bench: white at 50% is duty 3045 on each channel, and
red at 50% of that is 546.

Google Home will show four devices. The three channels arrive as unnamed dimmable lights
and have to be named during setup; Matter has no way to suggest a name for a non-bridge
endpoint.

The default `extended_color_light` advertises XY and colour temperature but **not**
HueSaturation, and Google Home's voice colour handling ("set the lamp to blue") wants
HS. It is added explicitly:

```cpp
if (cluster_t *cc = cluster::get(endpoint::get_id(ep), ColorControl::Id)) {
    cluster::color_control::feature::hue_saturation::config_t hs;
    cluster::color_control::feature::hue_saturation::add(cc, &hs);
}
```

`ColorCapabilities` has to be set by hand to match (`0x19` = HS | XY | CT). esp-matter
updates the feature map when a feature is added but leaves that attribute at whatever the
config says, and controllers read it to decide which colour controls to show. Same story
for `ColorTempPhysicalMin/MaxMireds`, which default to 0: the lamp advertises 153..500
mireds, 6500 K to 2000 K.

## What the code does

| Matter | Lands in | Via |
|---|---|---|
| OnOff | `LampState.on` | direct |
| LevelControl CurrentLevel (1..254) | `LampState.brightness` (0..255) | linear, no curve |
| ColorControl CurrentX/CurrentY | `LampState.rgb` | `xy16_to_rgb`, both halves cached |
| ColorControl CurrentHue/Saturation | `LampState.rgb` | `hue_sat_to_rgb`, sibling read from the store |
| ColorControl ColorTemperatureMireds | `LampState.rgb` | `mireds_to_rgb` |
| Channel endpoint OnOff | `LampState.channel_on[i]` | direct |
| Channel endpoint CurrentLevel | `LampState.channel_level[i]` | linear, then `led_driver`'s per channel gain |

The level mapping stays linear on purpose. Matter's level is what the Home app shows as a
percentage, and the perceptual curve already lives one layer down in `led_driver`, so
bending it here would apply the curve twice. Colour is normalised to full brightness and
intensity rides on LevelControl, which is the same split `led_driver` expects.

State goes the other way through `report_state()`, which pushes on/off, level and both
colour encodings with `attribute::report()`. `report()` writes the store and marks the
value dirty for subscribers but never fires the update callback, so a console-driven change
cannot bounce back in. VolumetricDisplay's `s_suppress_cb` flag is not needed here.

`restore_state()` runs right after `esp_matter::start()` and reads OnOff, CurrentLevel and
the colour attributes back out of the store. The CHIP stack has already reloaded them from
NVS by then, so that is the whole of "the lamp comes back the way you left it".

## Commissioning

`CONFIG_ENABLE_TEST_SETUP_PARAMS` defaults to `y`, which gives passcode 20202021 and
discriminator 0xF00: **manual pairing code 34970112332**, the same one VolumetricDisplay
uses. No factory partition, no provisioning step. The firmware prints the code and the QR
payload at boot.

Read the payload off the device rather than trusting this file:
`matter onboardingcodes ble` prints the QR string and the manual code, `matter config`
prints pin, discriminator, vendor and product. Confirmed 2026-08-21: QR
`MT:Y.K9042C00KA0648G00`, manual 34970112332, pin 20202021, discriminator 0xF00.

In the Google Home app the path is **+ → Set up a device → New device**. The "Works with
Google Home" brand search is account linking for cloud brands and will never find a Matter
device. The commissioning window is open for 15 minutes after boot; reset the board to
reopen it. Once commissioned, BLE advertising stops (`matter ble adv state` says disabled,
which is the quickest confirmation that a fabric exists), and re-pairing needs
`matter esp factoryreset`.

**A half-finished pairing looks like a dead lamp.** On 2026-11-28 the lamp came up with a
Google fabric in storage but no Wi-Fi network and `DefaultAclStorage: 0 entries loaded`,
so BLE was off and Google Home could never reach it. The boot log gives it away with
`wifi:Haven't to connect to a suitable AP now!` after `Fabric already commissioned`. Fix
is `matter esp factoryreset`, delete the devices in the app, pair again. Do not cut power
until the log says `Commissioning completed successfully`; the first attempt after the
reset also hit `Failsafe timer expired` and only the retry went through.

Vendor 0xFFF1 / product 0x8000 are the test ids, and they stay that way: the test
certification declaration is issued for exactly that pair, so a tidier looking product id
is a good way to have Google Home refuse to commission. This is fine for a lamp in a
house and is not fine for a product.

## The console alongside it

With Matter in the build the chip shell owns the console UART, so the lamp's own commands
are registered on it and reached as `matter esp lamp ...`:

```
matter esp lamp status
matter esp lamp on
matter esp lamp level 40
matter esp lamp rgb ff8800
matter esp lamp a 50         # one channel's trim, percent
matter esp lamp b off        # one channel off, keeps its level
matter esp factoryreset      # chip-shell builtin, drops the fabric
```

Without Matter the same commands run on a plain `esp_console` REPL as `lamp ...`. Two
readers on one UART is the thing to avoid; that is why it is one or the other.

## Things that will bite

Handled in the code, listed so nobody undoes one by accident:

- **Partial attribute writes.** Google Home sends CurrentX and CurrentY as two separate
  writes. Computing RGB after the first one produces a wrong colour for a frame. The
  handler caches the halves and only converts when both have arrived. Hue and saturation
  deliberately do *not* wait: a hue slider only ever writes hue, so the other half is read
  out of the attribute store, which during a `PRE_UPDATE` still holds its committed value.
  That is both what controllers are showing and what the lamp is showing, and it means no
  cached state to race with the console task.
- **`on_level` must be null.** Leave `level_control.on_level` at its default and every
  OnOff 0→1 transition snaps CurrentLevel back to it, which reads as "the lamp forgot my
  brightness". Set `nullable<uint8_t>()`.
- **Start-up attributes must be null too.** `start_up_on_off`, `start_up_current_level`
  and `start_up_color_temperature_mireds` are all `nullptr`, which is Matter for "come
  back the way you were".
- **Deferred persistence for rapid attributes.** A brightness slider fires an attribute
  write per tick. `attribute::set_deferred_persistence(attr)` keeps that off the flash;
  CurrentLevel, CurrentX, CurrentY, CurrentHue, CurrentSaturation and the mireds all get
  it.
- **Callback re-entry.** Mirroring with `attribute::update()` would trigger the update
  callback again. Use `attribute::report()`, which does not.
- **Nested writes are rejected** (error 258) if you write an attribute from inside a
  `PRE_UPDATE` callback. Nothing in this handler does, so there is no `ScheduleWork`
  dance. If that ever changes, defer it with
  `chip::DeviceLayer::PlatformMgr().ScheduleWork(fn, arg)`.
- **Never touch the attribute store off-thread** without the stack lock. `update()` and
  `report()` take it themselves, so do not wrap them in a `ScopedChipStackLock` as well.
- **Matter owns mDNS.** If anything else ever advertises a service, Matter must start first.
- **Commissioning needs BLE**, which needs `CONFIG_BT_NIMBLE_ENABLED=y`. Already in
  `sdkconfig.defaults.matter`.
- **`E esp_matter_feature: Feature map attribute cannot be null` at boot is esp-matter's
  own.** It fires inside `node::create()`, before any of this project's endpoints exist,
  so it is a root node cluster in esp-matter, not the lamp. Confirmed by the log order on
  2026-08-21. Harmless, and not worth chasing again.
- **esp-matter logs a banner line per attribute write.** Mirroring touches a dozen
  attributes, and at 115200 baud that is over a tenth of a second of blocked console per
  mirror. `matter_handler::start()` drops that tag to `ESP_LOG_WARN`; put it back with
  `esp_log_level_set("esp_matter_attribute", ESP_LOG_INFO)` when you need to see what a
  controller is writing.
- **CurrentLevel is nullable**, so its null marker is 255 and a value has to be built with
  `esp_matter_nullable_uint8(nullable<uint8_t>(v))`. A plain `esp_matter_uint8` is a type
  mismatch the stack rejects with `ESP_ERR_INVALID_ARG`.

## Colour conversion

Matter speaks CIE xyY (CurrentX/CurrentY as uint16), hue/sat (0..254), and mireds. The
lamp speaks three PWM duties. `xy16_to_rgb`, `hue_sat_to_rgb`, `mireds_to_rgb`,
`rgb_to_xy16` and the sRGB gamma helpers came over from VolumetricDisplay, where they are
tested against a real Google Home. `rgb_to_hue_sat` is the one addition, so a console
colour can be mirrored back in both encodings.

Note what those helpers do **not** do: they normalise so the brightest channel is 1.0
and let LevelControl carry intensity separately. That is the right split for this lamp
too. Where this lamp differs is at the output: three real 12 V channels with their own
efficiency and perceived brightness, so "full red" and "full green" will not look
equally bright. That correction is `led_driver`'s job, not Matter's.
