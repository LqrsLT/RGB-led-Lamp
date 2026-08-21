# Matter

Not implemented yet. This is the reference for when it is — and the pile of things
VolumetricDisplay learned the hard way, so this project does not relearn them.

`/home/lqrslt/Projects/Zelf/VolumetricDisplay/main/matter_handler.cpp` is the working
implementation to crib from. It is a harder case than this lamp (seven endpoints), so
take its helpers, not its topology.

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

One endpoint, `extended_color_light`. That is the whole device.

The default `extended_color_light` advertises XY and colour temperature but **not**
HueSaturation, and Google Home's voice colour handling ("set the lamp to blue") wants
HS. Add it explicitly:

```cpp
if (cluster_t *cc = cluster::get(endpoint::get_id(ep), ColorControl::Id)) {
    cluster::color_control::feature::hue_saturation::config_t hs;
    cluster::color_control::feature::hue_saturation::add(cc, &hs);
}
```

## Things that will bite

- **Partial attribute writes.** Google Home sends CurrentX and CurrentY as two separate
  writes. Computing RGB after the first one produces a wrong colour for a frame. Cache
  per-attribute and only convert when both have arrived. Same for hue/saturation.
- **`on_level` must be null.** Leave `level_control.on_level` at its default and every
  OnOff 0→1 transition snaps CurrentLevel back to it, which reads as "the lamp forgot my
  brightness". Set `nullable<uint8_t>()`.
- **Deferred persistence for CurrentLevel.** A brightness slider fires an attribute write
  per tick. `attribute::set_deferred_persistence(attr)` keeps that off the flash. Do the
  same for CurrentX / CurrentY.
- **Callback re-entry.** Mirroring state into the attribute store triggers the update
  callback again. VolumetricDisplay guards with a `s_suppress_cb` flag, safe as a plain
  bool because both run on the CHIP thread under the stack lock.
- **Never touch the attribute store off-thread** without `lock::ScopedChipStackLock`.
- **Matter owns mDNS.** If anything else ever advertises a service, Matter must start first.
- **Commissioning needs BLE**, which needs `CONFIG_BT_NIMBLE_ENABLED=y`. Already in
  `sdkconfig.defaults.matter`.

## Test setup parameters

For development, `CONFIG_ENABLE_TEST_SETUP_PARAMS=y` gives a fixed pairing code instead
of a per-device generated one — no factory partition provisioning needed. VolumetricDisplay
used manual code `34970112332`. Decide deliberately whether this lamp does the same;
it is fine for a house, not fine for a product.

## Colour conversion

Matter speaks CIE xyY (CurrentX/CurrentY as uint16), hue/sat (0..254), and mireds. The
lamp speaks three PWM duties. VolumetricDisplay's `matter_handler.cpp` already has
tested `xy16_to_rgb`, `hue_sat_to_rgb`, `mireds_to_rgb` and the sRGB gamma helpers —
lift them.

Note what those helpers do **not** do: they normalise so the brightest channel is 1.0
and let LevelControl carry intensity separately. That is the right split for this lamp
too. Where this lamp differs is at the output: three real 12 V channels with their own
efficiency and perceived brightness, so "full red" and "full green" will not look
equally bright. That correction is `led_driver`'s job, not Matter's.
