#!/bin/bash
# Usage: sudo ./default_cgroups.sh <default_cgroup_dir> <outdir>

set -euo pipefail

CGROUP_DEFAULT="${1:-/sys/fs/cgroup/default}"
OUTDIR="${2:-./results_default2}"
INTERVAL="1"
DURATION="60"
FORKS="200"
VM="2"
VM_BYTES="300M"


if [ "$(id -u)" -ne 0 ]; then
  echo "Run as root: sudo $0 ..." >&2
  exit 2
fi

if [ ! -d "$CGROUP_DEFAULT" ]; then
  echo "ERROR: cgroup not found at $CGROUP_DEFAULT" >&2
  exit 3
fi

mkdir -p "$OUTDIR"
LOG="/tmp/stress_default.log"

echo "Default cgroup: $CGROUP_DEFAULT"
echo "pids.max: $(cat "$CGROUP_DEFAULT/pids.max" 2>/dev/null || echo 'n/a')"
echo "memory.max: $(cat "$CGROUP_DEFAULT/memory.max" 2>/dev/null || echo 'n/a')"
echo "cpu.max: $(cat "$CGROUP_DEFAULT/cpu.max" 2>/dev/null || echo 'n/a')"

# Starting monitor process
sudo ./monitor.sh "$CGROUP_DEFAULT" "$OUTDIR/metrics_default.csv" "$INTERVAL" &
MON_PID=$!
echo "$MON_PID" > "$OUTDIR/monitor_default.pid"

# Starting stress-ng test
/usr/bin/stress-ng --fork "$FORKS" --vm "$VM" --vm-bytes "$VM_BYTES" --timeout "${DURATION}s" > "$LOG" 2>&1 &
S_PID=$!
echo "$S_PID" > "$OUTDIR/stress_default.pid"

# Puting pid of stress-ng into test cgroup
echo "$S_PID" > "$CGROUP_DEFAULT/cgroup.procs"
echo "Puted stress-ng pid $S_PID into $CGROUP_DEFAULT"

wait "$S_PID" || true

# Kill monitor process
kill "$MON_PID" 2>/dev/null || true

# Save log
cp "$LOG" "$OUTDIR/"
echo "default test finished. Results in $OUTDIR"
