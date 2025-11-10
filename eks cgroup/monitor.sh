#!/bin/bash
# Usage: sudo ./monitor.sh <cgroup_dir> <out_csv> [interval_seconds]
# Start infinite loop, which monitors cgroup and writes data csv

set -euo pipefail

CGDIR="${1:-}"
OUTCSV="${2:-}"
INTERVAL="${3:-1}"

if [ -z "$CGDIR" ] || [ -z "$OUTCSV" ]; then
  echo "Usage: $0 <cgroup_dir> <out_csv> [interval_seconds]" >&2
  exit 1
fi

echo "timestamp,pids_current,memory_current_bytes,cpu_user_usec,cpu_system_usec" > "$OUTCSV"

while true; do
  ts=$(date +%s)
  pids=$(cat "$CGDIR/pids.current" 2>/dev/null || echo 0)
  mem=$(cat "$CGDIR/memory.current" 2>/dev/null || echo 0)
  cpu_user=0; cpu_system=0
  if [ -f "$CGDIR/cpu.stat" ]; then
    cpu_user=$(grep -oP 'user_usec \K[0-9]+' "$CGDIR/cpu.stat" 2>/dev/null || echo 0)
    cpu_system=$(grep -oP 'system_usec \K[0-9]+' "$CGDIR/cpu.stat" 2>/dev/null || echo 0)
  fi
  echo "${ts},${pids},${mem},${cpu_user},${cpu_system}" >> "$OUTCSV"
  sleep "$INTERVAL"
done
