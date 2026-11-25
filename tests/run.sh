#!/bin/sh
# Host tests for the settings (specs/settings.md): src/settings.cpp on RAM flash, then
# src/transfer/service.cpp against lib/usb-transfer's JS client.
# Needs a C++17 compiler and Node 20+, and the lib/usb-transfer submodule.
set -e
cd "$(dirname "$0")"
OUT=build
CXX=${CXX:-c++}
USB_TRANSFER=../lib/usb-transfer
FLAGS="-std=c++17 -g -Wall -Wextra -Wno-unused-parameter -I. -I../src -I$USB_TRANSFER/cpp -I$USB_TRANSFER/test/stub ${SANITIZE--fsanitize=address,undefined}"
mkdir -p $OUT

echo "# settings"
$CXX $FLAGS -o $OUT/settings settings.test.cpp ../src/settings.cpp $USB_TRANSFER/cpp/usb_transfer/protocol.cpp
$OUT/settings

echo "# transfer"
$CXX $FLAGS -o $OUT/harness harness.cpp ../src/settings.cpp ../src/transfer/service.cpp $USB_TRANSFER/cpp/usb_transfer/*.cpp
HARNESS=$PWD/$OUT/harness node --test transfer.test.mjs
