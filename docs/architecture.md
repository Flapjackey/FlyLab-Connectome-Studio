# Архитектура FlyLab Connectome Studio

The C++ core is the scientific source of truth. Python controls it through narrow
bindings; it does not own model state or implement an alternative simulation.

## Modules

- `core`: deterministic domain model, simulation interfaces and run artifacts.
- `cuda`: correctness-first `rate/cuda` kernels behind `SimulationEngine`;
  sparse layouts, batching and V100 tuning remain measured future work.
- `apps/server`: gRPC control-plane for submission, status/listing, event
  streaming, cancellation, artifact transfer and read-only compute-device
  telemetry; it never executes simulations.
- `apps/worker`: separate process that polls the filesystem queue and invokes
  the core; this is the crash-isolation boundary for CUDA work.
- `apps/import_codex`: converts selected source CSV records into validated,
  provenance-carrying subgraph bundles.
- `python_runner`: Linux-only bounded process. Python creates validated manifest
  variants through an allow-listed API; C++/CUDA remains the execution core.
- `apps/desktop`: native Windows Qt client using the same versioned gRPC API as
  other clients. It owns presentation and desktop-session logs, not model state;
  Linux/WSL never builds this target.
- `observability`: structured run/desktop logs and NVIDIA telemetry are present;
  an OpenTelemetry exporter remains a later extension.

## Reproducibility contract

Every run owns a unique `run_id` and directory containing `manifest.json`,
append-only `events.jsonl`, replaceable status/heartbeat records and immutable
result artifacts. A manifest pins dataset version, numerical backend, seed and
parameters; artifacts preserve the bundle checksum and source-neuron mapping.
The simulation result also carries the exact validated neuron metadata and edge
set used by the engine so the worker can write `network.json` without reopening
a potentially changed bundle.
CUDA summaries additionally preserve requested/actual device identity, UUID,
compute capability, runtime version and device elapsed time. Device selection
is enforced; CUDA failures never cause a silent CPU fallback.

Read `PROJECT_GUIDE.md` before extending the architecture.
