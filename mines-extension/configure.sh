#!/bin/bash
set -e

# Windows
cmake --preset windows-release

# Wasm
export EMSDK=/c/emsdk/

cmake --preset wasm-release
