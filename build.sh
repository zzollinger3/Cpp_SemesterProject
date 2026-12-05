#!/usr/bin/env bash
set -e

cd "$(dirname "$0")"

PYTHON=""
for candidate in python3 python; do
    if "$candidate" -c "import sys; sys.exit(sys.version_info[0] < 3)" >/dev/null 2>&1; then
        PYTHON="$candidate"
        break
    fi
done

if [ -z "$PYTHON" ]; then
    echo "Python 3 was not found." >&2
    exit 1
fi

# pybind11 is a git submodule
if [ ! -f extern/pybind11/CMakeLists.txt ]; then
    git submodule update --init --recursive
fi

mkdir -p build
cd build
cmake ..
cmake --build .
cd ..

"$PYTHON" pypi_collector.py packages.txt
