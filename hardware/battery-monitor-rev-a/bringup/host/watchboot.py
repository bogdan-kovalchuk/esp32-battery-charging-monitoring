"""Watch a USB-Serial/JTAG port for N seconds and log the reset reason of every boot.

Each time the port appears, `info` is read without a reset. Exit codes: 0 = every appearance of
the port gave a reset reason, 1 = a boot could not be read or no boot was seen.
"""
import argparse
import os
import re
import time

import serial
import serial.tools.list_ports as lp

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument("port")
parser.add_argument("seconds", type=float)
args = parser.parse_args()

port, secs = args.port, args.seconds
unread = 0
t0 = time.time()
present = None
n = 0

while time.time() - t0 < secs:
    # Windows port names are not case-sensitive
    now = any(os.path.normcase(p.device) == os.path.normcase(port) for p in lp.comports())
    if now != present:
        print(f"{time.time() - t0:6.1f}s port {'UP' if now else 'DOWN'}", flush=True)
        if now:
            time.sleep(2.2)
            try:
                s = serial.Serial()
                s.port = port
                s.baudrate = 115200
                s.timeout = 0.2
                s.write_timeout = 2.0
                s.dtr = False
                s.rts = False
                s.open()
                time.sleep(0.3)
                if s.in_waiting:
                    s.read(s.in_waiting)
                s.write(b"info\n")
                out = b""
                t = time.time()
                while time.time() - t < 1.5:
                    k = s.in_waiting
                    chunk = s.read(k if k > 0 else 1)
                    if chunk:
                        out += chunk
                s.close()
                txt = out.decode("utf-8", "replace")
                rr = re.search(r'"reset_reason":"(\w+)"', txt)
                wk = re.search(r'"wakeup_cause":"(\w+)"', txt)
                up = re.search(r'"uptime_ms":(\d+)', txt)
                n += 1
                unread += rr is None
                print(
                    f"   boot {n}: reset_reason={rr.group(1) if rr else '?'} "
                    f"wakeup={wk.group(1) if wk else '?'} uptime_ms={up.group(1) if up else '?'}",
                    flush=True,
                )
            except Exception as e:
                unread += 1
                print("   open failed:", e, flush=True)
        present = now
    time.sleep(0.3)

print("boots seen:", n)
raise SystemExit(0 if n > 0 and unread == 0 else 1)
