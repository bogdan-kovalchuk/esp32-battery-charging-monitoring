"""Send one command without a reset and print everything received for a fixed time.

Opens the port with DTR/RTS low (no USB-Serial/JTAG reset). This is a terminal capture: only the
suites all_auto and all_ext get a verdict here, and run_auto.py also saves their log.

Exit codes: 0 = captured, no FAIL record; 1 = a FAIL record; 2 = port not opened, nothing
received, or an incomplete suite; 3 = port I/O blocked; 4 = port lost (expected after sleep and sw_reset).
"""
import argparse
import os
import sys
import threading
import time

import serial

from suite_check import SUITES, evaluate, parse_line


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("port")
    parser.add_argument("seconds", type=float)
    parser.add_argument("command", help='firmware command in quotes, for example "load 60"')
    args = parser.parse_args()
    chunks: list[bytes] = []

    def text() -> str:
        return b"".join(chunks).decode("utf-8", "replace").strip()

    def watchdog() -> None:
        print(text(), flush=True)
        print(f"[hold.py: no return after {args.seconds + 15:.0f} s, port read/write blocked]", flush=True)
        os._exit(3)

    timer = threading.Timer(args.seconds + 15, watchdog)
    timer.daemon = True
    timer.start()

    s = serial.Serial()
    s.port = args.port
    s.baudrate = 115200
    s.timeout = 0.2
    s.write_timeout = 2.0
    s.dtr = False
    s.rts = False
    try:
        s.open()
    except serial.SerialException as exc:
        timer.cancel()
        print(f"[port not opened: {exc}]", file=sys.stderr)
        return 2

    time.sleep(0.4)
    if s.in_waiting:
        s.read(s.in_waiting)

    lost = None
    try:
        s.write((args.command + "\n").encode("utf-8"))
        t = time.monotonic()
        while time.monotonic() - t < args.seconds:
            n = s.in_waiting
            data = s.read(n if n > 0 else 1)
            if data:
                chunks.append(data)
    except serial.SerialException as exc:  # deep sleep or a reset drops the USB port
        lost = exc
    try:
        s.close()
    except Exception:
        pass
    timer.cancel()

    print(text(), flush=True)
    lines = text().splitlines()
    suite = (args.command.split() or [""])[0]
    if suite in SUITES:
        code, problems = evaluate(lines, suite)
        for problem in problems:
            print(f"PROBLEM: {problem}", file=sys.stderr)
        if lost is not None:
            print(f"PROBLEM: port lost: {lost}", file=sys.stderr)
        return code
    if any(rec["result"] == "FAIL" for rec in map(parse_line, lines) if rec is not None):
        return 1
    if lost is not None:
        print(f"[port lost: {lost}]", file=sys.stderr)
        return 4
    if not lines:
        print("[nothing received]", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
