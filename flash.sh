#!/usr/bin/env bash
printf '%s\n' 'BRUNOsys - WiiWaker'
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
source scripts/idf-env.sh
monitor=0
WW_PORT=${WW_PORT:-}
while (( $# )); do
    case "$1" in
        -p|--port) [[ $# -ge 2 && -n $2 ]] || ww_die 'Missing serial port.'; WW_PORT=$2; shift;;
        --monitor) monitor=1;;
        -h|--help) echo 'Usage: ./flash.sh [-p PORT] [--monitor]'; exit 0;;
        *) ww_die "Unknown option: $1";;
    esac
    shift
done
ww_init_idf
ww_select_port
./build.sh
# Flash does not erase the NVS partition.
if (( monitor )); then idf.py -p "$WW_PORT" flash monitor; else idf.py -p "$WW_PORT" flash; fi
