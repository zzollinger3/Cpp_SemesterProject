# Python Package Scanner — System Design

**CS 3460 Modern C++ · Project 4 · Milestone 4: Implementation and Evaluation**
Team: Logan Baker (lead), Kolton Freeman, Zack Zollinger

## Overview

This document describes the design and final implementation of a Python package metadata analyzer. The program reads a text file of line-separated project names (`packages.txt`), downloads one wheel for each of the first 100 distinct projects that have one, scans each wheel, and reports statistics for all the analyzed packages. These statistics include the number of declared dependencies, packages with entry points, packages with native files, native files, native bytes, and the total number of Python, native-library, metadata, and data/other files.

The Python code is responsible only for collecting and extracting the wheels, calling the C++ module, and reporting the values that the C++ code returns. All parsing and analysis happens in C++ and is exposed to Python through a pybind11 module named `package_scanner`. This document covers the requirements, the final class structure, the tests, and the results of running them. It updates the Milestone 3 design to describe the final implementation; the changes are summarized below.

## Design Changes

The implementation follows the Milestone 3 class structure. The differences are listed here, and the later sections describe the final version.

| Area | Milestone 3 design | Final implementation | Reason |
|---|---|---|---|
| `NativeAnalyzer` | Strategy version keeps no state and writes straight into `ScanResult` | Inherits `PackageAnalyzer` and keeps its original `analyze(files)` and getters, with a second `analyze(root, files, result)` overload for the scanner. Its counters are still reset at the start of every call | Its unit tests (T4, T9a) call the original methods directly, and the overload lets the scanner run it like any other analyzer |
| Missing directory | `PackageScanner::scan()` checks the folder and throws `std::runtime_error` | No explicit check. `std::filesystem` throws `filesystem_error` (derived from `std::runtime_error`), which Python sees as `RuntimeError` | Same behavior with less code; checked by T10a |
| `summarize_batch()` | A free function kept as a wrapper, next to `scan_directory()` | Only `scan_directory()` remains a free function. Python calls `BatchAnalyzer.summarize_batch()` through the binding | The wrapper was never needed, since the `BatchAnalyzer` class is bound directly |
| Data/other count | `BatchSummary::data_other_files` | `BatchSummary::other_files` | Naming only |
| Python structure | `PyPICollector`, `scan_wheel()` and `BatchReporter` as separate components | Module functions: `pypi_collector.py` (`fetch_project`, `choose_wheel`, `download_wheel`, `scan_package`, `normalize_name`, `main`) and `batch_reporter.py` (`result_to_record`, `print_inventory_sample`, `print_summary`) | The code was already organized as functions, and a class added nothing |
| Error handling (R8) | A wheel that fails to scan is skipped | Network and JSON errors skip the project, and a corrupt zip is skipped and its file is deleted. Errors from the C++ scanner are not caught | Catching every exception would hide real scanner bugs |
| Duplicate projects | Not specified | A project is skipped if its normalized PyPI name (case and runs of `-`, `_`, `.` ignored) has already been collected | Several candidate names can resolve to the same project, and the 100 collected projects must be distinct |
| Output files | `manifest.json` holds project, version, wheel filename and URL | `manifest.json` also holds each package's total bytes and file list. `results.json` holds the metadata and statistics. `wheelhouse/` is kept after the run | `results.json` is the Milestone 2 output, and the wheels are the Milestone 1 collection record |
| Tests | Hand-built fixtures under `tests/fixtures/`, `pytest` for Python | T1–T3 use fixture files. The scanner tests (T8, T9b, T10a, T10b, T11) build their fixture folders at run time. Python tests use `unittest`, and T7 is a script that checks a real run | Fixtures made at run time have exact sizes and avoid empty folders in git. `unittest` is in the standard library |
| Build | Not specified | CMake places the module in `build/python/` on every platform, and `build.sh` is marked executable and runs on Windows (Git Bash) and Linux (tested on Ubuntu 26.04 LTS under WSL 2). Line endings for `.sh` files are fixed by `.gitattributes`, and the README explains the pybind11 submodule | Earlier builds only worked on Windows |

---

## 1. Requirements

The requirements below split the functionality of the package scanner into smaller testable parts. They are referred to by ID throughout this design.

| ID | Description |
|----|-------------|
| **R1** | Given a wheel that Python has downloaded and extracted, scan it for its metadata. This metadata includes items such as package name, version, and Python version requirements. |
| **R2** | Scan the metadata of the extracted wheel for all declared dependencies that each Python package has. |
| **R3** | Scan the metadata and extract the entry points for each Python package. |
| **R4** | Count the native files and bytes contained within each extracted wheel, ignoring those which are non-native Python files. |
| **R5** | Accept the results of all the wheel scans and then create a simple batch analysis of the metadata found from all of them as a result. |
| **R6** | Store the individual metadata findings from all wheels in a JSON file (`results.json`). Using the batch analysis, report the overall statistics in a clean, interpretable format, including the Milestone 1 totals for Python, native-library, metadata, and data/other files. Keep the Milestone 1 outputs: `manifest.json` records the project, version, wheel filename and URL for each package, and the run prints an inventory sample (relative path, category, size) for the first scanned package. Python only serializes and prints values returned by C++; it does not reopen package files, classify files, or recompute statistics. |
| **R7** | Inventory every regular file in an extracted wheel exactly once, with its path relative to the wheel root and its size in bytes, and classify it as `Metadata` (inside a `.dist-info` directory, checked first), `Python` (`.py`), `NativeLibrary` (`.so`, `.pyd`, `.dll`, `.dylib`), or `DataOther`. |
| **R8** | Handle bad input without stopping the batch: a package with no `METADATA` file produces empty metadata fields, a missing extraction directory raises an error, a project that cannot be fetched or downloaded is reported and skipped, and a wheel that is not a valid zip file is reported, deleted and skipped. Errors raised by the C++ scanner itself are not suppressed. |
| **R9** | Collect the wheels from PyPI: for each project name in the input file, query the PyPI JSON API, choose one non-yanked wheel deterministically (preferring `py3-none-any`), and download it into `wheelhouse/`, until wheels from 100 distinct projects have been collected. Projects without a wheel, projects that cannot be fetched, and projects already collected (names compared ignoring case and the separators `-`, `_` and `.`) are skipped. Packages are not installed and dependencies are not downloaded. `wheelhouse/` is kept after the run. |

Below on the left is an example of the record stored for each individual wheel in `results.json`, using the Milestone 2 format. On the right is the final batch report printed by one run of the finished program.

| Example metadata stored in JSON | Example final batch summary |
|---|---|
| <pre>[<br>  {<br>    "name": "example-pkg",<br>    "version": "1.4.2",<br>    "requires_python": ">=3.10",<br>    "dependencies": ["requests>=2.31"],<br>    "entry_points": [<br>      {"group": "console_scripts",<br>       "name": "example-tool",<br>       "target": "example_pkg.cli:main"}<br>    ],<br>    "total_files": 54,<br>    "total_bytes": 183420,<br>    "native_count": 0,<br>    "native_bytes": 0<br>  },<br>  ...<br>]</pre> | <pre>=== Batch Summary ===<br>Packages analyzed: 100<br>Declared dependencies: 743<br>Packages with entry points: 29<br>Packages with native files: 10<br><br>=== File Statistics ===<br>Python files: 4942<br>Native files: 75<br>Metadata files: 562<br>Data/Other files: 5183<br>Native bytes: 63883516<br>Results written to: results.json</pre> |

---

## 2. System Design

The overall structure of the system consists of four main C++ classes that divide the work into individual parts: **PackageScanner**, **MetadataParser**, **NativeAnalyzer**, and **BatchAnalyzer**. A small abstract interface, **PackageAnalyzer**, lets `PackageScanner` run `MetadataParser` and `NativeAnalyzer` the same way (the Strategy pattern, described in the bonus section). A few plain structures hold the data passed between those classes and returned to Python, so each class and structure has a clearly defined purpose.

Python calls two things in the C++ module: the free function `scan_directory()`, which creates a `PackageScanner` and scans one extracted wheel, and the `BatchAnalyzer` class, whose `summarize_batch()` method summarizes the list of `ScanResult` values. Both are exposed through pybind11 in `bindings.cpp`, which only declares the bindings and contains no logic.

![System overview](images/system_overview.png)

*Figure 1. System overview: how a package moves from the Python collector through the C++ classes and back to Python.*

### 2.1 Data structures

These structures are defined in `package_scanner.h`. They hold data only and have no behavior.

```cpp
enum class FileType { Python, NativeLibrary, Metadata, DataOther };

struct FileInfo {
    std::string path;          // relative to the wheel root, '/' separated
    FileType type{};
    std::uint64_t size{};
};

struct EntryPoint {
    std::string group;
    std::string name;
    std::string target;
};

struct PackageMetadata {
    std::string name;
    std::string version;
    std::string requires_python;            // empty when absent
    std::vector<std::string> dependencies;  // every Requires-Dist value
    std::vector<EntryPoint> entry_points;
};

struct ScanResult {
    std::vector<FileInfo> files;
    std::uint64_t total_bytes{};
    PackageMetadata metadata;
    std::uint64_t native_count{};
    std::uint64_t native_bytes{};
};

struct BatchSummary {
    std::size_t packages{};
    std::size_t declared_dependencies{};
    std::size_t packages_with_entry_points{};
    std::size_t packages_with_native_files{};
    std::uint64_t native_files{};      // also the NativeLibrary category total
    std::uint64_t native_bytes{};
    std::size_t python_files{};        // file category totals
    std::size_t metadata_files{};
    std::size_t other_files{};         // the Data/Other category
};
```

Each scanned package gets one `ScanResult`, which groups everything learned about that package: its `FileInfo` inventory, its `PackageMetadata` (including `EntryPoint` values), and its native statistics. `BatchSummary` keeps the aggregate counts for the whole batch; `native_files` counts `NativeLibrary` files, so it doubles as the fourth category total. All of these structures are bound to Python with pybind11, so Python can read every field of a `ScanResult` and a `BatchSummary` without parsing or recomputing anything.

### 2.2 Class diagram

![Class diagram](images/class_diagram.png)

*Figure 2. UML class diagram of the final implementation. Labeled arrows show usage (runs, creates, analyzes); filled diamonds show composition (contains); the triangle shows that `MetadataParser` and `NativeAnalyzer` implement the `PackageAnalyzer` interface.*

`PackageScanner` holds a list of `PackageAnalyzer` objects, registered in its constructor, and calls each one through the interface without knowing which concrete class it is. `MetadataParser` and `NativeAnalyzer` implement that interface and never talk to each other; both only read the `FileInfo` inventory that the scanner builds, and each writes its own fields of the `ScanResult`. `BatchAnalyzer` is independent of the scanner: it only reads finished `ScanResult` values and creates the `BatchSummary`. This keeps the dependencies one-directional, so each class can be tested on its own.

### 2.3 Classes and responsibilities

#### PackageScanner (R7, R8)

`PackageScanner` coordinates the scan of one extracted wheel. It is the only class that touches the directory structure: it walks the extracted wheel once with `std::filesystem::recursive_directory_iterator`, classifies each file, and records its path relative to the wheel root and its size. It then runs each registered analyzer on that inventory and returns a single `ScanResult`.

```cpp
class PackageScanner {
private:
    std::vector<std::unique_ptr<PackageAnalyzer>> analyzers;

    std::vector<FileInfo> buildInventory(const std::string& root) const;
    static FileType classify(const std::filesystem::path& relative);

public:
    PackageScanner();    // registers NativeAnalyzer, then MetadataParser
    ~PackageScanner();
    void addAnalyzer(std::unique_ptr<PackageAnalyzer> analyzer);
    ScanResult scan(const std::string& root);
};

// Kept for pybind11 so the Python API stays a single function call.
ScanResult scan_directory(const std::string& dir_path);
```

How `scan()` works:

- It starts every call with a new `ScanResult`, so nothing carries over from one package to the next, even though one scanner object can be reused.
- `buildInventory()` stores each file's path with `lexically_relative()` and `generic_string()`, so paths are relative to the wheel root and use `/` on every platform. `MetadataParser` depends on this to find `METADATA`. Directory order is whatever the operating system returns, so tests look files up by path.
- `classify()` receives the relative path. A file inside a `*.dist-info/` directory is `Metadata`; this is checked first, so a `.py` file inside a `.dist-info` folder is still `Metadata`. Otherwise `.py` is `Python`; `.so`, `.pyd`, `.dll` and `.dylib` are `NativeLibrary`; everything else is `DataOther`. Extensions are compared as written, so upper-case extensions are not recognized.
- `total_bytes` is the sum of the file sizes.
- The analyzers then run in registration order (`NativeAnalyzer`, then `MetadataParser`).
- A directory that does not exist makes `recursive_directory_iterator` throw `std::filesystem::filesystem_error`, which derives from `std::runtime_error`. pybind11 raises it in Python as `RuntimeError`, which is the behavior R8 requires.

The constructor and destructor are defined in the `.cpp` file because `package_scanner.h` only forward-declares `PackageAnalyzer` (`package_analyzer.h` includes `package_scanner.h`, so the header cannot include it back).

Because the scanner owns all directory access, the other classes only need the inventory, and the directory is walked exactly once per package.

#### PackageAnalyzer

`PackageAnalyzer` is the abstract interface that every per-package analysis implements.

```cpp
class PackageAnalyzer {
public:
    virtual ~PackageAnalyzer() = default;
    virtual void analyze(const std::string& root,
                         const std::vector<FileInfo>& files,
                         ScanResult& result) = 0;
};
```

An analyzer receives the wheel root, the inventory, and the `ScanResult` being built, and writes its own results into the `ScanResult`. Adding a new analysis means writing one new class and registering it with `addAnalyzer()`; `scan()` does not change.

#### MetadataParser (R1, R2, R3)

The `MetadataParser` class is responsible for extracting package metadata, dependencies, and entry points from an extracted Python wheel, satisfying requirements R1, R2, and R3.

The original standalone functions, `parse_metadata()` and `parse_entry_points()`, were refactored into methods of the `MetadataParser` class while preserving their existing parsing functionality.

```cpp
class MetadataParser : public PackageAnalyzer {
private:
    std::vector<EntryPoint> parseEntryPoints(const std::string& path);

public:
    PackageMetadata parse(const std::string& root,
                          const std::vector<FileInfo>& files);

    void analyze(const std::string& root,
                 const std::vector<FileInfo>& files,
                 ScanResult& result) override;
};
```

The public `parse()` method accepts the package's root directory and a vector of `FileInfo` objects. It locates the `METADATA` file in the inventory and extracts the package name, version, required Python version, and declared dependencies, appending every `Requires-Dist` value. The header section ends at the first blank line, and a line beginning with a space or tab continues the previous field. It also calls the private `parseEntryPoints()` method for `entry_points.txt`, which reads `[group]` headings and `name = target` assignments, ignoring comments, blank lines, and entries without a name or target.

Entry point extraction occurs independently of metadata extraction, allowing entry points to be collected even when the `METADATA` file is missing. When `METADATA` is missing, `parse()` returns empty fields, which satisfies R8.

The class inherits from the abstract `PackageAnalyzer` interface. Its `analyze()` method, marked `override`, calls `parse()` and stores the result in `result.metadata`.

The class does not require persistent data members, allowing the same parser to be reused without retaining information from previous packages.

**C++ Language Features Used**

- Encapsulation through public and private methods.
- Inheritance from the `PackageAnalyzer` interface and runtime polymorphism through the virtual `analyze()` method, marked `override`.
- STL containers and algorithms, including `std::vector` and `std::replace`.
- A lambda for storing each parsed field, and `std::filesystem::path` for locating files in the inventory.

#### NativeAnalyzer (R4)

The `NativeAnalyzer` class defines how the statistics about native files are determined. Some of the extracted Python package wheels contain native libraries, and others do not. The `FileInfo` structure holds the information necessary to determine which files are native library files.

```cpp
class NativeAnalyzer : public PackageAnalyzer {
private:
    std::uint64_t native_count = 0;
    std::uint64_t native_bytes = 0;

public:
    void analyze(const std::vector<FileInfo>& files);

    void analyze(const std::string& root,
                 const std::vector<FileInfo>& files,
                 ScanResult& result) override;

    std::uint64_t get_native_count() const;
    std::uint64_t get_native_bytes() const;
};
```

`analyze(files)` counts the `NativeLibrary` entries and adds up their sizes. It resets `native_count` and `native_bytes` to zero before counting, so values never carry over from a previous package, even though the scanner reuses one object for every package. The second overload is the `PackageAnalyzer` interface: it calls the first and copies the two numbers into `result.native_count` and `result.native_bytes`. The original method and the getters were kept so the class can be unit-tested directly (T4, T9a).

#### BatchAnalyzer (R5)

The `BatchAnalyzer` class gathers the statistics from every scanned package. Each scanned Python package has a corresponding `ScanResult` holding the data collected about it, which groups information from `PackageMetadata`, `FileInfo`, and `EntryPoint`, as seen in the diagram above.

```cpp
class BatchAnalyzer {
public:
    BatchSummary summarize_batch(const std::vector<ScanResult>& results);
};
```

`summarize_batch()` combines the per-package results into one `BatchSummary`: the number of packages, the total declared dependencies, the number of packages with entry points, the number of packages with native files, and the total native files and bytes. It also counts the Python, metadata, and data/other files from each package's `FileInfo` list. Native library files are not counted again from the list, because `native_files` already holds that total.

The responsibilities that were once combined and spread across several functions are now separate: `NativeAnalyzer` examines the native files in one package, and `BatchAnalyzer` totals the results across packages.

#### Python side (R6, R8, R9)

Python keeps its role from earlier milestones: it collects and extracts the wheels, calls the C++ module, and writes and prints values that C++ returns.

| Python module and functions | Responsibility |
|---|---|
| `pypi_collector.py`: `fetch_project`, `choose_wheel`, `download_wheel`, `normalize_name` | Query the PyPI JSON API, pick one non-yanked wheel (preferring `py3-none-any`), download it into `wheelhouse/`, and compare project names ignoring case and the separators `-`, `_` and `.`. |
| `pypi_collector.py`: `scan_package` | Extract one wheel into a `tempfile.TemporaryDirectory`, call `package_scanner.scan_directory()`, and return the `ScanResult` while the directory still exists. |
| `pypi_collector.py`: `main` | Read the candidate names, run the collection loop until 100 distinct projects are scanned, call `BatchAnalyzer.summarize_batch()`, and write `manifest.json` and `results.json`. |
| `batch_reporter.py`: `result_to_record`, `print_inventory_sample`, `print_summary` | Convert one `ScanResult` into a JSON record, print the inventory sample for the first package, and print the `BatchSummary`. |

The module `package_scanner` is built by CMake into `build/python/`, and `pypi_collector.py` adds that folder to `sys.path`. In the collection loop, each step catches only the errors that step is expected to produce (R8): network and JSON errors skip the project, and a corrupt zip file is deleted and skipped. Errors raised by the C++ scanner are not caught, so a real scanner bug stops the run instead of being hidden. Python does not reopen package files, classify files, or recompute the aggregate statistics; the only value it derives is `total_files`, the length of the file list that C++ returned.

### 2.4 Class interactions

Figure 1 shows the flow described below.

**Collecting the wheels.** `main()` in `pypi_collector.py` goes through the candidate names in order until 100 projects have been scanned. For each name it asks PyPI for the project's JSON (`fetch_project`) and skips the project if the fetch fails, if its normalized PyPI name has already been collected, or if it has no non-yanked wheel. Otherwise `choose_wheel` picks one wheel (preferring `py3-none-any`, otherwise the first by filename), `download_wheel` saves it in `wheelhouse/`, and `scan_package` scans it. If the file is not a valid zip, it is deleted and the project is skipped. The first package that is scanned successfully also gets its inventory sample printed.

**Scanning one package.** `scan_package` extracts the wheel into a temporary directory and calls `scan_directory(tmp)`, which creates a `PackageScanner`. The constructor registers two analyzers, `NativeAnalyzer` and then `MetadataParser`. `PackageScanner::scan()` starts a new `ScanResult`, builds the inventory with one `FileInfo` per file (relative path, category, size), and adds up `total_bytes`. It then calls `analyze()` on each registered analyzer through the `PackageAnalyzer` interface, passing the root, the inventory and the `ScanResult`:

- `NativeAnalyzer` counts the `NativeLibrary` entries and their sizes and stores them in `native_count` and `native_bytes`.
- `MetadataParser` finds `METADATA` and `entry_points.txt` in the inventory, parses them, and stores the result in `metadata`.

The two analyzers never use each other's output. `scan()` returns the `ScanResult`, and pybind11 gives Python its own copy of the data, so Python can keep the result after the temporary directory is deleted.

**Summarizing the batch.** After the loop, Python passes the list of `ScanResult` values to `BatchAnalyzer.summarize_batch()`. `BatchAnalyzer` totals the dependencies, entry points, native statistics and file-type counts and returns a `BatchSummary`.

**Reporting.** Python converts each `ScanResult` into a record (`result_to_record`) and writes `results.json`, writes `manifest.json`, and prints the `BatchSummary`, so every aggregate number in the report is computed in C++. `wheelhouse/` is left in place.

### 2.5 How the design satisfies the requirements

| Requirement | Satisfied by |
|---|---|
| R1 Package metadata | `MetadataParser::parse()` reads `Name`, `Version` and `Requires-Python` from `METADATA`. |
| R2 Dependencies | `MetadataParser::parse()` appends every `Requires-Dist` value. |
| R3 Entry points | `MetadataParser::parseEntryPoints()` reads `entry_points.txt` when present. |
| R4 Native statistics | `NativeAnalyzer::analyze()` reads the `NativeLibrary` entries of the inventory; `PackageScanner` runs it for every package. |
| R5 Batch analysis | `BatchAnalyzer::summarize_batch()` produces the `BatchSummary`, including the file-type totals. |
| R6 JSON and report | `pypi_collector.py` writes `manifest.json` and `results.json`; `batch_reporter.py` converts the `ScanResult` values, prints the inventory sample for the first package, and prints the `BatchSummary`. |
| R7 Inventory and classification | `PackageScanner::buildInventory()` and `classify()`. |
| R8 Error handling | A missing directory makes `PackageScanner::scan()` throw (`RuntimeError` in Python); `MetadataParser` returns empty metadata when `METADATA` is missing; `main()` skips projects that fail to fetch or download and wheels that are not valid zip files, and does not catch scanner errors. |
| R9 Collecting the wheels | `fetch_project`, `choose_wheel`, `download_wheel` and `normalize_name`, used by the loop in `main()`; `wheelhouse/` is kept. |

### 2.6 C++ features used

| Feature | Where it is used |
|---|---|
| Abstract interface, pure virtual function, `virtual` destructor | `PackageAnalyzer` |
| Inheritance, `override`, runtime polymorphism | `MetadataParser` and `NativeAnalyzer` implement `PackageAnalyzer`, and `PackageScanner` calls them through the base interface |
| Smart pointers and ownership | `std::vector<std::unique_ptr<PackageAnalyzer>>` in `PackageScanner`, created with `std::make_unique` and passed to `addAnalyzer()` with `std::move`. There are no raw `new` or `delete` calls |
| Forward declaration, out-of-line destructor | `package_scanner.h` only forward-declares `PackageAnalyzer`, so the constructor and destructor are defined in the `.cpp` file where the type is complete |
| Encapsulation | Private helpers (`buildInventory`, `classify`, `parseEntryPoints`) and private counters in `NativeAnalyzer`; public interfaces are small |
| RAII | `std::ifstream` closes files automatically; no manual resource cleanup |
| `std::filesystem` | `recursive_directory_iterator`, `path`, `lexically_relative`, `generic_string` and `file_size` in the scanner; `path::filename` and `parent_path` in `MetadataParser` |
| STL containers and algorithms | `std::vector` and `std::string` throughout; `std::replace` and `std::getline` in the parsers |
| Lambdas | `MetadataParser::parse()` uses a lambda to store each parsed field |
| Scoped enumeration | `enum class FileType` |
| Value-initialized structs | Plain data structures with default member initializers (`std::uint64_t size{}`) |
| Fixed-width integer types | `std::uint64_t` for sizes and byte counts, `std::size_t` for counts |
| `const` correctness and references | `const std::vector<FileInfo>&` parameters and range-based `for` loops over `const FileInfo&` |
| Exceptions | `std::filesystem::filesystem_error` (a `std::runtime_error`) propagates from the scanner, and pybind11 converts it to a Python `RuntimeError` |
| Defaulted special members | `= default` constructors and destructors in `MetadataParser`, `NativeAnalyzer` and `BatchAnalyzer` |
| pybind11 | `bindings.cpp` exposes the structs, `scan_directory` and `BatchAnalyzer` to Python |
| GoogleTest | `TEST` and `EXPECT_*` in the unit tests, fetched with CMake `FetchContent` |

The project is compiled as C++20 (`cxx_std_20`).

---

## 3. Test Design

These tests are designed around the class structure and requirements above. The C++ classes are tested with executables registered with CTest: the metadata parser tests (T1–T3) are a small custom `main()` that reads fixture files, and the rest (T4, T5, T8–T11) use GoogleTest. The Python side is tested with `unittest` from the standard library. The fixture files for T1–T3 are under `tests/fixtures/`; the scanner tests create their fixture folders in a temporary directory at run time, so file sizes are exact and nothing has to be committed. Only T7 needs network access and a full run.

| Test | Target / Setup | Expected Result |
|---|---|---|
| **T1 — Metadata extraction (R1)** | `MetadataParser::parse()` on a fixture with a valid `METADATA` file (`Name: sample`, `Version: 1.0`, `Requires-Python: >=3.9`). | The name, version and required Python version are extracted correctly. |
| **T2 — Dependency extraction (R2)** | The same fixture, which has three `Requires-Dist` lines. | All three dependencies are stored in order: `requests>=2.28`, `numpy>=1.24`, `pandas`. |
| **T3 — Entry point extraction (R3)** | A fixture `entry_points.txt` with two groups, comment lines, and two invalid lines (a line without `=`, and an assignment with an empty target). | Exactly three entry points are extracted with the correct group, name and target; the comments and invalid lines are ignored. |
| **T4 — Native statistics (R4)** | `NativeAnalyzer::analyze()` on five `FileInfo` values: two native files (500 and 300 bytes) and three others. | `native_count == 2` and `native_bytes == 800`. |
| **T5 — Batch statistics (R5)** | `BatchAnalyzer::summarize_batch()` on two `ScanResult` values with known dependencies, entry points, native files and file categories. | The `BatchSummary` has 2 packages, 3 dependencies, 1 package with entry points, 2 packages with native files, 3 native files, 800 native bytes, 3 Python files, 2 metadata files and 1 data/other file. |
| **T6 — Final report (R6)** | Python `unittest`: three small wheels (`alpha`, `beta`, `gamma`) are built in a temporary folder, scanned with `scan_package()`, converted with `result_to_record()`, summarized with `BatchAnalyzer`, and printed. No network is used. | Each record holds the name, version, `requires_python`, dependencies, entry points, `total_files`, `total_bytes`, `native_count` and `native_bytes` of its `ScanResult`; the JSON written from the records loads with 3 records that have all the required keys; the `BatchSummary` has 3 packages, 3 dependencies, 1 package with entry points, 1 package and 1 file with native code (100 bytes), 3 Python files, 4 metadata files and 1 data/other file; every printed summary line equals its `BatchSummary` field; and the inventory sample shows a path, category and size. |
| **T7 — End to end (R1–R9)** | After `./build.sh` (a full run on `packages.txt`), run `python tests/check_run.py`. | `wheelhouse/` has 100 wheels; `manifest.json` and `results.json` each have 100 records; the 100 projects are distinct; and for every record the name, version and `requires_python` equal the values in that wheel's `METADATA`, and the number of dependencies equals the number of `Requires-Dist` lines. |
| **T8 — Inventory and classification (R7)** | `PackageScanner::scan()` on a folder containing `pkg/__init__.py` (100 B), `pkg/_core.so` (1000 B), `pkg/data.json` (50 B), `pkg-1.0.dist-info/METADATA` (10 B) and `pkg-1.0.dist-info/hook.py` (30 B). | 5 `FileInfo` entries with `/`-separated paths relative to the folder and exact sizes; `total_bytes == 1190`. The types are Python, NativeLibrary, DataOther, Metadata, and **Metadata** for `hook.py`, because the `.dist-info` rule is checked before the extension. |
| **T9a — `NativeAnalyzer` reuse (R4)** | Use one `NativeAnalyzer` on a package with two native files, then on a package with none. | The second analysis reports `native_count == 0` and `native_bytes == 0`. |
| **T9b — Scanner reuse (R4, R7)** | Use one `PackageScanner` to scan a folder with two native files (500 and 300 bytes) and one `.py` file, then a folder with only one `.py` file. | The second `ScanResult` has `native_count == 0`, `native_bytes == 0` and one file; nothing carries over from the first scan. |
| **T10a — Missing directory (R8)** | `PackageScanner::scan()` on a path that does not exist. | A `std::runtime_error` is thrown, which Python sees as a `RuntimeError`. |
| **T10b — No `.dist-info` (R1, R3, R8)** | Scan a folder with one `.py` file and no `.dist-info` directory. | The scan succeeds with 1 file, and the name, version, `requires_python`, dependencies and entry points are all empty. |
| **T10c — Invalid wheel (R8)** | Python `unittest`: scan a valid wheel, then a file that is not a zip, then another valid wheel. | The invalid file raises `zipfile.BadZipFile`, and the wheels before and after it are scanned correctly, with no values carried over. |
| **T11 — Analyzer strategy (bonus)** | Register a `FakeAnalyzer` with `PackageScanner::addAnalyzer()` and scan a folder with two files, twice. | The fake analyzer is called once per scan with the full inventory (2 files) and the scan root, and the value it writes into the `ScanResult` is returned. |
| **T12 — Project name matching (R9)** | Python `unittest`: compare names with `normalize_name()`. | `Typing_Extensions` becomes `typing-extensions`, `backports.zoneinfo` becomes `backports-zoneinfo`, `A.B__c--D` becomes `a-b-c-d`, and `PyYAML` and `pyyaml` give the same result. |

These tests use controlled inputs with known values for the key statistics: the number of entry points, dependencies, native files and native file sizes, along with file counts, file sizes and file-type totals. The outputs are compared with exact expected values. T7 is the one test that compares the program with an independent source, because it reads each wheel's own `METADATA` and checks the recorded values against it.

The tests isolate each part of the process so that a failed test points to a specific cause. For example, if T1–T3 pass but T8 fails, the problem is in the scanner's inventory and not in the parser. T9a and T9b separate two places where stale values could come from: `NativeAnalyzer` must reset its own counters, and `PackageScanner` must start every scan with a new `ScanResult`. T11 shows that the scanner runs an analyzer it knows nothing about, which is the point of the Strategy pattern.

Some tests cover less than their names might suggest, and this is deliberate:

- **T6** runs the reporting functions on local wheels. It does not call `main()`, because `main()` downloads from PyPI. The JSON in the test is written with the same `json.dump` call that `main()` uses, and T7 checks the real `results.json`.
- **T10c** shows that a bad file is rejected and that scanning continues to work. The `except` block in `main()` that deletes the file and skips the project is only exercised by the full run.
- **T7** is a manual run followed by a checking script; it takes several minutes and needs network access.

### 3.1 Coverage

| Requirement | Tests |
|---|---|
| R1 Package metadata | T1, T6, T7, T10b |
| R2 Dependencies | T2, T6, T7 |
| R3 Entry points | T3, T6, T10b |
| R4 Native statistics | T4, T9a, T9b |
| R5 Batch analysis | T5, T6 |
| R6 JSON and report | T6, T7 |
| R7 Inventory and classification | T8, T9b |
| R8 Error handling | T10a, T10b, T10c |
| R9 Collecting the wheels | T7, T12 |
| Strategy pattern (bonus) | T11, T9b |

Every requirement is covered by at least one automated test, except that the download part of R9 (fetching, choosing and saving wheels) is only checked by the full run, T7. T7 exercises all of R1–R9 together.

---

## 4. Evaluation Results

### 4.1 Test environment and commands

All results below were produced from the final code on two platforms: Windows 11 (Git Bash, Debug configuration) and Ubuntu 26.04 LTS under WSL 2 (a single-configuration build with Python 3.14 and CMake 4.2). They come from three commands, run from the project root after `./build.sh`:

| Command | What it runs |
|---|---|
| `ctest --test-dir build -C Debug --output-on-failure` | The 11 C++ tests: T1–T5, T8, T9a, T9b, T10a, T10b, T11 |
| `python -m unittest discover -s tests -v` | The 7 Python tests: five for T6, one for T10c and one for T12 |
| `python tests/check_run.py` | T7, which checks the files written by the full 100-package run |

### 4.2 Test results

| Test | Expected Result | Actual Result | Status |
|---|---|---|---|
| T1 — Metadata extraction | Name, version and required Python version are extracted. | `sample`, `1.0` and `>=3.9` were extracted correctly. | Pass |
| T2 — Dependency extraction | All three `Requires-Dist` values are extracted in order. | `requests>=2.28`, `numpy>=1.24` and `pandas` were extracted in that order. | Pass |
| T3 — Entry point extraction | Three valid entry points; comments and invalid lines ignored. | Three entry points (two `console_scripts`, one `plugins`) were extracted with the correct names and targets; invalid lines were ignored. | Pass |
| T4 — Native statistics | 2 native files, 800 bytes. | `native_count == 2` and `native_bytes == 800`. | Pass |
| T5 — Batch statistics | The `BatchSummary` totals match the two input packages. | 2 packages, 3 dependencies, 1 package with entry points, 2 packages with native files, 3 native files, 800 native bytes, 3 Python, 2 metadata and 1 data/other file. | Pass |
| T6 — Final report | Records, JSON, summary, printed report and inventory sample match the three local wheels. | All five checks passed: record values and `ScanResult` values agree, the JSON has 3 records with every required key, the `BatchSummary` has the expected totals, every printed line equals its field, and the sample shows path, category and size. | Pass |
| T7 — End to end | 100 wheels, 100 distinct projects, 100 records matching each wheel's `METADATA`. | "All checks passed: 100 wheels, 100 distinct projects, 100 records matching their METADATA". | Pass |
| T8 — Inventory and classification | 5 files with relative paths and exact sizes; `total_bytes == 1190`; `hook.py` inside `.dist-info` is `Metadata`. | All five entries had the expected path, size and type, including `hook.py` as `Metadata`; `total_bytes == 1190`. | Pass |
| T9a — `NativeAnalyzer` reuse | The second analysis reports no native files. | `native_count == 0` and `native_bytes == 0` after the second analysis. | Pass |
| T9b — Scanner reuse | The second scan of a pure-Python folder has no native files. | `native_count == 0`, `native_bytes == 0` and 1 file; nothing carried over. | Pass |
| T10a — Missing directory | An exception is thrown. | `std::runtime_error` was thrown. | Pass |
| T10b — No `.dist-info` | The scan succeeds with empty metadata. | 1 file was found; name, version, `requires_python`, dependencies and entry points were all empty. | Pass |
| T10c — Invalid wheel | The bad file raises `BadZipFile`; the wheels around it are scanned correctly. | `zipfile.BadZipFile` was raised, and the wheels scanned before and after were correct. | Pass |
| T11 — Analyzer strategy | A registered fake analyzer is called once per scan with the full inventory. | It was called once with 2 files and the scan root, its value appeared in the result, and a second scan made the call count 2. | Pass |
| T12 — Project name matching | Names that differ in case or in `-`, `_`, `.` compare equal. | All four comparisons gave the expected normalized names. | Pass |

**Test Summary**

| Platform | C++ tests (CTest) | Python tests (`unittest`) | End-to-end check (T7) |
|---|---|---|---|
| Windows 11 (Git Bash, Debug) | 11 of 11 passed, 0.13 s | 7 of 7 passed, 0.126 s | Passed |
| Ubuntu 26.04 LTS (WSL 2) | 11 of 11 passed, 0.02 s | 7 of 7 passed, 0.008 s | Passed |

No test failed on either platform. The per-test results above are the same on both.

### 4.3 Full run

The full run on `packages.txt` (255 candidate names) stopped once 100 distinct projects had been scanned, so not every candidate was tried. One candidate, `contextvars`, was skipped because PyPI has no wheel for it. The batch summary printed by the run was:

| Statistic | Value |
|---|---|
| Packages analyzed | 100 |
| Declared dependencies | 743 |
| Packages with entry points | 29 |
| Packages with native files | 10 |
| Python files | 4942 |
| Native files | 75 |
| Metadata files | 562 |
| Data/other files | 5183 |
| Native bytes | 63,883,516 |

The same run on Ubuntu produced identical totals, because the wheel for each project is chosen deterministically.

The first scanned package, `six`, printed an inventory sample with relative paths (for example `six-1.17.0.dist-info/METADATA`, category `Metadata`, 1658 bytes). These figures come from the PyPI releases available on the day of the run and will change when projects publish new versions.

The Python-side behavior of T10a, a missing folder raised as `RuntimeError`, was also checked by hand during development: `scan_directory('does_not_exist')` raised `RuntimeError`.

### 4.4 Failed tests and issues found

No test failed in the final run. One problem was found earlier, by the full run and not by a unit test. Before the scanner was fixed, the batch run reported `deps=0` for all 100 packages. The scanner stored absolute paths, so `MetadataParser` could not find `METADATA`. T1–T3 still passed, because their fixtures use relative paths, which showed that the parser tests alone could not catch a scanner bug. The scanner now stores paths relative to the wheel root; T8 checks this directly, T9b and T11 test the scanner class, and T7 compares every recorded value against the wheel's own `METADATA`. After the fix, the run reported 743 declared dependencies.

### 4.5 Remaining limitations

- **Platforms.** The tests and the full run were repeated on Windows 11 and on Ubuntu 26.04 LTS (WSL 2). The build has not been run on macOS.
- **T6 and T10c do not call `main()`.** `main()` downloads from PyPI, so the report functions and `scan_package()` are tested directly. The `except` blocks in `main()` that skip a project, and the deletion of a corrupt wheel, are only exercised by the full run.
- **The full run depends on PyPI.** T7 needs network access and takes several minutes, and its statistics change whenever PyPI releases new versions, so the figures in 4.3 are a snapshot.
- **One wheel per project.** The wheel is chosen deterministically (`py3-none-any` when available, otherwise the first wheel by filename), so the native-file statistics for a project describe that one wheel, which may be built for a different platform than the machine running the program.
- **Classification is by extension.** Extensions are compared as written, so `.SO` or `.PYD` would be classified as data/other.
- **Simplified metadata parsing.** `Requires-Dist` values are stored as text, so environment markers and extras are kept but not interpreted. Continuation lines in a field are joined without a separating space. Entry point targets are stored as written.
- **Scanner errors stop the run.** Errors from the C++ scanner are deliberately not caught, so a scanner bug stops the batch instead of being hidden. A corrupt zip is skipped, but other extraction failures are not handled.
- **`total_files` is computed in Python.** It is the length of the file list returned by C++, and it is the only value in `results.json` that Python derives itself.
- **Error messages are system text.** The text of the `RuntimeError` for a missing folder comes from the operating system, so tests check the exception type, not the message.

### 4.6 Build and testing instructions

Clone with the pybind11 submodule, then run `./build.sh` from the project root (from Git Bash on Windows):

    git clone --recursive <repository-url>
    cd <repository>
    ./build.sh

If the repository was cloned without `--recursive`, `build.sh` fetches the submodule itself. It builds the module into `build/python/`, then collects and scans 100 packages, writing `wheelhouse/`, `manifest.json` and `results.json`. The first configure also downloads GoogleTest, so an internet connection is needed.

On Ubuntu, install the tools first: `sudo apt install build-essential cmake python3 python3-dev git`.

To run the tests after building:

    ctest --test-dir build --output-on-failure
    python -m unittest discover -s tests -v
    python tests/check_run.py

On Windows with Visual Studio, add `-C Debug` to the `ctest` command. On Linux and macOS use `python3` where the commands say `python`. `check_run.py` reads the files written by the last `./build.sh` run.

---

## Optional Bonus — Design Pattern: Strategy

**Design problem.** In the Milestone 3 design, `PackageScanner` held a `MetadataParser` and a `NativeAnalyzer` as members and called each analysis by name: `metadata_parser.parse(...)`, then `native_analyzer.analyze(...)` followed by two getters. Each class had a different interface, so adding a new per-package analysis (such as license detection) meant adding a new member to `PackageScanner` and editing `scan()`. It also meant `scan()` could only be tested by running every real analysis on real files.

**Selected pattern.** Strategy. Each per-package analysis is a concrete strategy behind one shared interface, `PackageAnalyzer`. `PackageScanner` is the context: it holds a list of analyzers and runs each one on the same inventory without knowing what any of them does. Each analyzer writes its results directly into its own fields of the `ScanResult`.

```cpp
class PackageAnalyzer {
public:
    virtual ~PackageAnalyzer() = default;
    virtual void analyze(const std::string& root,
                         const std::vector<FileInfo>& files,
                         ScanResult& result) = 0;
};

class MetadataParser : public PackageAnalyzer { /* fills result.metadata */ };
class NativeAnalyzer : public PackageAnalyzer { /* fills native_count, native_bytes */ };

class PackageScanner {
private:
    std::vector<std::unique_ptr<PackageAnalyzer>> analyzers;
public:
    PackageScanner();  // registers NativeAnalyzer, then MetadataParser
    ~PackageScanner();
    void addAnalyzer(std::unique_ptr<PackageAnalyzer> analyzer);
    ScanResult scan(const std::string& root);
};

ScanResult PackageScanner::scan(const std::string& root) {
    ScanResult result;
    result.files = buildInventory(root);
    for (const FileInfo& file : result.files) {
        result.total_bytes += file.size;
    }
    for (auto& analyzer : analyzers) {
        analyzer->analyze(root, result.files, result);
    }
    return result;
}
```

| Role | Class |
|---|---|
| Strategy interface | `PackageAnalyzer` |
| Concrete strategies | `MetadataParser`, `NativeAnalyzer` (plus a `FakeAnalyzer` in the tests) |
| Context | `PackageScanner` |

**Differences from the Milestone 3 plan.** `NativeAnalyzer` still keeps its two counters and its original `analyze(files)` method and getters, so its unit tests (T4, T9a) are unchanged. The scanner uses a second overload, `analyze(root, files, result)`, which calls the first and copies the numbers into the `ScanResult`. The counters are reset at the start of every call, so reusing one object does not carry values over.

**Results.**

- **Extension without modification.** T11 registers a `FakeAnalyzer` with `addAnalyzer()` and scans a folder. The fake analyzer is called once per scan with the full inventory and the scan root, and the value it writes appears in the returned `ScanResult`. `scan()` was not changed to support it, and a second scan makes the call count 2.
- **Testability.** `PackageScanner` is tested with the `FakeAnalyzer`, separately from the real parsers (T11), and the real analyzers are still tested through their own interfaces (T1–T4).
- **No stale state.** Every `scan()` starts with a new `ScanResult`, and `NativeAnalyzer` resets its counters on each call. T9a checks the analyzer on its own, and T9b checks one `PackageScanner` scanning a package with native files and then a pure-Python package: the second result has no native files.

All of these tests passed (see section 4.2), and the end-to-end check T7 passed with the analyzers running through the interface.

**Limits of the pattern here.** The analyzers run in registration order and do not use each other's output. `BatchAnalyzer` is not part of the pattern because it works on the whole batch, not on one package.
