#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
binary=$(mktemp)
trap 'rm -f "$binary"' EXIT
for test in test-radio test-network test-network-service; do
    "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -pedantic -Itests/mocks "tests/$test.cpp" -o "$binary"
    "$binary"
done
for script in build.sh flash.sh scripts/*.sh; do bash -n "$script"; done
python3 - <<'PY'
from pathlib import Path
import re, subprocess, tempfile
s=Path("portal_ui.h").read_text()
script=re.search(r'<script>(.*?)</script>',s,re.S).group(1)
with tempfile.NamedTemporaryFile(suffix='.js', mode='w') as f:
    f.write(script);f.flush();subprocess.run(['node','--check',f.name],check=True)
PY
node tests/test-installer.js
node tests/test-portal-power.js
