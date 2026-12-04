# RGB LED Lamp

A colour-mixing lamp on a 3D printed stand. Three LEDs, one red, one green and one blue,
each sit on their own adjustable arm and light up the wall or ceiling. Where the beams
overlap the colours mix. An **ESP32-S3** drives them, controlled from **Google Home over
Matter**. There's no cloud account, no vendor app and no web page.

More of my projects are on [larstokkie.com](https://larstokkie.com).

<!-- video: the lamp in the dark -->
https://github.com/user-attachments/assets/3c2e8554-007d-495d-8087-e2a99c6e138d

<!-- video: the same run with the lights on -->
https://github.com/user-attachments/assets/7a991557-389f-4952-bad1-198ba2b4ebe7

Both clips run the same sequence: the lamp fades up, then each LED fades out and back in
on its own, then the whole lamp fades off.

## Control

The lamp joins Google Home as one Matter device with four endpoints:

| Endpoint | Type | What it does |
|---|---|---|
| 1 | Extended Color Light | the whole lamp: on / off, brightness, colour |
| 2, 3, 4 | Dimmable Light | one LED each, to switch it off or trim it |

The per-LED endpoints exist because Matter has no way to address one channel inside a
colour light. They are useful for tuning the mix once the lamp stands in a room.

Matter runs on the local network, so the lamp keeps working when the internet doesn't. Its
state lives in the Matter attribute store, so after a power cut it comes back as it was.

For debugging there is a serial console (`lamp on`, `lamp rgb ff8800`, `lamp a 40`,
`lamp status`). `tools/lamp.py` wraps it in an interactive terminal tool with a breathing
test and a guided connection check.

## Hardware

| | |
|---|---|
| MCU | ESP32-S3 |
| LEDs | 3 Cree star emitters on heatsinks, under translucent PETG diffusers |
| Drivers | 3 PT4115 constant-current modules, one per LED |
| Dimming | LEDC PWM into each driver's DIM pin through an optocoupler |
| Power | 12 V 2 A brick, 1 A fuse, DD4012SA buck to 5 V for the ESP32 |

The LEDs are bare emitters, so they need constant current, not a voltage switch, and that
is the PT4115's job. The DIM pin turned out to sit at 8 V from inside the chip, which
killed an ESP32 and a driver on the first build. Every DIM is now driven through an
optocoupler, so the ESP32 never touches it. The full story, the measurements and the wiring are in
[`.claude/docs/hardware.md`](.claude/docs/hardware.md) and
[`wiring.svg`](.claude/docs/wiring.svg).

The firmware calls the outputs a, b and c, not red, green and blue. Which LED is which
colour is set in `menuconfig`, so learning the colour order never means changing the
pinout.

## The stand

Parametric FreeCAD model in [`mechanical/`](mechanical/README.md): a round base for the
board and three arms at 120 degrees. Every joint is a pair of toothed discs clamped by
one knob, so it holds its angle without creeping. Each arm has three of them (hinge, tilt
and pan), and together they let each light point anywhere in the half facing away from its
arm. Every part prints on a Bambu P2S, and every joint uses the same M3 x 25 bolt.

## Build

ESP-IDF 5.5.4 with [esp-matter](https://github.com/espressif/esp-matter). Matter is
switched on by having esp-matter exported, and without it the same firmware builds with
the serial console only.

```bash
. ~/esp-idf-v5.5.4/export.sh
. ~/esp-matter/export.sh
idf.py set-target esp32s3     # once
idf.py build flash monitor
```

Pins, polarity, PWM frequency and the colour order are under **RGB LED Lamp** in
`idf.py menuconfig`. Delete `sdkconfig` when switching between the Matter and plain
builds. More in [`.claude/docs/build-and-flash.md`](.claude/docs/build-and-flash.md).

Pairing uses the esp-matter test code `34970112332`, printed at boot with its QR payload.
Google Home warns that the device is uncertified, which is expected for a test
certificate.

## Layout

```
main/                 boot, lamp state, serial console, Matter endpoints
components/led_driver gamma-corrected colour model and the PWM outputs
tools/lamp.py         drive the lamp from a terminal over serial
mechanical/           FreeCAD model of the stand
.claude/docs/         hardware, Matter and architecture notes
```
