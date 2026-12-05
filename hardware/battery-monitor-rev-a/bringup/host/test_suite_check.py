"""Tests with synthetic serial output: python -m unittest discover -s host"""

import json
import unittest

from suite_check import EXIT_FAIL, EXIT_INCOMPLETE, EXIT_PASS, SUITES, evaluate


def record(test_id: str, result: str = "PASS", **data) -> str:
    return json.dumps({"test": test_id, "result": result, "data": data})


# Lines as the firmware prints them: IDs, fields and results follow the emitJson calls in fw/src, the
# values are invented. Written by hand and independent of the tables in suite_check.py.
ALL_AUTO_LINES = """\
{"test":"INFO","result":"INFO","data":{"board":"battery-monitor-rev-a","mac":"hidden","reset_reason":"UNKNOWN","uptime_ms":4100}}
{"test":"RST-01","result":"INFO","data":{"reset_reason":"UNKNOWN","wakeup_cause":"UNDEFINED","note":"UNKNOWN = USB-JTAG reset"}}
{"test":"RST-04","result":"PASS","data":{"gpio0":1,"gpio0_with_pd":1,"gpio3":0,"gpio45":0,"gpio46":0}}
{"test":"MCU-02","result":"PASS","data":{"core0":0,"core1":1,"match":true,"cpu_mhz":240}}
{"test":"MCU-03","result":"PASS","data":{"temp_c":30.00}}
{"test":"MCU-04","result":"PASS","data":{"stage":"wdt","feed_ok":true}}
{"test":"MCU-04","result":"PASS","data":{"stage":"bod","enabled":true,"reg":"0x40000000"}}
{"test":"MEM-01","result":"PASS","data":{"flash_bytes":16777216,"nvs_rw_ok":true}}
{"test":"MEM-02","result":"INFO","data":{"psram_init":false,"note":"F1: PSRAM intentionally not initialised"}}
{"test":"MCU-05","result":"PASS","data":{"rng_samples":32,"rng_zeros":0,"rng_dups":0,"free_heap":200000,"max_alloc_heap":100000,"tls_ready":true}}
{"test":"LED-BOTH","result":"INFO","data":{"target":"both","action":"blink","cycles":2,"note":"confirm D501 / D502"}}
{"test":"BTN-01","result":"PASS","data":{"pin":5,"state":0,"expected_idle":0}}
{"test":"GPIO-01","result":"PASS","data":{"checked":8,"failures":0,"details":[]}}
{"test":"GPIO-02","result":"PASS","data":{"aggressors":22,"victims":27,"lora_present":false,"u401":"unconfirmed","bridges":0,"pairs":[]}}
{"test":"GPIO-03","result":"PASS","data":{"nc_pins_checked":17,"nc_pull_failures":0,"matrix_bridges":0}}
{"test":"GPIO-OD","result":"PASS","data":{"pin":8,"cycles":500,"still_low_1us":0,"2us":0,"4us":0,"8us":0,"not_low_when_driven":0}}
{"test":"GPIO-OD","result":"PASS","data":{"pin":9,"cycles":500,"still_low_1us":0,"2us":0,"4us":0,"8us":0,"not_low_when_driven":0}}
{"test":"I2C-01","result":"PASS","data":{"stage":"idle","sda":1,"scl":1,"expected":"1,1"}}
{"test":"I2C-01","result":"PASS","data":{"stage":"recover","freq_hz":400000}}
{"test":"I2C-01","result":"PASS","data":{"stage":"scan","freq_hz":400000,"count":1,"ads1115_0x48":true,"addrs":["0x48"],"bus_blocked":false,"aborted":false}}
{"test":"ADC-01","result":"PASS","data":{"samples":10,"errors":0,"mean_raw":8348.00,"v_bat":12.0000}}
{"test":"ADC-02","result":"PASS","data":{"load":false,"load_ok":true,"aborted":false,"samples":100,"errors":0,"rms_lsb":0.500,"limit_rms_lsb":1.0}}
{"test":"ADC-06","result":"PASS","data":{"thresh_ok":true,"lo_th":"0x8000","hi_th":"0x7fff","nominal_bin":"12V","gauge_lockout":false}}
{"test":"LORA-01","result":"INFO","data":{"present":false,"reg_version":"0x00","expected":"0x12","note":"U401 not fitted (or SPI/power open)"}}
{"test":"RF-01","result":"PASS","data":{"ap_count":1,"best_rssi_dbm":-60,"elapsed_ms":2100,"top_aps":[]}}
{"test":"RF-02","result":"PASS","data":{"mode":"scan","seconds":3,"started":true,"completed":true,"devices":0,"best_rssi_dbm":-127}}
{"test":"SUMMARY","result":"PASS","data":{"pass":20,"fail":0,"info":3,"aborted":false}}
"""
ALL_EXT_LINES = """\
{"test":"ADC-06","result":"PASS","data":{"thresh_ok":true,"nominal_bin":"12V","gauge_lockout":false}}
{"test":"ADC-05","result":"PASS","data":{"v_idle":12.0000,"v_wifi":12.0010,"delta_mv":1.00,"ap_and_scan_active":true,"aborted":false}}
{"test":"GAUGE-05","result":"PASS","data":{"v_before":12.0000,"v_on":12.0000,"v_after":12.0000}}
{"test":"RF-04","result":"PASS","data":{"ap_ok":true,"ap_ip":"192.168.4.1","adc_ok":true,"v_bat":12.0000}}
{"test":"MCU-05","result":"PASS","data":{"rng_samples":32,"rng_zeros":0,"rng_dups":0,"tls_ready":true}}
{"test":"I2C-02","result":"PASS","data":{"seconds":15,"aborted":false,"reads":900,"reads_in_scan":700,"errors":0}}
{"test":"THM-01","result":"PASS","data":{"seconds":20,"max_delta_c":20,"workers_ok":true,"aborted":false,"adc_errs":0}}
{"test":"EXT_SUMMARY","result":"PASS","data":{"pass":7,"fail":0,"skip":0,"aborted":false}}
"""


def complete_run(suite: str) -> list[str]:
    return {"all_auto": ALL_AUTO_LINES, "all_ext": ALL_EXT_LINES}[suite].splitlines()


def index_of(lines: list[str], text: str) -> int:
    found = [i for i, line in enumerate(lines) if text in line]
    assert len(found) == 1, text
    return found[0]


class EvaluateTest(unittest.TestCase):
    def code(self, lines, suite="all_auto"):
        return evaluate(lines, suite)[0]

    def test_complete_runs_pass(self):
        for suite in SUITES:
            self.assertEqual(evaluate(complete_run(suite), suite), (EXIT_PASS, []))

    def test_fitted_lora_module_adds_three_checks(self):
        lines = complete_run("all_auto")
        lines = [record("LORA-01") if '"LORA-01"' in line else line for line in lines]
        self.assertEqual(self.code(lines), EXIT_INCOMPLETE)
        lines[-1] = record("SUMMARY", **{"pass": 23, "fail": 0, "info": 2})
        self.assertEqual(self.code(lines), EXIT_INCOMPLETE)  # LORA-02 and LORA-03 are missing
        lines.insert(-1, record("LORA-02"))
        self.assertEqual(self.code(lines), EXIT_INCOMPLETE)
        lines.insert(-1, record("LORA-03"))
        self.assertEqual(self.code(lines), EXIT_PASS)
        self.assertEqual(evaluate(lines, "all_auto", u401_fitted=True), (EXIT_PASS, []))

    def test_silent_module_fails_only_when_stated_as_fitted(self):
        lines = complete_run("all_auto")
        self.assertEqual(self.code(lines), EXIT_PASS)
        code, problems = evaluate(lines, "all_auto", u401_fitted=True)
        self.assertEqual(code, EXIT_FAIL)
        self.assertEqual(len(problems), 1)
        self.assertIn("LORA-01", problems[0])

    def test_bare_summary_is_incomplete(self):
        self.assertEqual(self.code(['{"test":"SUMMARY","result":"PASS","data":{}}']), EXIT_INCOMPLETE)

    def test_every_missing_record_is_reported(self):
        for suite in SUITES:
            for i, line in enumerate(complete_run(suite)[:-1]):
                lines = complete_run(suite)
                del lines[i]
                code, problems = evaluate(lines, suite)
                self.assertEqual(code, EXIT_INCOMPLETE, line)
                self.assertEqual(len(problems), 1, problems)
                self.assertIn(json.loads(line)["test"], problems[0])

    def test_second_record_does_not_replace_a_missing_one(self):
        for there, missing, name in (
            ('"stage":"scan"', '"stage":"recover"', 'I2C-01 stage="recover"'),
            ('"pin":8', '"pin":9', "GPIO-OD pin=9"),
            ('"stage":"wdt"', '"stage":"bod"', 'MCU-04 stage="bod"'),
        ):
            lines = complete_run("all_auto")
            lines[index_of(lines, missing)] = lines[index_of(lines, there)]
            code, problems = evaluate(lines, "all_auto")
            self.assertEqual(code, EXIT_INCOMPLETE)
            self.assertIn(f"{name}: 0 of 1 records", problems)

    def test_record_printed_twice_is_incomplete(self):
        for suite in SUITES:
            for i, line in enumerate(complete_run(suite)[:-1]):
                lines = complete_run(suite)
                lines.insert(i, line)
                late_info = json.loads(line)["test"] == "INFO"  # answer to the runner's own request
                self.assertEqual(self.code(lines, suite), EXIT_PASS if late_info else EXIT_INCOMPLETE, line)

    def test_info_does_not_replace_a_pass(self):
        may_be_info = {"INFO", "RST-01", "MEM-02", "LED-BOTH", "LORA-01"}
        for suite in SUITES:
            for i, line in enumerate(complete_run(suite)[:-1]):
                test_id = json.loads(line)["test"]
                lines = complete_run(suite)
                lines[i] = line.replace('"result":"PASS"', '"result":"INFO"')
                self.assertEqual(self.code(lines, suite), EXIT_PASS if test_id in may_be_info else EXIT_INCOMPLETE, line)

    def test_record_of_another_command_is_incomplete(self):
        lines = complete_run("all_auto")
        lines[index_of(lines, '"ADC-02"')] = lines[index_of(lines, '"ADC-02"')].replace('"load":false', '"load":true')
        self.assertEqual(evaluate(lines, "all_auto"),
                         (EXIT_INCOMPLETE, ["ADC-02 load=false: 0 of 1 records", "unexpected record: ADC-02"]))

    def test_truncated_record_is_incomplete(self):
        lines = complete_run("all_auto")
        lines.insert(3, '{"test":"ADC-02","resu')
        self.assertEqual(self.code(lines), EXIT_INCOMPLETE)

    def test_missing_summary_and_restart_are_incomplete(self):
        self.assertEqual(self.code(complete_run("all_ext")[:-1], "all_ext"), EXIT_INCOMPLETE)
        self.assertEqual(self.code([record("BOOT", "INFO")] + complete_run("all_auto")), EXIT_INCOMPLETE)

    def test_failed_record_fails_the_run(self):
        lines = complete_run("all_auto")
        lines[4] = lines[4].replace("PASS", "FAIL")
        lines[-1] = record("SUMMARY", "FAIL", **{"pass": 19, "fail": 1, "info": 3})
        self.assertEqual(self.code(lines), EXIT_FAIL)

    def test_failed_record_decides_against_a_passing_summary(self):
        lines = complete_run("all_auto")
        lines[4] = lines[4].replace("PASS", "FAIL")
        code, problems = evaluate(lines, "all_auto")
        self.assertEqual(code, EXIT_FAIL)
        self.assertIn("summary verdict does not match the records", problems)

    def test_summary_that_contradicts_its_counts_is_not_a_pass(self):
        lines = complete_run("all_ext")
        lines[-1] = record("EXT_SUMMARY", "PASS", **{"pass": 6, "fail": 1, "skip": 0})
        self.assertEqual(self.code(lines, "all_ext"), EXIT_FAIL)
        lines[-1] = record("EXT_SUMMARY", "INFO", **{"pass": 7, "fail": 0, "skip": 0})
        self.assertEqual(self.code(lines, "all_ext"), EXIT_INCOMPLETE)

    def test_stopped_suite_is_not_a_pass(self):
        lines = complete_run("all_ext")[:3]
        lines.append(record("STOP", "INFO", ok=True))
        lines.append(record("EXT_SUMMARY", "FAIL", **{"pass": 3, "fail": 0, "skip": 0, "aborted": True}))
        self.assertEqual(evaluate(lines, "all_ext"), (EXIT_FAIL, ["the suite was stopped"]))
        lines[-1] = record("EXT_SUMMARY", "PASS", **{"pass": 3, "fail": 0, "skip": 0, "aborted": True})
        code, problems = evaluate(lines, "all_ext")
        self.assertEqual(code, EXIT_INCOMPLETE)
        self.assertIn("summary verdict does not match the records", problems)

    def test_check_stopped_halfway_is_named(self):
        lines = complete_run("all_ext")[:1]
        lines.append(record("ADC-05", "FAIL", aborted=True))
        lines.append(record("EXT_SUMMARY", "FAIL", **{"pass": 1, "fail": 1, "skip": 0, "aborted": True}))
        self.assertEqual(evaluate(lines, "all_ext"), (EXIT_FAIL, ["failed: ADC-05", "the suite was stopped"]))

    def test_failure_counted_without_a_failed_record_is_reported(self):
        lines = complete_run("all_ext")
        lines[-1] = record("EXT_SUMMARY", "FAIL", **{"pass": 6, "fail": 1, "skip": 0, "aborted": False})
        code, problems = evaluate(lines, "all_ext")
        self.assertEqual(code, EXIT_FAIL)
        self.assertIn("summary verdict does not match the records", problems)

    def test_skipped_check_is_not_a_pass(self):
        lines = complete_run("all_ext")
        lines[-1] = record("EXT_SUMMARY", "INFO", **{"pass": 6, "fail": 0, "skip": 1})
        self.assertEqual(self.code(lines, "all_ext"), EXIT_INCOMPLETE)


if __name__ == "__main__":
    unittest.main()
