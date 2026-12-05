import contextlib
import io
import json
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

import pypi_collector          # also puts build/python on sys.path
import package_scanner
from batch_reporter import (
    print_inventory_sample,
    print_summary,
    result_to_record,
)

REQUIRED_KEYS = {
    "name", "version", "requires_python", "dependencies", "entry_points",
    "total_files", "total_bytes", "native_count", "native_bytes",
}

ALPHA = {
    "alpha/__init__.py": "x" * 10,
    "alpha/_speed.so": "x" * 100,
    "alpha-1.0.dist-info/METADATA": (
        "Metadata-Version: 2.1\n"
        "Name: alpha\n"
        "Version: 1.0\n"
        "Requires-Python: >=3.9\n"
        "Requires-Dist: requests>=2\n"
        'Requires-Dist: colorama; platform_system == "Windows"\n'
    ),
    "alpha-1.0.dist-info/entry_points.txt": (
        "[console_scripts]\n"
        "alpha-tool = alpha.cli:main\n"
    ),
}

BETA = {
    "beta/__init__.py": "x" * 5,
    "beta/data.json": "{}",
    "beta-2.0.dist-info/METADATA": (
        "Metadata-Version: 2.1\n"
        "Name: beta\n"
        "Version: 2.0\n"
        "Requires-Dist: numpy\n"
    ),
}

GAMMA = {
    "gamma/__init__.py": "x",
    "gamma-3.0.dist-info/METADATA": (
        "Metadata-Version: 2.1\n"
        "Name: gamma\n"
        "Version: 3.0\n"
    ),
}


def make_wheel(directory, name, files):
    path = directory / f"{name}-py3-none-any.whl"
    with zipfile.ZipFile(path, "w") as zf:
        for relative, content in files.items():
            zf.writestr(relative, content)
    return path


class TempDirTestCase(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)


class TestBatchReport(TempDirTestCase):
    # T6: three local wheels, no network
    def setUp(self):
        super().setUp()
        self.results = [
            pypi_collector.scan_package(make_wheel(self.dir, "alpha", ALPHA)),
            pypi_collector.scan_package(make_wheel(self.dir, "beta", BETA)),
            pypi_collector.scan_package(make_wheel(self.dir, "gamma", GAMMA)),
        ]
        self.records = [result_to_record(r) for r in self.results]

    def test_T6_record_values(self):
        alpha, beta, gamma = self.records

        self.assertEqual(alpha["name"], "alpha")
        self.assertEqual(alpha["version"], "1.0")
        self.assertEqual(alpha["requires_python"], ">=3.9")
        self.assertEqual(alpha["dependencies"], [
            "requests>=2",
            'colorama; platform_system == "Windows"',
        ])
        self.assertEqual(alpha["entry_points"], [
            {"group": "console_scripts", "name": "alpha-tool",
             "target": "alpha.cli:main"},
        ])
        self.assertEqual(alpha["total_files"], 4)
        self.assertEqual(alpha["native_count"], 1)
        self.assertEqual(alpha["native_bytes"], 100)

        self.assertEqual(beta["requires_python"], "")
        self.assertEqual(beta["dependencies"], ["numpy"])
        self.assertEqual(beta["entry_points"], [])
        self.assertEqual(beta["total_files"], 3)
        self.assertEqual(beta["native_count"], 0)

        self.assertEqual(gamma["dependencies"], [])
        self.assertEqual(gamma["total_files"], 2)

    def test_T6_records_match_scan_results(self):
        for result, record in zip(self.results, self.records):
            self.assertEqual(record["total_bytes"], result.total_bytes)
            self.assertEqual(record["total_files"], len(result.files))
            self.assertEqual(record["native_count"], result.native_count)
            self.assertEqual(record["native_bytes"], result.native_bytes)
            self.assertEqual(
                record["total_bytes"], sum(f.size for f in result.files))

    def test_T6_results_json_is_valid(self):
        path = self.dir / "results.json"
        with open(path, "w") as f:
            json.dump(self.records, f, indent=2)

        with open(path) as f:
            loaded = json.load(f)

        self.assertEqual(len(loaded), 3)
        for record in loaded:
            self.assertTrue(REQUIRED_KEYS <= record.keys())

    def test_T6_batch_summary_and_printed_report(self):
        summary = package_scanner.BatchAnalyzer().summarize_batch(self.results)

        self.assertEqual(summary.packages, 3)
        self.assertEqual(summary.declared_dependencies, 3)
        self.assertEqual(summary.packages_with_entry_points, 1)
        self.assertEqual(summary.packages_with_native_files, 1)
        self.assertEqual(summary.native_files, 1)
        self.assertEqual(summary.native_bytes, 100)
        self.assertEqual(summary.python_files, 3)
        self.assertEqual(summary.metadata_files, 4)
        self.assertEqual(summary.other_files, 1)

        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            print_summary(summary)
        text = out.getvalue()

        self.assertIn(f"Packages analyzed: {summary.packages}", text)
        self.assertIn(f"Declared dependencies: {summary.declared_dependencies}", text)
        self.assertIn(f"Packages with entry points: {summary.packages_with_entry_points}", text)
        self.assertIn(f"Packages with native files: {summary.packages_with_native_files}", text)
        self.assertIn(f"Python files: {summary.python_files}", text)
        self.assertIn(f"Native files: {summary.native_files}", text)
        self.assertIn(f"Metadata files: {summary.metadata_files}", text)
        self.assertIn(f"Data/Other files: {summary.other_files}", text)
        self.assertIn(f"Native bytes: {summary.native_bytes}", text)

    def test_T6_inventory_sample_shows_path_category_size(self):
        first = self.results[0]
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            print_inventory_sample("alpha", first)
        text = out.getvalue()

        self.assertIn("Path", text)
        self.assertIn("Category", text)
        self.assertIn("Size", text)
        sample = first.files[0]
        self.assertIn(sample.path, text)
        self.assertIn(sample.type.name, text)
        self.assertIn(str(sample.size), text)


class TestBadWheel(TempDirTestCase):
    # T10c: an invalid wheel is rejected and does not break later scans
    def test_T10c_invalid_wheel_raises_and_scanner_recovers(self):
        good_before = make_wheel(self.dir, "alpha", ALPHA)
        bad = self.dir / "bad-1.0-py3-none-any.whl"
        bad.write_bytes(b"this is not a zip file")
        good_after = make_wheel(self.dir, "gamma", GAMMA)

        first = pypi_collector.scan_package(good_before)
        self.assertEqual(first.metadata.name, "alpha")

        with self.assertRaises(zipfile.BadZipFile):
            pypi_collector.scan_package(bad)

        second = pypi_collector.scan_package(good_after)
        self.assertEqual(second.metadata.name, "gamma")
        self.assertEqual(second.native_count, 0)


class TestNormalizeName(unittest.TestCase):
    # T12: the duplicate-project check
    def test_T12_case_and_separators_are_ignored(self):
        normalize = pypi_collector.normalize_name
        self.assertEqual(normalize("Typing_Extensions"), "typing-extensions")
        self.assertEqual(normalize("backports.zoneinfo"), "backports-zoneinfo")
        self.assertEqual(normalize("A.B__c--D"), "a-b-c-d")
        self.assertEqual(normalize("PyYAML"), normalize("pyyaml"))


if __name__ == "__main__":
    unittest.main()
