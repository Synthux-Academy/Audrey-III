#!/bin/sh
# Host tests: src/core/synclock.cpp (its expected output is in synclock.expected), the settings
# (specs/settings.md) on RAM flash, then src/transfer/service.cpp against lib/usb-transfer's JS
# client and web/audrey-transfer.
# Needs a C++17 compiler and Node 20+, and the lib/usb-transfer submodule.
set -e
cd "$(dirname "$0")"
OUT=build
CXX=${CXX:-c++}
USB_TRANSFER=../lib/usb-transfer
FLAGS="-std=c++17 -g -Wall -Wextra -Wno-unused-parameter -I. -I../src -I../src/core -I$USB_TRANSFER/cpp -I$USB_TRANSFER/test/stub ${SANITIZE--fsanitize=address,undefined}"
mkdir -p $OUT

echo "# synclock"
$CXX $FLAGS -o $OUT/synclock synclock.test.cpp ../src/core/synclock.cpp
$OUT/synclock > $OUT/synclock.out
diff synclock.expected $OUT/synclock.out && echo "ok"

echo "# settings"
$CXX $FLAGS -o $OUT/settings settings.test.cpp ../src/settings.cpp $USB_TRANSFER/cpp/usb_transfer/protocol.cpp
$OUT/settings

echo "# transfer"
$CXX $FLAGS -o $OUT/harness harness.cpp ../src/settings.cpp ../src/transfer/service.cpp $USB_TRANSFER/cpp/usb_transfer/*.cpp
# web/audrey-transfer imports the shared package by name, as the page does through its import
# map: Node finds it through node_modules/ (git-ignored)
mkdir -p ../node_modules/@synthuxacademy
ln -sfn ../../lib/usb-transfer/js ../node_modules/@synthuxacademy/usb-transfer
HARNESS=$PWD/$OUT/harness node --test transfer.test.mjs audrey-transfer.test.mjs
