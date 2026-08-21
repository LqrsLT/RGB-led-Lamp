# Product — what the RGB LED Lamp is

A lamp with three separate **12 V LED channels** — one red, one green, one blue — driven
by an **ESP32-S3** and controlled from **Google Home over Matter**. Point of the thing:
mix a good colour, from your phone or your voice, with no cloud account and no vendor app.

## Who it's for

Lars, in Lars's house. One physical unit. Anyone in the house should be able to say "set
the lamp to warm orange" and have it work, without being told which app to install.

## What "done" looks like (v1)

- The lamp commissions into Google Home from the standard pairing flow.
- On / off, brightness, and colour all work from the Home app and from voice.
- Each of the three channels can be dimmed or switched off on its own, so the mix can be
  trimmed once the real emitters are in.
- Colour mixing looks right: a fade from red to blue passes through purple, not through
  a dim brown notch. Low brightness stays smooth, not steppy.
- State survives a power cut. Plug it back in, it comes back the way you left it.
- No cloud dependency. Router down, phone gone, the lamp still holds its last state.

## Non-goals

- **No web UI.** Deliberate call, 2026-08-21. Matter is the only control surface. The
  serial console is the debug surface. VolumetricDisplay has a web UI; this doesn't.
- **No Wi-Fi credentials in Kconfig.** Matter commissioning provisions the network.
- **No addressable LEDs.** Three analogue channels, one colour for the whole lamp. Each
  channel can be trimmed or switched off on its own from Google Home, which is calibration
  and taste, not per-pixel control. If per-pixel ever comes up it's a different product.
- **No battery.** Mains powered, 12 V.
- **No animations.** A lamp, not a light show. Slow transitions between colours are in
  scope; fire and rainbow effects are not.

## Roadmap

| Milestone | What lands | State |
|---|---|---|
| M0 | Project scaffold, hello-world firmware that fades the three channels | **done** 2026-08-21 |
| M1 | Hardware: driver board designed, parts ordered, one channel bench-tested | next, `dev/active/hardware-design` |
| M2 | `led_driver` component: gamma-corrected colour model, smooth transitions | **code done** 2026-08-21, `dev/active/led-driver-component`. Transitions still to do, curve unjudged until there is light |
| M3 | Matter extended colour light, commissions into Google Home | **done** 2026-08-21. Four endpoints, commissioned into Google Home. Voice and colour behaviour still unjudged |
| M4 | State persistence in NVS, restore on boot | **done** 2026-08-21 via the CHIP attribute store, verified across a hard reset. `dev/proposed/state-persistence` stays parked for the no-Matter case |
| M5 | Enclosure, permanent wiring, lives in a room | not planned yet |

M1 is now the only thing in the way. The firmware side of M2, M3 and M4 is done and on the
board; none of it can be *judged* until there is light to look at.
