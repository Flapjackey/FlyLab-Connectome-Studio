#!/usr/bin/env bash
set -euo pipefail

project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_root="$project_root/out/build/linux-server-debug"
endpoint=${1:-127.0.0.1:50061}
audit_root=$(mktemp -d /tmp/flylab-smoke.XXXXXX)
server_pid=
worker_pid=

cleanup() {
  [[ -n "$worker_pid" ]] && kill "$worker_pid" 2>/dev/null || true
  [[ -n "$server_pid" ]] && kill "$server_pid" 2>/dev/null || true
}
trap cleanup EXIT

cd "$project_root"
"$build_root/flylab-server" "$endpoint" "$audit_root" >"$audit_root/server.log" 2>&1 &
server_pid=$!
"$build_root/flylab-worker" --watch "$audit_root" >"$audit_root/worker.log" 2>&1 &
worker_pid=$!
sleep 1

"$build_root/flylab-submit" --handshake "$endpoint"
if "$build_root/flylab-submit" --pair experiments/external_perturbation.json \
  experiments/self_vs_external.json "$endpoint" >"$audit_root/invalid-pair.out" 2>&1; then
  echo "invalid reversed pair unexpectedly succeeded" >&2
  exit 1
fi
submit=$("$build_root/flylab-submit" --pair experiments/self_vs_external.json \
  experiments/external_perturbation.json "$endpoint")
printf '%s\n' "$submit"
run_id=$(sed -n 's/.*control_run_id=\([^ ]*\).*/\1/p' <<<"$submit")
perturbation_id=$(sed -n 's/.*perturbation_run_id=\([^ ]*\).*/\1/p' <<<"$submit")

for _ in {1..100}; do
  control_status=$("$build_root/flylab-submit" --status "$run_id" "$endpoint")
  perturbation_status=$("$build_root/flylab-submit" --status "$perturbation_id" "$endpoint")
  [[ "$control_status" == *"status=completed"* &&
     "$perturbation_status" == *"status=completed"* ]] && break
  sleep 0.1
done
[[ "$control_status" == *"status=completed"* ]]
[[ "$perturbation_status" == *"status=completed"* ]]

"$build_root/flylab-submit" --status "$run_id" "$endpoint"
artifact_listing=$("$build_root/flylab-submit" --artifacts "$run_id" "$endpoint")
printf '%s\n' "$artifact_listing"
grep -q '^network.json ' <<<"$artifact_listing"
"$build_root/flylab-submit" --download "$run_id" summary.json \
  "$audit_root/downloaded-summary.json" "$endpoint"
cmp "$audit_root/$run_id/artifacts/summary.json" "$audit_root/downloaded-summary.json"
grep -q '"experiment_role": "control"' "$audit_root/downloaded-summary.json"
"$build_root/flylab-submit" --download "$perturbation_id" summary.json \
  "$audit_root/downloaded-perturbation-summary.json" "$endpoint"
grep -q '"experiment_role": "perturbation"' "$audit_root/downloaded-perturbation-summary.json"
grep -q '"group_id": "example-self-vs-external-v0"' "$audit_root/downloaded-summary.json"

if "$build_root/flylab-submit" --cancel "$run_id" "$endpoint" >"$audit_root/cancel.out" 2>&1; then
  echo "final cancellation unexpectedly succeeded" >&2
  exit 1
fi

printf 'invalid_pair_rejected=true\nfinal_cancel_rejected=true\nartifact_download_match=true\naudit_root=%s\n' "$audit_root"
