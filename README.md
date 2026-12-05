# C++ Semester Project - CS 3460 - Fall 2026

### Project and Group Info
Project Name - C++ Project \
Project Topic - PyPI Package Scanner

Logan Baker - A02310450 - a02310450@usu.edu - **Team Leader** \
Kolton Freeman - A02315828 - a02315828@usu.edu \
Zack Zollinger - A02352310 - a02352310@usu.edu 

### Build and Run
Requirements: CMake 3.20+, a C++20 compiler, Python 3 (with development
headers, e.g. `python3-dev` on Debian/Ubuntu), git, and an internet
connection (pybind11 and GoogleTest are downloaded, and the packages
are collected from PyPI).

Clone with the pybind11 submodule:

    git clone --recursive <repository-url>

If you already cloned without `--recursive`, run:

    git submodule update --init --recursive

Then, from the root directory, run:

    ./build.sh

This builds the module, then collects 100 wheels into `wheelhouse/`,
scans them, writes `manifest.json` and `results.json`, and prints the
batch summary.

### Running the tests
After building:

    ctest --test-dir build --output-on-failure

(On Windows with Visual Studio, add `-C Debug`.)

Python tests (after building; use `python3` on Linux/macOS):

    python -m unittest discover -s tests -v

To verify the output of a full run (after `./build.sh`):

    python tests/check_run.py
