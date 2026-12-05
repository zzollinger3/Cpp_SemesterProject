"""T7: check the output of a full run.

Run ./build.sh first, then:  python tests/check_run.py
"""
import json
import re
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

REQUIRED_KEYS = {
    "name", "version", "requires_python", "dependencies", "entry_points",
    "total_files", "total_bytes", "native_count", "native_bytes",
}


def normalize(name):
    return re.sub(r"[-_.]+", "-", name).lower()


def read_metadata(wheel_path):
    """Return (first value of each header field, number of Requires-Dist)."""
    with zipfile.ZipFile(wheel_path) as zf:
        name = next(n for n in zf.namelist()
                    if n.endswith(".dist-info/METADATA"))
        text = zf.read(name).decode("utf-8", "replace")

    header = text.replace("\r\n", "\n").split("\n\n", 1)[0]
    fields = {}
    dependencies = 0
    for line in header.split("\n"):
        key, separator, value = line.partition(":")
        if not separator or line[0] in " \t":
            continue
        if key == "Requires-Dist":
            dependencies += 1
        else:
            fields.setdefault(key, value.strip())
    return fields, dependencies


def main():
    problems = []

    wheels = sorted((ROOT / "wheelhouse").glob("*.whl"))
    manifest = json.loads((ROOT / "manifest.json").read_text(encoding="utf-8"))
    results = json.loads((ROOT / "results.json").read_text(encoding="utf-8"))

    if len(wheels) != 100:
        problems.append(f"wheelhouse has {len(wheels)} wheels, expected 100")
    if len(manifest) != 100:
        problems.append(f"manifest.json has {len(manifest)} records, expected 100")
    if len(results) != 100:
        problems.append(f"results.json has {len(results)} records, expected 100")

    distinct = {normalize(m["project"]) for m in manifest}
    if len(distinct) != len(manifest):
        problems.append(f"only {len(distinct)} distinct projects in manifest.json")

    wheel_names = {w.name for w in wheels}
    for m, r in zip(manifest, results):
        label = m["project"]

        if m["wheel"] not in wheel_names:
            problems.append(f"{label}: wheel file is not in wheelhouse")
            continue

        missing = REQUIRED_KEYS - r.keys()
        if missing:
            problems.append(f"{label}: results.json record lacks {sorted(missing)}")
            continue

        fields, dependencies = read_metadata(ROOT / "wheelhouse" / m["wheel"])
        if r["name"].strip() != fields.get("Name", ""):
            problems.append(f"{label}: name {r['name']!r} != METADATA")
        if r["version"].strip() != fields.get("Version", ""):
            problems.append(f"{label}: version {r['version']!r} != METADATA")
        if r["requires_python"].strip() != fields.get("Requires-Python", ""):
            problems.append(f"{label}: requires_python {r['requires_python']!r} != METADATA")
        if len(r["dependencies"]) != dependencies:
            problems.append(
                f"{label}: {len(r['dependencies'])} dependencies, "
                f"METADATA has {dependencies}")

    for problem in problems:
        print("FAIL:", problem)
    if problems:
        print(f"{len(problems)} problem(s) found")
        return 1

    print("All checks passed: 100 wheels, 100 distinct projects, "
          "100 records matching their METADATA")
    return 0


if __name__ == "__main__":
    sys.exit(main())
