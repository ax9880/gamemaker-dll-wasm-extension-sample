#!/bin/bash
# Builds the release DLL for Windows and copies it to the extension's folder

set -e

# Note: You only need to configure the project once. You can comment/delete this line while developing
cmake --preset windows-release
cmake --build --preset windows-release

cp build/windows-release/bin/*.dll "../ExtensionTest/extensions/MinesExtension/"