#!/usr/bin/env bash
set -euo pipefail

project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_root="$project_root/out/build/linux-cuda-debug"
endpoint=${1:-127.0.0.1:50062}
audit_root=$(mktemp -d /tmp/flylab-cuda-smoke.XXXXXX)
server_pid=
worker_pid=

cleanup() {
  [[ -n "$worker_pid" ]] && kill "$worker_pid" 2>/dev/null || true
  [[ -n "$server_pid" ]] && kill "$server_pid" 2>/dev/null || true
}
trap cleanup EXIT

sed -e 's/"backend": "cpu"/"backend": "cuda"/' \
    -e 's/"preferred_compute_device": ""/"preferred_compute_device": "cuda:0"/' \
    "$project_root/experiments/self_vs_external.json" >"$audit_root/control.json"
sed -e 's/"backend": "cpu"/"backend": "cuda"/' \
    -e 's/"preferred_compute_device": ""/"preferred_compute_device": "cuda:0"/' \
    "$project_root/experiments/external_perturbation.json" >"$audit_root/perturbation.json"

cd "$project_root"
"$build_root/flylab-server" "$endpoint" "$audit_root" >"$audit_root/server.log" 2>&1 &
server_pid=$!
"$build_root/flylab-worker" --watch "$audit_root" >"$audit_root/worker.log" 2>&1 &
worker_pid=$!
sleep 1

handshake=$("$build_root/flylab-submit" --handshake "$endpoint")
printf '%s\n' "$handshake"
grep -q 'capability=rate/cuda' <<<"$handshake"
devices=$("$build_root/flylab-submit" --devices "$endpoint")
printf '%s\n' "$devices"
grep -q '^cuda:0 .* execution=1 ' <<<"$devices"

submit=$("$build_root/flylab-submit" --pair "$audit_root/control.json" \
  "$audit_root/perturbation.json" "$endpoint")
printf '%s\n' "$submit"
control_id=$(sed -n 's/.*control_run_id=\([^ ]*\).*/\1/p' <<<"$submit")
perturbation_id=$(sed -n 's/.*perturbation_run_id=\([^ ]*\).*/\1/p' <<<"$submit")

for _ in {1..100}; do
  control_status=$("$build_root/flylab-submit" --status "$control_id" "$endpoint")
  perturbation_status=$("$build_root/flylab-submit" --status "$perturbation_id" "$endpoint")
  [[ "$control_status" == *"status=completed"* &&
     "$perturbation_status" == *"status=completed"* ]] && break
  sleep 0.1
done
[[ "$control_status" == *"status=completed"* ]]
[[ "$perturbation_status" == *"status=completed"* ]]

"$build_root/flylab-submit" --download "$control_id" summary.json \
  "$audit_root/downloaded-summary.json" "$endpoint"
grep -q '"backend": "cuda"' "$audit_root/downloaded-summary.json"
grep -q '"actual_compute_device": "cuda:0"' "$audit_root/downloaded-summary.json"
grep -q '"device_uuid": "GPU-' "$audit_root/downloaded-summary.json"
grep -Eq '"compute_major": [1-9][0-9]*' "$audit_root/downloaded-summary.json"
"$build_root/flylab-submit" --download "$control_id" network.json \
  "$audit_root/downloaded-network.json" "$endpoint"
grep -q '"kind": "synthetic_layout"' "$audit_root/downloaded-network.json"
grep -q '"coordinate_space": "flylab_demo"' "$audit_root/downloaded-network.json"
grep -q '"position"' "$audit_root/downloaded-network.json"

printf 'cuda_execution=true\ncuda_artifact_metadata=true\ncoordinate_layout_artifact=true\naudit_root=%s\n' "$audit_root"
