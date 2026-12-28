#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Test a committed revision in a new build directory, leaving the checkout intact.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
target=$(git rev-parse --verify "${1:-875e77d06c22515ff00721374e94fa6e1b51efbd}^{commit}")
mkdir -p build
work=$(mktemp -d "$PWD/build/audit14.XXXXXX")
printf 'Izvor %s\nRadna fascikla %s\n' "$target" "$work"
git archive "$target" | tar -xC "$work"
cp docs/audit-14/probes.inc "$work/src/qt6/"
cd "$work"
python3 - <<'PY'
from pathlib import Path
test = Path('src/qt6/test.cpp')
s = test.read_text()
begin = s.index('    auto trigger =')
end = s.rindex('  }\n  mpv_terminate_destroy')
assert begin < end and 'auto get =' in s[:begin]
test.write_text(s[:begin] + '#include "probes.inc"\n' + s[end:])
PY
cmake -S . -B build/gui -G Ninja -DCMAKE_BUILD_TYPE=Release -DBOMI_GUI_TEST=ON
export QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_RULES='default.info=true'
bash src/qt6/check.sh 2>&1 | tee probes.log
