#!/bin/bash
set -e

# Windows
cmake --preset windows-release

# WASM
export EMSDK=/c/emsdk/

cmake --preset wasm-release
