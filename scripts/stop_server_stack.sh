#!/usr/bin/env bash
set -euo pipefail

project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
runtime_root="$project_root/out/runtime/server-stack"
pid_file="$runtime_root/launcher.pid"

[[ -f "$pid_file" ]] || exit 0
launcher_pid=$(<"$pid_file")
if [[ ! "$launcher_pid" =~ ^[0-9]+$ ]] || ! kill -0 "$launcher_pid" 2>/dev/null; then
  rm -f "$pid_file" "$runtime_root/server.pid" "$runtime_root/worker.pid"
  exit 0
fi

command_line=$(tr '\0' ' ' <"/proc/$launcher_pid/cmdline")
if [[ "$command_line" != *"scripts/start_server_stack.sh"* ]]; then
  echo "Refusing to stop unrelated PID $launcher_pid" >&2
  exit 1
fi

kill -TERM "$launcher_pid"
for _ in {1..50}; do
  kill -0 "$launcher_pid" 2>/dev/null || exit 0
  sleep 0.1
done
echo "FlyLab server stack did not stop in time (PID $launcher_pid)." >&2
exit 1

