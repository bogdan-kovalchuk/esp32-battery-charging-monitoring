"""Send one or more commands without resetting ESP32-S3 (DTR/RTS kept low).

Prints 1.8 s of output per command; use hold.py for a command that answers later, such as
wifi_scan, ble_scan or load. Exit codes: 0 = every command was answered, 1 = a FAIL record was
received, 2 = the port was not opened or a command got no answer.
"""
import argparse
import sys
import time

import serial

from suite_check import parse_line

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument("port")
parser.add_argument("commands", nargs="+", metavar="command", help='firmware command in quotes, for example "led both on"')
args = parser.parse_args()

port = args.port
cmds = args.commands
failed = False
silent = False

s = serial.Serial()
s.port = port
s.baudrate = 115200
s.timeout = 0.2
s.write_timeout = 2.0
s.dtr = False
s.rts = False
try:
    s.open()
except serial.SerialException as exc:
    print(f"[port not opened: {exc}]", file=sys.stderr)
    raise SystemExit(2)

time.sleep(0.4)
if s.in_waiting:
    s.read(s.in_waiting)

for c in cmds:
    out = b""
    try:
        s.write((c + "\n").encode("utf-8"))
    except serial.SerialException:
        pass  # the port dropped after an earlier sw_reset or sleep: reported as no answer
    t = time.time()
    while time.time() - t < 1.8:
        try:
            n = s.in_waiting
            chunk = s.read(n if n > 0 else 1)
        except serial.SerialException:
            break  # expected on sw_reset / sleep when USB CDC drops
        if chunk:
            out += chunk
    print("== " + c)
    text = out.decode("utf-8", "replace").strip()
    print(text, flush=True)
    silent = silent or not text
    failed = failed or any(r["result"] == "FAIL" for r in map(parse_line, text.splitlines()) if r is not None)

s.close()
if silent:
    print("[a command got no answer]", file=sys.stderr)
raise SystemExit(1 if failed else (2 if silent else 0))
