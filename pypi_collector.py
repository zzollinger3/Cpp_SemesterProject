from urllib.request import Request, urlopen
from urllib.error import URLError
import http.client
import json
import os
import re
import sys
import urllib
import tempfile, zipfile
from pathlib import Path

# Add the CMake output directory to Python's module search path
project_dir = Path(__file__).resolve().parent
module_dir = project_dir / "build" / "python"
sys.path.insert(0, str(module_dir))
import package_scanner
from batch_reporter import print_summary, print_inventory_sample, result_to_record

# Errors that mean a project could not be fetched. Other errors are not caught.
NETWORK_ERRORS = (
    URLError,
    TimeoutError,
    ConnectionError,
    http.client.HTTPException,
    json.JSONDecodeError,
)


# PyPI treats case and runs of - _ . as the same project name
def normalize_name(name):
    return re.sub(r"[-_.]+", "-", name).lower()


# read the project names and return the wheels
def fetch_project(project):
    url = f"https://pypi.org/pypi/{project}/json"
    req = Request(url, headers={"User-Agent": "CS3460-PackageScanner/1.0"})
    with urlopen(req, timeout=20) as response:
        data = json.load(response)
    wheels = [
        f for f in data["urls"]
        if f["packagetype"] == "bdist_wheel" and not f.get("yanked", False)
    ]
    return data["info"]["name"], data["info"]["version"], wheels


# picks one wheel to work with preferring py3-none-any when possible
def choose_wheel(wheels):
    for w in wheels:
        if "py3-none-any" in w["filename"]:
            return w
    return sorted(wheels, key=lambda x: x["filename"])[0]


# downloads a single wheel file and returns its path to be accessed by other functions
def download_wheel(url, filename):
    path = os.path.join("wheelhouse", filename)
    urllib.request.urlretrieve(url, path)
    return path


# use package_scanner to get the data needed from each wheel file we unzip
def scan_package(wheel_path):
    with tempfile.TemporaryDirectory() as tmp:
        with zipfile.ZipFile(wheel_path) as zf:
            zf.extractall(tmp)
        result = package_scanner.scan_directory(tmp)
        return result
        # result owns the metadata needed after tmp is deleted


def main():
    if len(sys.argv) < 2:
        print("Usage: python pypi_collector.py packages.txt")
        return

    packages_file = sys.argv[1]

    # create the wheelhouse directory each time
    os.makedirs("wheelhouse", exist_ok=True)

    # separates each project name so it can be easily traversed one at a time
    with open(packages_file) as f:
        packages = [line.strip() for line in f if line.strip()]

    count = 0       # so it can stop at 100 good wheel files
    manifest = []   # to hold the individual wheel data
    results = []    # hold the info needed for final summary
    records = []    # per-package data for results.json
    seen = set()    # normalized names of projects already collected

    for p in packages:
        if count >= 100:
            break

        try:
            name, version, wheels = fetch_project(p)
        except NETWORK_ERRORS as e:
            print(f"Skip {p}: could not fetch metadata ({e})")
            continue

        # different candidate names can resolve to the same project
        key = normalize_name(name)
        if key in seen:
            print(f"Skip {p}: {name} was already collected")
            continue

        if not wheels:
            print(f"Skip {p}: no wheels found")
            continue

        wheel = choose_wheel(wheels)
        try:
            wheel_path = download_wheel(wheel["url"], wheel["filename"])
        except NETWORK_ERRORS as e:
            # do not leave a partial wheel in wheelhouse
            partial = os.path.join("wheelhouse", wheel["filename"])
            if os.path.exists(partial):
                os.remove(partial)
            print(f"Skip {p}: download failed ({e})")
            continue

        # only a corrupt zip is skipped; scanner errors are not caught
        try:
            result = scan_package(wheel_path)
        except zipfile.BadZipFile as e:
            os.remove(wheel_path)
            print(f"Skip {p}: invalid wheel file ({e})")
            continue

        seen.add(key)
        results.append(result)
        records.append(result_to_record(result))

        deps = len(result.metadata.dependencies)
        entry_pts = len(result.metadata.entry_points)
        native = result.native_count
        # individual package summary
        print(
            f"[{count + 1}/100] "
            f"{name} {version} "
            f"deps={deps} "
            f"entry_points={entry_pts} "
            f"native={native}"
        )

        if count == 0:
            print_inventory_sample(name, result)

        # store all the relevant data from the wheel to add to the JSON object later
        entry = {
            "project": name,
            "version": version,
            "wheel": wheel["filename"],
            "url": wheel["url"],
            "total_bytes": result.total_bytes,
            "files": [
                {
                    "path": fi.path,
                    "type": fi.type.name,
                    "size": fi.size
                }
                for fi in result.files
            ]
        }

        manifest.append(entry)

        count += 1

    analyzer = package_scanner.BatchAnalyzer()
    summary = analyzer.summarize_batch(results)

    print_summary(summary)

    # write all the collected data into a JSON
    with open("manifest.json", "w") as f:
        json.dump(manifest, f, indent=2)

    with open("results.json", "w") as f:
        json.dump(records, f, indent=2)
    print("Results written to: results.json")


if __name__ == "__main__":
    main()
