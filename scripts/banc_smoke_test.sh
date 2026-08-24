#!/usr/bin/env bash
set -euo pipefail

project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_root="$project_root/out/build/linux-cuda-debug"
endpoint=${1:-127.0.0.1:50064}
manifest="$project_root/experiments/banc_v888_dnp32_engineering.json"
bundle="$project_root/data/imported/banc-v888-dnp32-h1-n2000-v2"
audit_root=$(mktemp -d /tmp/flylab-banc-smoke.XXXXXX)

for executable in flylab-server flylab-worker flylab-submit; do
  if [[ ! -x "$build_root/$executable" ]]; then
    echo "Missing $build_root/$executable; build linux-cuda-debug first" >&2
    exit 2
  fi
done
if [[ ! -f "$bundle/metadata.json" ]]; then
  echo "Missing imported BANC bundle; follow docs/BANC_DATASET_RU.md" >&2
  exit 2
fi

server_pid=
worker_pid=
cleanup() {
  [[ -n "$worker_pid" ]] && kill "$worker_pid" 2>/dev/null || true
  [[ -n "$server_pid" ]] && kill "$server_pid" 2>/dev/null || true
  wait "$worker_pid" "$server_pid" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

cd "$project_root"
"$build_root/flylab-server" "$endpoint" "$audit_root" >"$audit_root/server.log" 2>&1 &
server_pid=$!
"$build_root/flylab-worker" --watch "$audit_root" >"$audit_root/worker.log" 2>&1 &
worker_pid=$!
sleep 1

"$build_root/flylab-submit" --handshake "$endpoint"
submit=$("$build_root/flylab-submit" "$manifest" "$endpoint")
printf '%s\n' "$submit"
run_id=$(sed -n 's/^run_id=//p' <<<"$submit")
[[ -n "$run_id" ]] || {
  echo "BANC submission did not return a run ID" >&2
  exit 1
}
for _ in $(seq 1 100); do
  status=$("$build_root/flylab-submit" --status "$run_id" "$endpoint")
  [[ "$status" == *"status=completed"* ]] && break
  [[ "$status" == *"status=failed"* || "$status" == *"status=cancelled"* ]] && {
    echo "$status" >&2
    exit 1
  }
  sleep 0.1
done
[[ "$status" == *"status=completed"* ]] || {
  echo "BANC run did not complete: $status" >&2
  exit 1
}

"$build_root/flylab-submit" --download "$run_id" summary.json \
  "$audit_root/summary.json" "$endpoint"
"$build_root/flylab-submit" --download "$run_id" network.json \
  "$audit_root/network.json" "$endpoint"
"$build_root/flylab-submit" --download "$run_id" activity.csv \
  "$audit_root/activity.csv" "$endpoint"

grep -q '"actual_compute_device": "cuda:0"' "$audit_root/summary.json"
grep -q '"bundle_checksum": "334766b5cde1e3c9"' "$audit_root/summary.json"
grep -q '"coordinate_space": "banc_v888_nm"' "$audit_root/network.json"
if grep -Eiq '(^|,)(nan|inf|-inf)(,|$)' "$audit_root/activity.csv"; then
  echo "BANC activity contains a non-finite value" >&2
  exit 1
fi

echo "banc_run_completed=true"
echo "cuda_execution=true"
echo "finite_activity=true"
echo "network_bytes=$(stat -c %s "$audit_root/network.json")"
echo "activity_bytes=$(stat -c %s "$audit_root/activity.csv")"
echo "audit_root=$audit_root"
