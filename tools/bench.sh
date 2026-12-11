#!/usr/bin/env bash
set -euo pipefail

# Builds the host benchmarks in benchmarks/ (google_benchmark + CodSpeed) into benchmarks/build.
# CODSPEED_MODE selects the instrument the binary is built for: simulation (default), walltime,
# memory, or off for a plain google_benchmark binary.
# Run them with: codspeed run -m simulation -- ./benchmarks/build/firmware_benchmarks

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/benchmarks/build"

cmake -S "$ROOT_DIR/benchmarks" -B "$BUILD_DIR" -DCODSPEED_MODE="${CODSPEED_MODE:-simulation}"
cmake --build "$BUILD_DIR" -j "$(nproc 2>/dev/null || echo 2)"
