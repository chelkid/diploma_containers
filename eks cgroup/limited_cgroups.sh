#!/bin/bash
# Usage: sudo ./limited_cgroups.sh <test_cgroup_dir> <outdir>

set -euo pipefail

CGROUP_TEST="${1:-/sys/fs/cgroup/test}"
OUTDIR="${2:-./results_limiited}"
INTERVAL="1"
DURATION="60"
FORKS="200"
VM="2"
VM_BYTES="300M"

if [ "$(id -u)" -ne 0 ]; then
  echo "Run as root: sudo $0 ..." >&2
  exit 2
fi

if [ ! -d "$CGROUP_TEST" ]; then
  echo "ERROR: cgroup not found at $CGROUP_TEST" >&2
  exit 3
fi

mkdir -p "$OUTDIR"
LOG="/tmp/stress_limited.log"

echo "Test cgroup: $CGROUP_TEST"
echo "pids.max: $(cat "$CGROUP_TEST/pids.max" 2>/dev/null || echo 'n/a')"
echo "memory.max: $(cat "$CGROUP_TEST/memory.max" 2>/dev/null || echo 'n/a')"
echo "cpu.max: $(cat "$CGROUP_TEST/cpu.max" 2>/dev/null || echo 'n/a')"

# Starting monitor process
sudo ./monitor.sh "$CGROUP_TEST" "$OUTDIR/metrics_limited.csv" "$INTERVAL" &
MON_PID=$!
echo "$MON_PID" > "$OUTDIR/monitor_limited.pid"

# Starting stress-ng test
/usr/bin/stress-ng --fork "$FORKS" --vm "$VM" --vm-bytes "$VM_BYTES" --timeout "${DURATION}s" > "$LOG" 2>&1 &
S_PID=$!
echo "$S_PID" > "$OUTDIR/stress_limited.pid"

# Puting pid of stress-ng into test cgroup
echo "$S_PID" > "$CGROUP_TEST/cgroup.procs"
echo "Puted stress-ng pid $S_PID into $CGROUP_TEST"

wait "$S_PID" || true

# Kill monitor process
kill "$MON_PID" 2>/dev/null || true

# Save log
cp "$LOG" "$OUTDIR/"
echo "Limited test finished. Results in $OUTDIR"
