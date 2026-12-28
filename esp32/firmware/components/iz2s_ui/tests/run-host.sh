#!/bin/sh
set -eu
ui=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
components=$(dirname -- "$ui")
build=$(mktemp -d "${TMPDIR:-/tmp}/iz2s-ui-test.XXXXXX")
trap 'rm -rf "$build"' EXIT HUP INT TERM
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined \
  -I"$components/iz2s_installer/include" -I"$ui/include" -I"$components/iz2s_theme/include" -I"$components/iz2s_board/include" \
  "$ui/view.c" "$ui/input.c" "$components/iz2s_theme/themes.c" "$components/iz2s_board/keys.c" \
  "$ui/tests/host_test.c" -o "$build/ui-test"
"$build/ui-test" "$@"
