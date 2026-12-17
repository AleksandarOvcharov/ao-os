#!/bin/sh
# Runs tools/tests/user/files.c inside AO OS under QEMU (see qemu_files.py).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if command -v python3 >/dev/null 2>&1; then PY=python3; else PY=python; fi
exec "$PY" "$ROOT/tools/tests/qemu_files.py"
