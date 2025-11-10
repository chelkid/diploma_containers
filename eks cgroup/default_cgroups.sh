#!/bin/bash
# Usage: sudo ./default_cgroups.sh <outdir>

set -euo pipefail

OUTDIR="./results_default"
INTERVAL="1"
DURATION="60"
FORKS="200"
VM="2"
VM_BYTES="300M"

if [ "$(id -u)" -ne 0 ]; then
  echo "Run as root: sudo $0 ..." >&2
  exit 2
fi

mkdir -p "$OUTDIR"
LOG="/tmp/stress_default.log"

echo "Starting default stress-ng: forks=$FORKS vm=$VM vm-bytes=$VM_BYTES duration=${DURATION}s"
# Starting monitor process
sudo ./monitor.sh /sys/fs/cgroup "$OUTDIR/metrics_default.csv" "$INTERVAL" &
MON_PID=$!
echo "$MON_PID" > "$OUTDIR/monitor_default.pid"

# Starting stress-ng test
/usr/bin/stress-ng --fork "$FORKS" --vm "$VM" --vm-bytes "$VM_BYTES" --timeout "${DURATION}s" > "$LOG" 2>&1 &
S_PID=$!
echo "$S_PID" > "$OUTDIR/stress_default.pid"
wait "$S_PID" || true

# Kill monitor process
kill "$MON_PID" 2>/dev/null || true

# Save log
cp "$LOG" "$OUTDIR/"
echo "Default test finished. Results in $OUTDIR"
