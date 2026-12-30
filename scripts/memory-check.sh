#!/usr/bin/env bash
# Fills the server's cache well past its limit, then checks that memory stayed
# bounded and that the server shuts down cleanly.
# Usage: scripts/memory-check.sh BUILD_DIR   (Linux only, runs in the CI container)
set -euo pipefail

build=$1
port=18080
max_rss_kb=65536   # 64 MB, half of the limit in k8s/app.yaml

PORT=$port CACHE_BYTES=1048576 "$build/calc-server" > reports/server.log 2>&1 &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT

# Wait until it listens.
for _ in {1..50}; do
    if (exec 3<>"/dev/tcp/127.0.0.1/$port") 2>/dev/null; then break; fi
    sleep 0.1
done

"$build/calc_load" "$port" 5000

rss_kb=$(awk '/^VmRSS:/ {print $2}' "/proc/$pid/status")
echo "memory in use: ${rss_kb} kB (allowed: ${max_rss_kb} kB)"
if (( rss_kb > max_rss_kb )); then
    echo "the server used too much memory"
    exit 1
fi

kill -TERM "$pid"
status=0
wait "$pid" || status=$?
trap - EXIT
if (( status != 0 )); then
    echo "the server did not shut down cleanly (exit code $status)"
    exit 1
fi
echo "clean shutdown"
