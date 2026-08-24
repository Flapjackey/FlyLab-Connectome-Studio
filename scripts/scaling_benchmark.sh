#!/usr/bin/env bash
set -euo pipefail

project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_name=${FLYLAB_BENCHMARK_BUILD:-linux-cuda-release}
build_root="$project_root/out/build/$build_name"
fan_out=${FLYLAB_BENCHMARK_FAN_OUT:-8}
repeats=${FLYLAB_BENCHMARK_REPEATS:-3}
trace_stride=${FLYLAB_BENCHMARK_TRACE_STRIDE:-1}
base_manifest="$project_root/experiments/self_vs_external.json"
audit_root=$(mktemp -d /tmp/flylab-scaling.XXXXXX)
if [[ $# -gt 0 ]]; then
  sizes=("$@")
else
  sizes=(1000 5000 20000)
fi

for executable in flylab-generate-synthetic-bundle flylab-inspect-bundle flylab-benchmark; do
  if [[ ! -x "$build_root/$executable" ]]; then
    echo "Missing $build_root/$executable; build preset $build_name first" >&2
    exit 2
  fi
done

for neuron_count in "${sizes[@]}"; do
  bundle="$audit_root/n$neuron_count-f$fan_out"
  "$build_root/flylab-generate-synthetic-bundle" "$bundle" "$neuron_count" "$fan_out"
  "$build_root/flylab-inspect-bundle" "$bundle" --steps 50 \
    >"$audit_root/inspect-$neuron_count.json"
  "$build_root/flylab-benchmark" "$base_manifest" --bundle "$bundle" --backend cpu \
    --trace-stride "$trace_stride" --repeats "$repeats" --warmup 1 \
    >"$audit_root/cpu-$neuron_count.json"
  "$build_root/flylab-benchmark" "$base_manifest" --bundle "$bundle" --backend cuda \
    --device cuda:0 --trace-stride "$trace_stride" --repeats "$repeats" --warmup 1 \
    >"$audit_root/cuda-$neuron_count.json"
  echo "completed neurons=$neuron_count fan_out=$fan_out trace_stride=$trace_stride"
done

echo "Scaling benchmark results: $audit_root"
