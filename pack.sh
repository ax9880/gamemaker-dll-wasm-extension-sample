#!/bin/bash

set -e

# https://stackoverflow.com/a/39653436
version=$(grep -Po '"extensionVersion": *\K"[^"]*"' ExtensionTest/extensions/MinesExtension/MinesExtension.yy | sed 's/"//g')

zip -r "mines-extension-${version}.zip" ExtensionTest/extensions/ ExtensionTest/scripts/
