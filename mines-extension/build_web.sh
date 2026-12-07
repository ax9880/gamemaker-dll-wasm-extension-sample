#!/bin/bash
set -e

cmake --build --preset wasm-release

cp build/wasm-release/bin/* ../ExtensionTest/extensions/MinesExtension/
