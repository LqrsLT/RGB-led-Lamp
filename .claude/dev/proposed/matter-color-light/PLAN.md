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
