# Neutral output channels, colour assigned by config

**Status: active.** Opened 2026-09-09.

## Why

Two things forced this.

The Kconfig pin defaults were 40, 42 and 41, the JTAG pins, chosen when the bench board
was the only hardware. The rebuild moves to GPIO 12, 13 and 14, which are plain pins with
nothing else attached.

The bigger problem is that the firmware calls its three outputs `RED`, `GREEN` and `BLUE`
all the way down, and **nobody knows which emitter ends up on which output**. The stars
are bare Cree parts, the driver modules are interchangeable, and the wiring is hand
soldered. The previous board already produced green when the console was asked for red,
and the fix at the time was to swap the Kconfig pin numbers. That is the wrong lever: it
couples "which pin" to "what colour", so discovering the colour order means re-deciding
the pinout.

Split the two. An output is a numbered thing with a pin. A colour is an assignment onto
an output, made once the lamp is lit and someone can see it.

## Shape

Outputs become `A`, `B` and `C`, in Kconfig pin order. They carry no colour meaning.

`LED_DRIVER` still does sRGB, because sRGB is red, green and blue by definition. What it
stops doing is assuming red is output 0. `Config` gains a colour map: which output carries
the red emitter, which the green, which the blue. `set_rgb` routes through it.

Everything above the driver becomes colour blind. `LAMP_STATE` names its channels `a`, `b`
and `c`. The console gains `lamp a|b|c on|off|<0-100>`. Matter endpoints 2, 3 and 4 keep
their identity and their order, they are just labelled by output now.

Endpoint 1 is untouched. It is an Extended Color Light, it takes a colour, and the map
does its work below it.

## Bring-up this enables

1. Flash with the identity map, the default.
2. `lamp a 100`, then `b`, then `c`. Write down what colour each one actually is.
3. Set three Kconfig values to match. No rewiring, no pin change, no code change.
4. Endpoint 1 now mixes correctly.

## Steps

- [x] Kconfig: pins to 12, 13, 14 under neutral names. Add the three colour map values.
- [x] `LED_DRIVER`: `Channel` becomes A/B/C, `Config` takes a gpio array and a colour map.
- [x] `LED_DRIVER`: validate the map is a permutation, fall back to identity with a warning.
- [x] `LAMP_STATE`: channel names to a/b/c.
- [x] Console: accept a/b/c, update the usage line and `status`.
- [x] Matter: relabel the three channel endpoints, no topology change.
- [x] Docs: `hardware.md` pin table, `CLAUDE.md` console line, perfboard generator + svg.
- [x] Build both ways, with and without Matter.

## Decisions

**A, B, C rather than 0, 1, 2.** A console that answers to `lamp 0 100` reads like an
index into something. `lamp a 100` reads like a name for a wire.

**The map is a permutation, and a bad one degrades.** All three colours pointed at one
output is a config mistake, not a reason to refuse to boot. Log it, use identity, carry on.

**The driver keeps the colour maths.** Moving sRGB linearisation up into `main/` to make
the driver "pure" would spread the perceptual curve across two files for no gain. The
driver is a colour driver. It just no longer decides which wire is which.
