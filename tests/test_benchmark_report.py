"""Regression checks for incomplete benchmark reports (standard library only)."""

import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import benchmark_report as report


def names(vector=False, schemas=True):
    result = [f"BM_Encode<C{i}>" for i in range(9)]
    result += [f"BM_Sequence<S{i}, Operation::Encode>" for i in range(18)]
    if vector:
        result += [f"BM_Sequence<WordVector, Operation::{i}>" for i in range(8)]
    if schemas:
        result += [f"BM_Schema<T{i}, Operation::Encode>" for i in range(32)]
    return result


def iterations(cases):
    return [{"run_name": name, "run_type": "iteration", "time_unit": "ns",
             "repetitions": 5, "repetition_index": i, "iterations": 10,
             "cpu_time": 2.0, "real_time": 3.0}
            for name in cases for i in range(5)]


class ReportTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def write(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        return path

    def results(self, entries, name="benchmark.json"):
        return self.write(name, json.dumps({"benchmarks": entries}))

    def registration(self, cases, name="registered.txt"):
        return self.write(name, "\n".join(cases) + "\n")

    def test_registration_counts(self):
        for vector in (False, True):
            cases = names(vector)
            path = self.registration(cases)
            self.assertEqual(report.registered_cases(path, vector, True), set(cases))
            for broken in (cases[1:], cases[:-1] + [cases[0]], cases + ["unknown"]):
                with self.subTest(vector=vector, broken=len(broken)):
                    with self.assertRaises(RuntimeError):
                        report.registered_cases(self.registration(broken), vector, True)
            with self.assertRaises(RuntimeError):
                report.registered_cases(self.registration(cases), not vector, True)

    def test_feature_macro(self):
        for macro, expected in (("", False), ("202300L", False), ("202406L", True)):
            path = self.write("features.txt", f"#define __cpp_lib_inplace_vector {macro}\n")
            self.assertEqual(report.has_vector(path), expected)

    def test_partial_json_and_missing_case(self):
        cases = names()
        self.assertEqual(set(report.read_native(self.results(iterations(cases)), set(cases))), set(cases))
        with self.assertRaises(json.JSONDecodeError):
            report.read_native(self.write("benchmark.json", '{"benchmarks":['), set(cases))
        with self.assertRaises(RuntimeError):
            report.read_native(self.results(iterations(cases[:-1])), set(cases))
        with self.assertRaises(RuntimeError):
            report.read_native(self.results(iterations(cases + ["unknown"])), set(cases))

    def test_repetitions(self):
        cases = names()
        entries = iterations(cases)
        for broken in (entries[:-1], entries[:-1] + [entries[-2]], entries + [entries[0]]):
            with self.assertRaises(RuntimeError):
                report.read_native(self.results(broken), set(cases))
        entries[0]["error_occurred"] = True
        with self.assertRaises(RuntimeError):
            report.read_native(self.results(entries), set(cases))

    def test_baseline_cases_and_missing_pass(self):
        cases = names()
        legacy = names(schemas=False)
        self.registration(cases)
        self.write("features.txt", "")
        self.results(iterations(cases))
        self.write("baseline-features.txt", "")
        self.registration(legacy[:-1] + ["BM_Encode<Other>"], "baseline-registered.txt")
        with self.assertRaises(RuntimeError):
            report.speed(self.root, True)
        self.registration(legacy, "baseline-registered.txt")
        with patch.object(report, "check_commands"):
            with self.assertRaises(FileNotFoundError):
                report.speed(self.root, True)
            for name in ("baseline-first.json", "current-second.json", "baseline-last.json"):
                self.results(iterations(legacy), name)
            with patch("builtins.print"):
                report.speed(self.root, True)
        with self.assertRaises(RuntimeError):
            report.speed(self.root, False)

    def make_arm(self, reference):
        # Generate the expected inventory independently by CPU and case.
        root = self.root / ("size-reference" if reference else "size")
        groups = {"small": ("encode", "decode", "decode_into"),
                  "large": ("encode", "decode", "decode_into")}
        if not reference:
            groups["small"] += ("size",)
            for schema in ("ExternalSmall", "CustomSmall", "MemberMatrix",
                           "BulkMatrix", "ElementMatrix", "CheckedPercent", "SensorPacket"):
                groups[schema] = ("encode", "decode", "decode_into", "size")
        for cpu in ("cortex-m0plus", "cortex-m4", "cortex-m7"):
            for schema, ops in groups.items():
                for op in ops:
                    for suffix in (".o", ".su", ".asm"):
                        self.write(str(root.relative_to(self.root) / cpu / f"{schema}-{op}{suffix}"), "fixture")
        return root

    def test_arm_inventory(self):
        current = self.make_arm(False)
        self.assertEqual(len(report.arm_objects(current, False)), 105)
        for suffix in (".o", ".su", ".asm"):
            path = current / "cortex-m4" / ("small-encode" + suffix)
            path.unlink()
            with self.assertRaises(RuntimeError):
                report.arm_objects(current, False)
            path.write_text("")
            with self.assertRaises(RuntimeError):
                report.arm_objects(current, False)
            path.write_text("fixture")
        extra = current / "cortex-m4" / "unexpected.o"
        extra.write_text("fixture")
        with self.assertRaises(RuntimeError):
            report.arm_objects(current, False)
        extra.unlink()
        with patch.object(report, "object_metrics", return_value=(1, 0, 0, 1)), patch("builtins.print"):
            report.arm(self.root, False)
            with self.assertRaises(RuntimeError):
                report.arm(self.root, True)
            reference = self.make_arm(True)
            self.assertEqual(len(report.arm_objects(reference, True)), 18)
            report.arm(self.root, True)
            with self.assertRaises(RuntimeError):
                report.arm(self.root, False)
            (reference / "cortex-m7" / "large-decode.su").unlink()
            with self.assertRaises(RuntimeError):
                report.arm(self.root, True)


if __name__ == "__main__":
    unittest.main()
