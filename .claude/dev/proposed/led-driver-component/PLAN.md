# led_driver component

## Why

`main.cpp` currently writes raw PWM duties. That is fine for a smoke test and wrong for a
lamp. Three things have to happen between "the colour is #FF8800" and "these are the duty
cycles", and none of them belong in `main.cpp`:

1. **Gamma.** Perceived brightness is roughly the 2.2 power of duty. Linear duty makes the
   bottom of a fade steppy and the top flat.
2. **Channel balance.** Green LEDs are far more efficient than red or blue at equal
   current, so equal duty is not white. Needs a per-channel scale measured on the real strip.
3. **Transitions.** A colour change should ease over ~300 ms, not snap. Snapping looks
   cheap and, on a 12 V strip, can be audible.

## Approach

- `components/led_driver/` — a leaf component. It knows about LEDC, gamma, and three
  channels. It does not know Matter, NVS, or what a "lamp" is.
- Public surface is small:
  ```cpp
  std::expected<void, LED_ERRORS> init(const Config& cfg);
  void set_rgb(uint8_t r, uint8_t g, uint8_t b);         // target colour, 0..255 each
  void set_brightness(uint8_t level);                     // 0..255, scales all channels
  void set_transition_ms(uint32_t ms);
  ```
- Target colour and current colour are separate. A timer task steps current toward target
  each frame, so callers never block and never see a half-applied colour.
- Gamma as a compile-time `constexpr` lookup table, 256 entries into 13-bit duty. No
  `powf` on the render path.
- Per-channel scale factors from Kconfig, defaulting to 1.0, filled in once M1 measures
  the real strip.

## Steps

- [ ] Scaffold the component, move the LEDC init out of `main.cpp` into it.
- [ ] Gamma LUT, generated `constexpr` at compile time. Verify the low end: steps 1, 2, 3
      must be visibly different, not all "off".
- [ ] Brightness as a separate multiplier from colour, so LevelControl and ColorControl
      map cleanly onto it later.
- [ ] Transition engine: target/current split, fixed 60 Hz step task.
- [ ] Per-channel scaling from Kconfig.
- [ ] Replace the hue sweep in `main.cpp` with a call into the component, keeping the
      sweep as a `LAMP_SMOKE_TEST` Kconfig option.

## Decisions

- Gamma 2.2 as the default, tunable. It is the sRGB-ish convention and the Matter colour
  helpers already assume sRGB gamma on the input side.
- Colour as three `uint8_t`, not float. It is what Matter's conversions produce and what
  a human reads in hex.

## Open questions

- Does brightness scale before or after gamma? Before is "dim the colour", after is "dim
  the light". After is probably what a person expects — verify by eye on hardware.
- Is 60 Hz enough for a transition step rate, or does a slow fade show banding at 13-bit?
- Does the transition need easing, or is linear fine at 300 ms?

## Blocked on

M1 for the channel scaling numbers. Everything else can be written and reviewed first.
