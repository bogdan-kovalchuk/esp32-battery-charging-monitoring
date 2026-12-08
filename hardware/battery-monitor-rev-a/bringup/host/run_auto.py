#!/usr/bin/env python3
"""Host runner for the automatic suites of the battery-monitor rev-a bring-up firmware.

Exit codes: 0 = complete run without a failure, 1 = a check failed or the suite was stopped,
2 = incomplete run (missing or unreadable records, skipped check, port not opened or lost, timeout).
"""

import argparse
import json
import sys
import time
from datetime import datetime
from pathlib import Path

import serial

from suite_check import EXIT_INCOMPLETE, SUITES, evaluate, parse_line


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Run an automatic bring-up suite on battery-monitor rev-a over USB CDC. "
                    "Disconnect the voltmeter from J503 first."
    )
    parser.add_argument("--port", required=True, help="Serial port of the board, for example /dev/ttyACM0 (Linux) or the COM port shown by Windows Device Manager.")
    parser.add_argument("--baud", type=int, default=115200, help="Baud rate (default: 115200).")
    parser.add_argument("--timeout", type=float, default=120.0, help="Overall suite timeout in s (default: 120).")
    parser.add_argument("--banner-timeout", type=float, default=10.0, help="Seconds to wait for BOOT/INFO (default: 10).")
    parser.add_argument("--board", type=int, required=True, help="Board number (1, 2, 3, ...); names the log folder results/board<N>/.")
    parser.add_argument("--suite", choices=sorted(SUITES), default="all_auto", help="Suite to run (default: all_auto).")
    u401 = parser.add_mutually_exclusive_group()
    u401.add_argument("--u401-absent", action="store_true", help="Confirm by inspection that U401 is NOT soldered: all_auto then also drives its signal pins in the bridge matrix.")
    u401.add_argument("--u401-fitted", action="store_true", help="State that U401 IS soldered: all_auto then fails when the module does not answer.")
    args = parser.parse_args()
    if (args.u401_absent or args.u401_fitted) and args.suite != "all_auto":
        parser.error("--u401-absent and --u401-fitted apply to all_auto only")
    return args


def wait_for_banner(ser: serial.Serial, timeout_s: float) -> str | None:
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        line = ser.readline().decode("utf-8", errors="replace").strip()
        if not line:
            continue
        print(f"[RX] {line}")
        rec = parse_line(line)
        if rec is not None and rec["test"] in ("BOOT", "INFO"):
            return line
    return None


def print_summary_table(records: list[dict]) -> None:
    print("\n=== BRING-UP RESULTS (battery-monitor rev-a) ===")
    print(f"{'TEST ID':<14} {'RESULT':<8} DETAILS")
    print("-" * 76)
    for rec in records:
        details = json.dumps(rec["data"], ensure_ascii=False, separators=(",", ":"))
        if len(details) > 84:
            details = details[:81] + "..."
        print(f"{rec['test']:<14} {rec['result']:<8} {details}")
    print("-" * 76)


def main() -> int:
    args = parse_args()
    kit_dir = Path(__file__).resolve().parent.parent
    results_dir = kit_dir / "results" / f"board{args.board}" / datetime.now().strftime("%Y%m%d")
    ts = datetime.now().strftime("%Y%m%d-%H%M%S")
    out_path = results_dir / f"{args.suite.removeprefix('all_')}-{ts}.jsonl"

    lines: list[str] = []
    problems: list[str] = []
    summary_id = SUITES[args.suite]["summary"]

    ser = serial.Serial()
    ser.port = args.port
    ser.baudrate = args.baud
    ser.timeout = 0.5
    ser.write_timeout = 2.0
    ser.dtr = False
    ser.rts = False
    try:
        ser.open()
    except serial.SerialException as exc:
        print(f"PROBLEM: {exc}", file=sys.stderr)
        print("VERDICT: INCOMPLETE")
        return EXIT_INCOMPLETE

    results_dir.mkdir(parents=True, exist_ok=True)
    with out_path.open("w", encoding="utf-8") as fh:
        try:
            time.sleep(0.3)
            if ser.in_waiting:
                ser.read(ser.in_waiting)
            ser.write(b"\ninfo\n")
            banner = wait_for_banner(ser, args.banner_timeout)
            if banner is None:
                problems.append("no INFO record before the suite: the firmware build is not identified")
            else:
                fh.write(banner + "\n")

            if ser.in_waiting:
                ser.read(ser.in_waiting)
            command = args.suite + (" U401_ABSENT" if args.u401_absent else "")
            ser.write(command.encode("ascii") + b"\n")

            deadline = time.monotonic() + args.timeout
            while time.monotonic() < deadline:
                line = ser.readline().decode("utf-8", errors="replace").strip()
                if not line:
                    continue
                print(f"[RX] {line}")
                fh.write(line + "\n")
                fh.flush()
                lines.append(line)
                rec = parse_line(line)
                if rec is not None and rec["test"] == summary_id:
                    break
        except serial.SerialException as exc:
            problems.append(f"port lost: {exc}")
        finally:
            ser.close()

    print_summary_table([rec for rec in map(parse_line, lines) if rec is not None])
    print(f"Log saved to: {out_path}")
    code, found = evaluate(lines, args.suite, args.u401_fitted)
    problems += found
    if problems and code == 0:
        code = EXIT_INCOMPLETE
    for problem in problems:
        print(f"PROBLEM: {problem}", file=sys.stderr)
    print({0: "VERDICT: PASS", 1: "VERDICT: FAIL"}.get(code, "VERDICT: INCOMPLETE"))
    return code


if __name__ == "__main__":
    raise SystemExit(main())
