# State persistence

> **Parked 2026-08-21, mostly solved elsewhere.** The Matter build persists on/off,
> brightness and colour in the CHIP attribute store, and `matter_handler::restore_state()`
> pushes them back into `LampState` after `esp_matter::start()`. What is written below
> only buys two things now: state in a build without Matter, and a correct colour in the
> first 100 ms of boot instead of after the stack comes up. Neither is worth a component
> until someone is annoyed by them.

## Why

"Plug it back in and it comes back the way you left it" is in the v1 definition of done.
A lamp that boots to full white after a power cut is a lamp people unplug.

Matter persists its own attributes, but that only helps once the stack is up and a
controller has spoken to it. The lamp should be the right colour before that — within a
second of power, not after Wi-Fi associates.

## Approach

- `components/lamp_store/` — a leaf component over NVS. Stores on/off, brightness, RGB.
  Knows nothing about Matter or LEDC.
- Write debounced: a brightness slider drags out dozens of changes a second, and flash
  wear is real. Coalesce and write at most once every few seconds, plus once on a clean
  change of state.
- Read once at boot, before `led_driver` starts, so the first frame is already right.

## Steps

- [ ] Component scaffold, NVS namespace, versioned struct so a later field addition does
      not brick the stored blob.
- [ ] Debounced writer: dirty flag plus a timer, not a write per set.
- [ ] Load at boot into `LampState` before the render task starts.
- [ ] Test: set a colour, pull power, plug in. Same colour, no flash of white.
- [ ] Confirm the write cadence is sane — count writes during a 30 second slider drag.

## Decisions

- NVS rather than a file: three small values, no filesystem needed, and NVS survives an
  OTA. The partition table already has an `nvs` partition.
- Store RGB, not the Matter xy/hue values. RGB is what the lamp renders; the Matter
  representation is a controller concern and Matter persists its own copy anyway.

## Open questions

- Should a power cut restore "on", or always boot off? A lamp that turns itself on when
  the power comes back at 3am is a bad lamp. Probably restore the colour but respect the
  last on/off state, with the option to force-off on boot.
- Does the debounce interact badly with Matter's own deferred persistence? Both are
  writing to the same flash.

## Blocked on

M2 and M3. Cheap to add once `LampState` exists.
