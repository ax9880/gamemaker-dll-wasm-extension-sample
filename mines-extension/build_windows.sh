#!/bin/bash
# Builds the release DLL for Windows and copies it to the extension's folder

set -e

cmake --preset windows-release
cmake --build --preset windows-release

cp build/windows-release/bin/*.dll "../ExtensionTest/extensions/MinesExtension/"