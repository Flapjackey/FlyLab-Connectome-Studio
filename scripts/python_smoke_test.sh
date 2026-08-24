#!/usr/bin/env bash
set -euo pipefail

project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_root="$project_root/out/build/linux-server-debug"
endpoint=${1:-127.0.0.1:50063}
audit_root=$(mktemp -d /tmp/flylab-python-smoke.XXXXXX)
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

handshake=$("$build_root/flylab-submit" --handshake "$endpoint")
grep -q 'capability=bounded-python-v1' <<<"$handshake"
grep -q 'capability=bounded-python-stream-v1' <<<"$handshake"
printf '%s\n' "$handshake"

submit=$("$build_root/flylab-submit" --python experiments/python_gain_sweep.py \
  experiments/python_standalone.json "$endpoint")
printf '%s\n' "$submit"
grep -q 'status=completed run_count=3' <<<"$submit"
mapfile -t run_ids < <(sed -n 's/^run_id=//p' <<<"$submit")
[[ ${#run_ids[@]} -eq 3 ]]

for run_id in "${run_ids[@]}"; do
  status=
  for _ in {1..100}; do
    status=$("$build_root/flylab-submit" --status "$run_id" "$endpoint")
    [[ "$status" == *"status=completed"* ]] && break
    sleep 0.1
  done
  [[ "$status" == *"status=completed"* ]]
  artifacts=$("$build_root/flylab-submit" --artifacts "$run_id" "$endpoint")
  grep -q '^python_script.py ' <<<"$artifacts"
  grep -q '^python_plan.json ' <<<"$artifacts"
  grep -q '^python_sweep.json ' <<<"$artifacts"
  grep -q '^summary.json ' <<<"$artifacts"
done

run_count_before=$("$build_root/flylab-submit" --list "$endpoint" | wc -l)
cat >"$audit_root/cancelled.py" <<'PYTHON'
def experiment(flylab):
    for value in range(1000000000):
        pass
    flylab.run("must-not-be-created")
PYTHON
if timeout 0.2 "$build_root/flylab-submit" --python "$audit_root/cancelled.py" \
  experiments/python_standalone.json "$endpoint" >"$audit_root/cancelled.out" 2>&1; then
  echo "cancelled Python unexpectedly completed" >&2
  exit 1
fi
sleep 0.3
run_count_after=$("$build_root/flylab-submit" --list "$endpoint" | wc -l)
[[ "$run_count_before" -eq "$run_count_after" ]]

printf 'def experiment(flylab):\n    import os\n    flylab.run("unsafe")\n' \
  >"$audit_root/rejected.py"
if "$build_root/flylab-submit" --python "$audit_root/rejected.py" \
  experiments/python_standalone.json "$endpoint" >"$audit_root/rejected.out" 2>&1; then
  echo "unsafe Python unexpectedly succeeded" >&2
  exit 1
fi
grep -q 'status=rejected run_count=0' "$audit_root/rejected.out"

printf 'python_runs_completed=3\nstream_disconnect_cancelled=true\nunsafe_python_rejected=true\naudit_root=%s\n' "$audit_root"
