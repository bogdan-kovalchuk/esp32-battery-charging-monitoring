"""Verdict over the captured output of an automatic suite (no serial port needed)."""

import json

EXIT_PASS = 0
EXIT_FAIL = 1
EXIT_INCOMPLETE = 2

PASS = ("PASS",)
INFO = ("INFO",)
EITHER = ("PASS", "INFO")

# Records of a complete run without a failure, as printed by runAllAuto() and runAllExt() of
# fw/src/cli.cpp: test ID, the data field that tells its records apart (or None), permitted results.
ALL_AUTO = [
    ("INFO", None, INFO),
    ("RST-01", None, EITHER),  # INFO after a reset by the USB port
    ("RST-04", None, PASS),
    ("MCU-02", None, PASS),
    ("MCU-03", None, PASS),
    ("MCU-04", ("stage", "wdt"), PASS),
    ("MCU-04", ("stage", "bod"), PASS),
    ("MEM-01", None, PASS),
    ("MEM-02", None, INFO),
    ("MCU-05", None, PASS),
    ("LED-BOTH", None, INFO),  # the operator judges it
    ("BTN-01", None, PASS),
    ("GPIO-01", None, PASS),
    ("GPIO-02", None, PASS),
    ("GPIO-03", None, PASS),
    ("GPIO-OD", ("pin", 8), PASS),
    ("GPIO-OD", ("pin", 9), PASS),
    ("I2C-01", ("stage", "idle"), PASS),
    ("I2C-01", ("stage", "recover"), PASS),
    ("I2C-01", ("stage", "scan"), PASS),
    ("ADC-01", None, PASS),
    ("ADC-02", ("load", False), PASS),
    ("ADC-06", None, PASS),
    ("LORA-01", None, EITHER),  # INFO when no module answers
    ("RF-01", None, PASS),
    ("RF-02", None, PASS),
]
WITH_LORA = [("LORA-02", None, PASS), ("LORA-03", None, PASS)]  # only after LORA-01 PASS
ALL_EXT = [(test_id, None, PASS) for test_id in
           ("ADC-06", "ADC-05", "GAUGE-05", "RF-04", "MCU-05", "I2C-02", "THM-01")]

# "checks" is pass + fail + skip of the summary; an answering U401 adds 3 to all_auto.
SUITES = {
    "all_auto": {"summary": "SUMMARY", "checks": 20, "records": ALL_AUTO},
    "all_ext": {"summary": "EXT_SUMMARY", "checks": 7, "records": ALL_EXT},
}


def parse_line(line: str) -> dict | None:
    """Return a firmware record, or None when the line is not a complete one."""
    try:
        rec = json.loads(line)
    except json.JSONDecodeError:
        return None
    if not isinstance(rec, dict) or not isinstance(rec.get("test"), str):
        return None
    if rec.get("result") not in ("PASS", "FAIL", "INFO") or not isinstance(rec.get("data"), dict):
        return None
    return rec


def _count(data: dict, key: str) -> int | None:
    value = data.get(key)
    return value if type(value) is int and value >= 0 else None


def _name(test_id: str, key: tuple | None) -> str:
    return test_id if key is None else f"{test_id} {key[0]}={json.dumps(key[1])}"


def _matches(rec: dict, test_id: str, key: tuple | None) -> bool:
    if rec["test"] != test_id:
        return False
    # type() as well, because False == 0 and True == 1
    return key is None or (key[0] in rec["data"] and rec["data"][key[0]] == key[1]
                           and type(rec["data"][key[0]]) is type(key[1]))


def _check_records(records: list[dict], expected: list[tuple]) -> list[str]:
    """Every expected record exactly once, with a permitted result, and no other record."""
    problems = []
    known = [False] * len(records)
    for test_id, key, permitted in expected:
        found = [i for i, rec in enumerate(records) if _matches(rec, test_id, key)]
        for i in found:
            known[i] = True
            result = records[i]["result"]
            if result != "FAIL" and result not in permitted:  # FAIL is reported by the caller
                problems.append(f"{_name(test_id, key)}: {result}, expected {' or '.join(permitted)}")
        # The answer to an earlier `info` may still arrive after the suite command
        if not found or (len(found) > 1 and test_id != "INFO"):
            problems.append(f"{_name(test_id, key)}: {len(found)} of 1 records")
    problems += [f"unexpected record: {rec['test']}" for rec, ok in zip(records, known)
                 if not ok and rec["test"] not in ("BOOT", "INFO")]
    return problems


def evaluate(lines: list[str], suite: str, u401_fitted: bool = False) -> tuple[int, list[str]]:
    """Return (exit code, problems) for the lines received after the suite command.

    With `u401_fitted` the operator states that the LoRa module is soldered, so a module that does
    not answer is a failure of all_auto and not only information.
    """
    spec = SUITES[suite]
    problems: list[str] = []
    records: list[dict] = []
    summary = None
    for line in (raw.strip() for raw in lines):
        if not line:
            continue
        rec = parse_line(line)
        if rec is None:
            if "{" in line or '"' in line:  # plain text such as a core log line is not a record
                problems.append(f"unreadable record: {line[:80]}")
        elif rec["test"] == spec["summary"]:
            summary = rec
            break
        else:
            records.append(rec)

    if any(rec["test"] == "BOOT" for rec in records):
        problems.append("the board restarted during the suite")
    aborted = summary is not None and summary["data"].get("aborted") is True
    lora_records = [rec for rec in records if rec["test"] == "LORA-01"]
    lora_answers = any(rec["result"] == "PASS" for rec in lora_records)
    if aborted:  # the remaining checks were not started, so missing records say nothing more
        problems.append("the suite was stopped")
    else:
        problems += _check_records(records, spec["records"] + (WITH_LORA if lora_answers else []))

    failed = [rec["test"] for rec in records if rec["result"] == "FAIL"]
    record_failed = bool(failed)
    if u401_fitted and lora_records and not lora_answers:
        failed.append("LORA-01 (U401 is fitted but does not answer)")
    summary_failed = False
    if summary is None:
        problems.append(f"no {spec['summary']} record")
    else:
        data = summary["data"]
        passes, fails = _count(data, "pass"), _count(data, "fail")
        skips = _count(data, "skip") if "skip" in data else 0
        if passes is None or fails is None or skips is None:
            problems.append("summary without valid counts")
        else:
            summary_failed = fails > 0
            checks = spec["checks"]
            if lora_answers:
                checks += 3
            if not aborted and passes + fails + skips != checks:
                problems.append(f"summary counts {passes + fails + skips} checks, expected {checks}")
            if skips:
                problems.append(f"{skips} check(s) skipped")
            if (summary["result"] == "FAIL") != (fails > 0 or aborted) or record_failed != (fails > 0):
                problems.append("summary verdict does not match the records")
            if summary["result"] == "INFO" and not skips:
                problems.append("summary verdict is not PASS")
        summary_failed = summary_failed or summary["result"] == "FAIL"

    if failed or summary_failed:
        if failed or not aborted:
            problems.insert(0, "failed: " + (", ".join(failed) or "see the summary record"))
        return EXIT_FAIL, problems
    return (EXIT_INCOMPLETE, problems) if problems else (EXIT_PASS, problems)
