#!/bin/sh
set -eu
component=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/iz2s-control-test.XXXXXX")
trap 'rm -rf "$build"' EXIT HUP INT TERM
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -pthread \
  -I"$component/include" -I"$component/upstream" -I"$component/tests" \
  "$component/iz2s_installer.c" "$component/tests/test_control.c" -o "$build/control-test"
"$build/control-test"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined \
  -I"$component/upstream" -I"$component/tests/netif" \
  "$component/upstream/ldn_tcp.c" "$component/tests/test_ldn_tcp.c" -o "$build/netif-test"
"$build/netif-test"
# Current TCP programs and save output are covered by original-loader.test.mjs.
