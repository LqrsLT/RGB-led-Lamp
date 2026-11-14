#!/usr/bin/env python3
"""Drive the lamp from a terminal over the serial console.

Type the same commands the firmware console takes, without the prefix:

    on | off | level <0-100> | rgb <rrggbb> | a|b|c on|off|<0-100> | status

plus a few that run here on the PC:

    breathe [a|b|c] [fade s] [off s]   fade a channel up and down until you press Enter
    test [a|b|c]                       step through every channel, or one, and say what to measure
    help                               this list
    quit                               leave, the lamp keeps its state

The lamp is switched off when this starts. Close `idf.py monitor` first,
only one program can hold the port. Needs pyserial, which the ESP-IDF
Python env already has.
"""

import argparse
import re
import sys
import threading
import time

try:
    import readline  # noqa: F401, arrow keys and history in input()
except ImportError:
    pass

import serial

BAUD = 115200
STEP_PERCENT = 1
# every step makes the firmware print a status and write the attribute store,
# so faster than this and it drops commands
MIN_STEP_SECONDS = 0.05

# console replies worth showing, everything else is boot and Matter logging
REPLY = re.compile(r"^(lamp (on|off),|  [abc] (on|off) |.* takes |level takes|rgb takes)")


class Lamp:
    def __init__(self, port_name, raw):
        self._port = serial.Serial()
        self._port.port = port_name
        self._port.baudrate = BAUD
        self._port.timeout = 0.1
        # keep DTR and RTS released, the devkit's auto-reset circuit would reboot the ESP32
        self._port.dtr = False
        self._port.rts = False
        self._port.open()
        self._raw = raw
        self._lock = threading.Lock()
        self._closing = threading.Event()
        # set while breathing, every step makes the firmware print a status
        self.quiet = threading.Event()
        self.prefix = None

    def detect_prefix(self):
        """The plain build answers `lamp`, the Matter build `matter esp lamp`."""
        for prefix in ("lamp", "matter esp lamp"):
            self._port.reset_input_buffer()
            self._port.write(f"{prefix} status\n".encode())
            deadline = time.monotonic() + 1.5
            seen = b""
            while time.monotonic() < deadline:
                seen += self._port.read(self._port.in_waiting or 1)
                if b", brightness " in seen:
                    self.prefix = prefix
                    return True
        return False

    def send(self, command):
        with self._lock:
            self._port.write(f"{self.prefix} {command}\n".encode())
            self._port.flush()

    def start_reader(self):
        threading.Thread(target=self._read_lines, daemon=True).start()

    def _read_lines(self):
        pending = b""
        while not self._closing.is_set():
            try:
                pending += self._port.read(self._port.in_waiting or 1)
            except serial.SerialException:
                print("\nserial port went away", flush=True)
                return
            *lines, pending = pending.split(b"\n")
            for line in lines:
                text = line.decode(errors="replace").strip("\r")
                if self.quiet.is_set():
                    continue
                if self._raw or REPLY.match(text):
                    print(f"\r{text}", flush=True)

    def close(self):
        self._closing.set()
        time.sleep(0.15)
        self._port.close()


class Breather:
    def __init__(self, lamp):
        self._lamp = lamp
        self._stop = threading.Event()
        self._thread = None

    def start(self, channel, fade, dark):
        self.stop()
        self._stop.clear()
        self._thread = threading.Thread(
            target=self._run, args=(channel, fade, dark), daemon=True
        )
        self._thread.start()

    def stop(self):
        if self._thread is not None:
            self._stop.set()
            self._thread.join()
            self._thread = None

    def _fade(self, channel, start, stop, seconds):
        size = max(STEP_PERCENT, round(abs(stop - start) * MIN_STEP_SECONDS / seconds))
        step = size if stop > start else -size
        levels = list(range(start, stop, step)) + [stop]
        delay = seconds / len(levels)
        for percent in levels:
            self._lamp.send(f"{channel} {percent}")
            if self._stop.wait(delay):
                return False
        return True

    def _run(self, channel, fade, dark):
        others = [other for other in "abc" if other != channel]
        self._lamp.quiet.set()
        # full white at full brightness, so the channel trim alone sets the duty,
        # and the other two switched off so only this one moves
        setup = ["on", "rgb ffffff", "level 100", f"{channel} on"]
        setup += [f"{other} off" for other in others]
        for command in setup:
            self._lamp.send(command)
        while (
            self._fade(channel, 0, 100, fade)
            and self._fade(channel, 100, 0, fade)
            and not self._stop.wait(dark)
        ):
            pass
        # back to how this tool starts: channels switched on, lamp off
        for command in [f"{channel} 100"] + [f"{other} on" for other in others] + ["off"]:
            self._lamp.send(command)
        # let the replies to those drain before showing output again
        time.sleep(0.5)
        self._lamp.quiet.clear()


# Black probe on the ESP32 GND for the first two lines, on the 12 V GND for the rest.
# Half is "x 50", which the firmware maps to about 18% duty, so the averaged readings sit
# well below the midpoint.
TEST_STEPS = [
    (
        "off",
        [
            "GPIO pin           0 V",
            "across the 1 kOhm  0 V, no current in the opto LED",
            "2N7000 gate        about 12 V, the 10 kOhm pulls it up",
            "DIM pad            about 0 V, the MOSFET holds it down",
            "module VIN         about 12 V",
            "star               dark",
        ],
    ),
    (
        "100",
        [
            "GPIO pin           3.3 V",
            "across the 1 kOhm  about 2.1 V, so about 2 mA through the opto LED",
            "2N7000 gate        below 0.5 V, the opto pulls it down",
            "DIM pad            several volts, the module pulls it up itself",
            "module VIN         about 12 V, it should not sag when the star lights",
            "star               full, about 100 mA in series with the 1 Ohm sense as shipped",
        ],
    ),
    (
        "50",
        [
            "GPIO pin           about 0.6 V on a meter, it averages the PWM",
            "2N7000 gate        about 10 V averaged, mostly high",
            "star               clearly dimmer, steady, no visible flicker",
        ],
    ),
]


def run_test(lamp, channels):
    lamp.quiet.set()
    for command in ["on", "rgb ffffff", "level 100"] + [f"{c} off" for c in "abc"]:
        lamp.send(command)
    time.sleep(0.5)
    print("Before the first step, power off and check:")
    print("  ESP32 GND to 12 V GND   open, the meter reads OL. The two sides never join.")
    print("  each module VIN to GND  no short, and the electrolytic stripe on GND")
    try:
        for channel in channels:
            others = ", ".join(c for c in "abc" if c != channel)
            print(f"\nchannel {channel}. Stars on {others} must stay dark the whole time.")
            for state, readings in TEST_STEPS:
                lamp.send(f"{channel} on" if state != "off" else f"{channel} off")
                if state != "off":
                    lamp.send(f"{channel} {state}")
                print(f"\n  {channel} {state}")
                for reading in readings:
                    print(f"    {reading}")
                input("  Enter for the next step ")
            lamp.send(f"{channel} off")
    finally:
        # back to how this tool starts: channels switched on at full, lamp off
        for command in [f"{c} 100" for c in "abc"] + [f"{c} on" for c in "abc"] + ["off"]:
            lamp.send(command)
        time.sleep(0.5)
        lamp.quiet.clear()
    print("\ndone, lamp is off")


def parse_breathe(words):
    channel, fade, dark = "a", 3.0, 3.0
    if len(words) > 1:
        channel = words[1]
    if len(words) > 2:
        fade = float(words[2])
    if len(words) > 3:
        dark = float(words[3])
    if channel not in ("a", "b", "c") or fade <= 0 or dark < 0:
        raise ValueError
    return channel, fade, dark


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--raw", action="store_true", help="show all device output, logs too")
    args = parser.parse_args()

    try:
        lamp = Lamp(args.port, args.raw)
    except serial.SerialException as err:
        sys.exit(f"{err}. Is idf.py monitor still open?")

    if not lamp.detect_prefix():
        lamp.close()
        sys.exit(f"no lamp console answered on {args.port}")

    lamp.send("off")
    lamp.start_reader()
    breather = Breather(lamp)
    print(f"connected on {args.port}, lamp is off. Type help for commands.")

    try:
        while True:
            line = input("lamp> ").strip()
            breather.stop()
            if not line:
                continue
            words = line.split()
            if words[0] in ("quit", "exit"):
                break
            if words[0] == "help":
                print("\n\n".join(__doc__.split("\n\n")[1:5]))
                continue
            if words[0] == "breathe":
                try:
                    channel, fade, dark = parse_breathe(words)
                except ValueError:
                    print("breathe [a|b|c] [fade seconds] [off seconds]")
                    continue
                breather.start(channel, fade, dark)
                print(f"breathing {channel}, press Enter to stop")
                continue
            if words[0] == "test":
                channels = words[1:] or ["a", "b", "c"]
                if not all(c in ("a", "b", "c") for c in channels):
                    print("test [a|b|c]")
                    continue
                run_test(lamp, channels)
                continue
            lamp.send(line)
    except (KeyboardInterrupt, EOFError):
        print()
    finally:
        breather.stop()
        lamp.close()


if __name__ == "__main__":
    main()
