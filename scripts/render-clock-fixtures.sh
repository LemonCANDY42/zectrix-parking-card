#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p .tmp/tests
IDF_LOCAL="${IDF_PATH:-$PWD/local/toolchains/esp-idf}"
cc -c "$IDF_LOCAL/components/json/cJSON/cJSON.c" -o .tmp/tests/clock-cJSON.o
c++ -std=c++17 -Wall -Wextra -Werror -Itests/ui/stubs -Ifirmware/main -Ifirmware/components/note4_core/include -I"$IDF_LOCAL/components/json/cJSON" -Ifirmware/components/zectrix_canvas/include -Ifirmware/components/zectrix_canvas/font firmware/main/clock_screen.cc firmware/main/ui_text.cc firmware/components/zectrix_canvas/zectrix_canvas.cc tests/clock/render.cc .tmp/tests/clock-cJSON.o -o .tmp/tests/clock-render
.tmp/tests/clock-render
