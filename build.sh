#!/usr/bin/env bash
printf '%s\n' 'BRUNOsys - WiiWaker'
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
source scripts/idf-env.sh
reset=0
clean=0
for arg in "$@"; do
    case "$arg" in
        --reset-config) reset=1;;
        --clean) clean=1;;
        -h|--help) echo 'Usage: ./build.sh [--reset-config] [--clean]'; exit 0;;
        *) ww_die "Unknown option: $arg";;
    esac
done
ww_init_idf
if (( reset )) && [[ -f sdkconfig ]]; then
    backup=$(mktemp sdkconfig.backup.XXXXXX)
    mv sdkconfig "$backup"
    echo "Previous sdkconfig saved to $backup"
fi
if (( clean )) && [[ -f build/CMakeCache.txt ]]; then idf.py fullclean; fi
idf.py reconfigure
bash scripts/check-config.sh sdkconfig
idf.py build
