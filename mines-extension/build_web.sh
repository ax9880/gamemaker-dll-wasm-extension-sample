#!/bin/bash

set -e

# Path to your Emscripten SDK
export EMSDK=/d/workspace/cpp/emsdk/

#cmake --preset wasm-release
cmake --build --preset wasm-release

cp build/wasm-release/bin/* ../ExtensionTest/extensions/MinesWebExtension/
cp mines/js/msys-mines.js ../ExtensionTest/extensions/MinesWebExtension/
