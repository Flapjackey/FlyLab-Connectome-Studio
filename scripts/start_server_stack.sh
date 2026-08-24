#!/usr/bin/env bash
set -euo pipefail

project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
if [[ -n "${FLYLAB_SERVER_PRESET:-}" ]]; then
  build_root="$project_root/out/build/$FLYLAB_SERVER_PRESET"
elif [[ -x "$project_root/out/build/linux-cuda-debug/flylab-server" ]]; then
  build_root="$project_root/out/build/linux-cuda-debug"
else
  build_root="$project_root/out/build/linux-server-debug"
fi
runtime_root="$project_root/out/runtime/server-stack"
log_root="$project_root/logs/runtime"
run_root="$project_root/runs"
endpoint=${FLYLAB_ENDPOINT:-0.0.0.0:50051}

server="$build_root/flylab-server"
worker="$build_root/flylab-worker"
if [[ ! -x "$server" || ! -x "$worker" ]]; then
  echo "Сервер FlyLab не собран. Сначала соберите linux-server-debug или linux-cuda-debug." >&2
  exit 2
fi

mkdir -p "$runtime_root" "$log_root" "$run_root"
if [[ -f "$runtime_root/launcher.pid" ]]; then
  old_pid=$(<"$runtime_root/launcher.pid")
  if [[ "$old_pid" =~ ^[0-9]+$ ]] && kill -0 "$old_pid" 2>/dev/null; then
    echo "Сервер FlyLab уже запущен (PID $old_pid)." >&2
    exit 3
  fi
fi

server_pid=
worker_pid=
cleanup() {
  [[ -n "$worker_pid" ]] && kill "$worker_pid" 2>/dev/null || true
  [[ -n "$server_pid" ]] && kill "$server_pid" 2>/dev/null || true
  wait "$worker_pid" "$server_pid" 2>/dev/null || true
  rm -f "$runtime_root/launcher.pid" "$runtime_root/server.pid" "$runtime_root/worker.pid"
}
trap cleanup EXIT INT TERM

printf '%s\n' "$$" >"$runtime_root/launcher.pid"
"$server" "$endpoint" "$run_root" >>"$log_root/server.log" 2>&1 &
server_pid=$!
"$worker" --watch "$run_root" >>"$log_root/worker.log" 2>&1 &
worker_pid=$!
printf '%s\n' "$server_pid" >"$runtime_root/server.pid"
printf '%s\n' "$worker_pid" >"$runtime_root/worker.pid"
echo "Сервер FlyLab запущен: $endpoint"

wait -n "$server_pid" "$worker_pid"
