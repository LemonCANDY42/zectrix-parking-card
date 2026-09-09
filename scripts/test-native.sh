#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p .tmp/tests
c++ -std=c++17 -Wall -Wextra -Werror -Ifirmware/components/note4_core/include firmware/components/note4_core/core.cc tests/core/core_test.cc -o .tmp/tests/core
.tmp/tests/core
IDF_LOCAL="${IDF_PATH:-$PWD/local/toolchains/esp-idf}"
cc -c "$IDF_LOCAL/components/json/cJSON/cJSON.c" -o .tmp/tests/cJSON.o
c++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -DNOTE4_DATA_DIR='"/tmp/note4-store-test"' -Itests/store/stubs -I/opt/homebrew/opt/openssl@3/include -Ifirmware/main -Ifirmware/components/note4_core/include -I"$IDF_LOCAL/components/json/cJSON" firmware/main/store.cc firmware/components/note4_core/core.cc tests/store/store_test.cc .tmp/tests/cJSON.o -L/opt/homebrew/opt/openssl@3/lib -lcrypto -o .tmp/tests/store
.tmp/tests/store
c++ -std=c++17 -Wall -Wextra -Werror -Ifirmware/main -Ifirmware/components/note4_core/include -I"$IDF_LOCAL/components/json/cJSON" firmware/main/network_profiles.cc tests/network/profiles_test.cc .tmp/tests/cJSON.o -o .tmp/tests/network-profiles
.tmp/tests/network-profiles
c++ -std=c++17 -Wall -Wextra -Werror -Itests/ui/stubs -Ifirmware/main -Ifirmware/components/zectrix_canvas/include -Ifirmware/components/zectrix_canvas/font firmware/main/ui_text.cc firmware/components/zectrix_canvas/zectrix_canvas.cc tests/ui/font_test.cc -o .tmp/tests/ui-font
.tmp/tests/ui-font
c++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -DNOTE4_DATA_DIR='"/tmp/note4-power-test"' -Itests/power/stubs -Itests/store/stubs -I/opt/homebrew/opt/openssl@3/include -Ifirmware/main -Ifirmware/components/zectrix_board -Ifirmware/components/zectrix_board/include -Ifirmware/components/note4_core/include -I"$IDF_LOCAL/components/json/cJSON" firmware/main/power_history.cc firmware/main/power_policy.cc firmware/components/zectrix_board/charge_status.cc firmware/main/store.cc firmware/components/note4_core/core.cc tests/power/power_test.cc .tmp/tests/cJSON.o -L/opt/homebrew/opt/openssl@3/lib -lcrypto -o .tmp/tests/power
.tmp/tests/power
c++ -std=c++17 -Wall -Wextra -Werror -Itests/ui/stubs -Ifirmware/main -Ifirmware/components/zectrix_canvas/include -Ifirmware/components/zectrix_canvas/font -Ifirmware/components/note4_core/include -I"$IDF_LOCAL/components/json/cJSON" firmware/main/power_estimate.cc firmware/main/status_overlay.cc firmware/main/ui_text.cc firmware/components/zectrix_canvas/zectrix_canvas.cc tests/status/status_test.cc .tmp/tests/cJSON.o -o .tmp/tests/status
.tmp/tests/status
