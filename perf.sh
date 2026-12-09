#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 2 ]]; then
  echo "usage: $0 <process_name> <seconds>" >&2
  exit 1
fi

pid=$(pgrep -xo "$1") || { echo "no process named $1" >&2; exit 1; }

sudo perf stat -e cpu-migrations,context-switches -p "$pid" -- sleep "$2"