# led_driver component

## Why

`main.cpp` writes raw PWM duties. Duty is not brightness. The eye's response to light is
close to a cube root, so half duty looks roughly three quarters as bright, and a linear
duty ramp looks like it rushes the bottom and crawls at the top.

The requirement, in the user's words: **when the Matter app says 50%, it must look 50%.**
That is the whole reason this component exists, and it has to be right before Matter lands
on top of it — otherwise every brightness bug afterwards is ambiguous.

## The curve

Perceived lightness is CIE L*, defined against relative luminance Y:

```
Y = ((L* + 16) / 116)³        for L* > 8
Y = L* / 903.3                for L* ≤ 8   (linear near black)
```

So "50% brightness" means L* = 50, which is **Y = 0.184** — about 18% duty, not 50%.

| Asked | L* | Duty |
|---|---|---|
| 25% | 25 | 5.1% |
| 50% | 50 | 18.4% |
| 75% | 75 | 48.3% |
| 100% | 100 | 100% |

This works because PWM into a constant-current driver is close to linear in light output:
the LED runs at its set current or not at all, so average flux tracks duty. That is a real
advantage of PWM dimming over analog dimming here, where efficiency and colour both shift
with current.

Colour is a separate axis. RGB values arrive in sRGB space, which has its own gamma (≈2.4
with a linear toe), so a colour channel is linearised with the sRGB transfer function
before it scales the luminance. Brightness in CIE L*, colour in sRGB, multiplied in linear
space.

## Approach

- `components/led_driver/` — a leaf. It knows LEDC, the two curves, and three channels. It
  does not know Matter, NVS, or what a lamp is.
- Both curves are 256-entry lookup tables built once at `init()`. No `powf` after boot.
- 14-bit PWM resolution: the S3's LEDC ceiling, and the low end of the CIE curve needs the
  headroom. L* = 1 is 0.11% duty, which is 18 counts at 14 bits but only 9 at 13.
- 14 bits caps the PWM frequency at 80 MHz / 16384 = 4882 Hz. Irrelevant here — the PT4115
  wants ~500 Hz for dimming depth, so the two constraints do not fight.
- Public surface stays small:
  ```cpp
  std::expected<void, LED_ERRORS> init(const Config& cfg);
  void set_rgb(uint8_t red, uint8_t green, uint8_t blue);    // colour, sRGB
  void set_brightness(uint8_t level);                        // perceived, 0..255
  void set_channel_gain(Channel channel, uint8_t level);     // per channel trim, 0..255
  ```
- Config comes from the caller, not from Kconfig directly, so the component stays reusable
  and `main/` remains the only thing that reads `CONFIG_LAMP_*`.

## Steps

- [x] Component scaffold, LEDC init moved out of `main.cpp`.
- [x] CIE L* lookup table for brightness, sRGB lookup table for colour.
- [x] 14-bit resolution, PWM default dropped to 500 Hz for the PT4115.
- [x] Bench control of the curve. The M0 auto-ramp was replaced on 2026-08-21 by console
      commands (`lamp level 25`, `lamp rgb ff0000`, `lamp red 50`), which are better for
      judging the curve because each step can be held and measured.
- [ ] Bench check: does the ramp *look* even, or does it still rush one end?
- [ ] Find the lowest level that still lights, at 500 Hz. That is the PT4115's floor, and
      it sets whether the bottom of the curve is reachable at all.
- [x] Per-channel gain in the driver (`set_channel_gain`), on the same CIE curve as the
      master brightness. Matter drives it from one dimmable light endpoint per channel.
- [ ] Per-channel *calibration* from Kconfig, once M1 measures relative brightness. That
      is a second factor: it multiplies the user's gain rather than replacing it, so the
      lamp can be trimmed to white without the sliders lying about where they are.
- [ ] Transition engine: target/current split so colour changes ease instead of snapping.

## Decisions

- **CIE L*, not gamma 2.2.** Gamma 2.2 is an approximation of the same curve; L* is the
  actual definition of perceived lightness and costs nothing extra as a lookup table. At
  50% they differ by about 4 percentage points of duty, which is visible side by side.
- **Brightness and colour use different curves.** Brightness is a perceptual request from a
  human, so CIE L*. Colour arrives as sRGB, so the sRGB transfer function. Using one curve
  for both would be wrong in one of the two directions.
- **Lookup tables built at init, not `constexpr`.** `powf` is not usable in a constant
  expression portably. 256 iterations once at boot is not worth fighting the compiler over.
- **Float in the setters, never in a loop.** `set_rgb` and `set_brightness` are event-driven,
  called on a slider move or a ramp step, not per PWM cycle.

## Open questions

- Does brightness scale before or after the colour curve? Currently brightness is converted
  to luminance and multiplies the linearised colour — "dim the light" rather than "dim the
  colour". Verify by eye that a dim red still reads as red and not as brown.
- Is the bottom of the CIE curve reachable? The PT4115 has a minimum duty that depends on
  PWM frequency. If L* below about 5 all lands under that floor, the lamp will snap to black
  instead of fading out, and the fix is a lower PWM frequency.
- Does the ramp need easing at the ends, or is linear-in-L* enough to look natural?

## Blocked on

Per-channel calibration needs M1's measurements. Everything else is done or bench-testable
now, and the per channel gain it will multiply into already exists.
