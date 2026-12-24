#!/bin/sh
# Host unit tests for the browser's pages and addresses (apps/html.h), the calculator (apps/calc.h), pictures (apps/bmp.h)
# days and months (apps/dates.h),
# the table (apps/sheet.h),
# the weather (apps/weather.h),
# search results (apps/search.h),
# minesweeper (apps/minefield.h) and blocks (apps/well.h).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
mkdir -p "$ROOT/build"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" -I"$ROOT/include" "$ROOT/tools/tests/browser_test.c" -o "$ROOT/build/browser-test"
"$ROOT/build/browser-test"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" "$ROOT/tools/tests/calc_test.c" -o "$ROOT/build/calc-test"
"$ROOT/build/calc-test"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" "$ROOT/tools/tests/bmp_test.c" -o "$ROOT/build/bmp-test"
"$ROOT/build/bmp-test"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" "$ROOT/tools/tests/mines_test.c" -o "$ROOT/build/mines-test"
"$ROOT/build/mines-test"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" "$ROOT/tools/tests/blocks_test.c" -o "$ROOT/build/blocks-test"
"$ROOT/build/blocks-test"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" -I"$ROOT/include" "$ROOT/tools/tests/dates_test.c" -o "$ROOT/build/dates-test"
"$ROOT/build/dates-test"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" -I"$ROOT/include" "$ROOT/tools/tests/sheet_test.c" -o "$ROOT/build/sheet-test"
"$ROOT/build/sheet-test"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" -I"$ROOT/include" "$ROOT/tools/tests/weather_test.c" -o "$ROOT/build/weather-test"
"$ROOT/build/weather-test"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" -I"$ROOT/include" "$ROOT/tools/tests/search_test.c" -o "$ROOT/build/search-test"
"$ROOT/build/search-test"
