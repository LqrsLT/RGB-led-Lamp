#!/usr/bin/env python3
"""Fade one lamp channel up and down over the serial console, forever.

Bench test for a single wired channel. Drives the firmware's own console
commands, so nothing needs reflashing. Ctrl+C stops it and leaves the
channel dark.

    tools/breathe.py                       # channel a on /dev/ttyACM0
    tools/breathe.py --channel b --port /dev/ttyACM1 --fade 3 --off 3

Needs pyserial, which the ESP-IDF Python env already has. Close
`idf.py monitor` first, only one program can hold the port.
"""

import argparse
import sys
import time

import serial

BAUD = 115200
STEP_PERCENT = 1


def send(port, prefix, command):
    port.write(f"{prefix} {command}\n".encode())
    port.flush()
    # throw away the echo and prompt so the input buffer never fills
    port.reset_input_buffer()


def detect_prefix(port):
    """The plain build answers `lamp`, the Matter build `matter esp lamp`."""
    for prefix in ("lamp", "matter esp lamp"):
        port.reset_input_buffer()
        port.write(f"{prefix} status\n".encode())
        port.flush()
        deadline = time.monotonic() + 1.5
        seen = b""
        while time.monotonic() < deadline:
            seen += port.read(port.in_waiting or 1)
            if b", brightness " in seen:
                return prefix
    return None


def fade(port, prefix, channel, start, stop, seconds):
    step = STEP_PERCENT if stop > start else -STEP_PERCENT
    levels = range(start, stop + step, step)
    delay = seconds / len(levels)
    for percent in levels:
        send(port, prefix, f"{channel} {percent}")
        time.sleep(delay)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--channel", default="a", choices=["a", "b", "c"])
    parser.add_argument("--fade", type=float, default=3.0, help="seconds up, and again down")
    parser.add_argument("--off", type=float, default=3.0, help="seconds dark between fades")
    args = parser.parse_args()

    port = serial.Serial()
    port.port = args.port
    port.baudrate = BAUD
    port.timeout = 0.1
    # keep DTR and RTS released, the devkit's auto-reset circuit would reboot the ESP32
    port.dtr = False
    port.rts = False
    port.open()

    prefix = detect_prefix(port)
    if prefix is None:
        sys.exit(f"no lamp console answered on {args.port}. Is idf.py monitor still open?")
    print(f"console answers to '{prefix}', breathing channel {args.channel}")

    # full white at full brightness, so the channel trim alone sets the duty
    for command in ("on", "rgb ffffff", "level 100", f"{args.channel} on", f"{args.channel} 0"):
        send(port, prefix, command)
        time.sleep(0.05)

    try:
        while True:
            fade(port, prefix, args.channel, 0, 100, args.fade)
            fade(port, prefix, args.channel, 100, 0, args.fade)
            time.sleep(args.off)
    except KeyboardInterrupt:
        send(port, prefix, f"{args.channel} 0")
        print("\nstopped, channel dark")
    finally:
        port.close()


if __name__ == "__main__":
    main()
