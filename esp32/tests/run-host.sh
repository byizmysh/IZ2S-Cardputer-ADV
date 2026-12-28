#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$root"
: "${IZ2S_SD_ROOT:?Set IZ2S_SD_ROOT to the extracted stock IZ2S 0.7.0 SD kit}"
export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}"
python3 esp32/tools/layout.py --check
python3 -m unittest discover -s esp32/tests -p 'test_*.py' -v
node esp32/tests/bundle.test.mjs
node esp32/tests/original-loader.test.mjs
node engines/iz2sciv-core/tools/check.mjs
sh esp32/firmware/components/iz2s_ui/tests/run-host.sh
sh esp32/firmware/components/iz2s_installer/tests/run-host.sh
build=$(mktemp -d "${TMPDIR:-/tmp}/adv-storage-test.XXXXXX")
trap 'rm -rf "$build"' EXIT HUP INT TERM
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -Iesp32/firmware/components/iz2s_storage/tests \
  -Iesp32/firmware/components/iz2s_storage/include -Iesp32/firmware/main \
  esp32/firmware/components/iz2s_storage/storage.c \
  esp32/firmware/components/iz2s_storage/tests/test_storage.c \
  -lcrypto -o "$build/storage-test"
"$build/storage-test"
