# FlyLab Connectome Studio — руководство разработчика

Read this file before making a project change. Update it in the same change when
architecture, operating workflow, status or a decision changes.

## Purpose

FlyLab is a C++-first, locally controlled research platform for reproducible
connectome experiments. It tests constrained hypotheses about sensorimotor
self-state mechanisms; it does not claim to model consciousness.

## Current vertical slice

`flylab-submit` submits JSON → gRPC control-plane persists an immutable run →
separate `flylab-worker` process claims queued work → C++ graph/rate core
executes a subgraph bundle → the run directory records status, events, summary
metrics and activity time series.

The included bundle validates infrastructure only; it is not biological evidence.

All submitted experiments must satisfy `RunManifest` schema version 1. The
server validates and canonicalizes it before assigning a `run_id`.

A controlled experiment is a server-validated pair with one shared `group_id`
and immutable `control` and `perturbation` roles. Both runs must reference the
same dataset version and network bundle. Each manifest separately records
structure/pathway/weight provenance and the preferred compute device.

Workers use the `SimulationEngine` interface. `rate/cpu` is the deterministic
reference and `rate/cuda` implements the same contract in a separate opt-in
module. CUDA device IDs are enforced and failure never silently falls back to
CPU.

Subgraph bundles contain `metadata.json`, `neurons.csv`, and `edges.csv`.
Loading validates dataset/version, counts, contiguous local indices, unique
source neuron IDs, and edge bounds. Results retain the source-ID mapping and a
deterministic bundle checksum. The checksum detects accidental drift; it is not
a cryptographic signature.

Completed graph runs persist `summary.json`, `activity.csv`, and
`neuron_mapping.csv`. Clients list and download these only through gRPC.

The optional manifest field `model.trace_stride` controls artifact sampling,
not simulation accuracy. A value of 10 records every tenth state while all model
steps still execute; the final state is always recorded. `activity.csv` keeps
the original zero-based model step numbers so the Windows timeline can display
sparse traces without inventing empty frames.

`flylab-import-codex` builds an experiment-local induced subgraph from Codex
neuron and connection CSV exports plus an explicit source-neuron selection.
It preserves source IDs and dataset provenance. Scientific selection criteria
remain outside the importer so they can be versioned with each experiment.
The importer streams source rows, supports quoted UTF-8/CRLF CSV, validates
weights and reports scanned, selected and threshold-filtered row counts.

The frozen BANC v888 source dataset is stored only under ignored `data/local/`.
Download, integrity checks and the distinction between raw and imported data are
documented in [`BANC_DATASET_RU.md`](BANC_DATASET_RU.md). The pyarrow adapter
decodes Feather; `flylab-import-banc` owns canonical metadata, strict C++
validation and atomic publication of the executable bundle.

The worker emits progress events during the simulation, refreshes its heartbeat
at safe points, checks cancellation every step, and records wall-clock runtime.

## Repository map

| Location | Responsibility | Must not contain |
|---|---|---|
| `core/` | deterministic domain and artifact storage | gRPC or UI policy |
| `cuda/` | CUDA implementation of numerical backends | API, queue or UI policy |
| `apps/import_codex/` | source CSV to validated bundle adapter | scientific selection policy |
| `apps/import_banc/` | BANC staging finalization and atomic publication | Feather decoding or model interpretation |
| `banc_tools/` | pinned Feather decoding and deterministic graph selection | canonical bundle validation |
| `apps/inspect_bundle/` | validate and profile one bundle before execution | scientific interpretation |
| `apps/benchmark/` | repeatable CPU/CUDA engine baseline measurement | benchmark conclusions |
| `apps/generate_synthetic_bundle/` | deterministic non-scientific scale fixtures | biological claims |
| `apps/python_runner/` | local diagnostic entry point for bounded scripts | alternative policy |
| `apps/submit/` | CLI client for API and smoke tests | server implementation |
| `apps/recover/` | explicit stale-run recovery tool | automatic reruns |
| `apps/server/` | gRPC control-plane and validation | simulation equations |
| `apps/server/gpu_monitor.*` | read-only NVIDIA device telemetry | scheduling or model logic |
| `apps/worker/` | isolated process invoking core | API/network policy |
| `apps/desktop/` | native Windows Qt operator interface and desktop logs | simulation equations |
| `protocol/` | versioned public API contract | implementation logic |
| `python_runner/` | restricted Python host policy | model implementation or direct CUDA access |
| `scripts/` | reviewed build, launch, smoke and cleanup automation | passwords or datasets |
| `tests/` | deterministic contracts and fixtures | production runtime state |
| `experiments/` | versioned declarative inputs | generated output |
| `docs/` | architecture and operating instructions | unverifiable claims |
| `languages/` | reviewed Russian and English UI catalogs | protocol or model data |
| `profiles/` | client catalog of prepared model bundles and defaults | raw connectome data or bundle contents |

Generated builds, runs, logs and local/full connectome exports are never source
artifacts and must remain excluded from Git. See `docs/GITHUB.md` before the
first publication.

The desktop presentation layer is split by responsibility so that new tabs do
not turn one source file into a monolith:

| Desktop source | Responsibility |
|---|---|
| `main_window.cpp` | window composition, data and settings pages |
| `main_window_experiment.cpp` | experiment form and pair submission |
| `main_window_monitor.cpp` | run history, live status and GPU telemetry |
| `main_window_python.cpp` | project tree, validation and bounded server submission |
| `network_viewport.*` | interactive perspective graph and signal rendering |
| `i18n/` | runtime translation catalog discovery and loading |

## Invariants

1. Every execution has a unique `run_id` and immutable `manifest.json`.
2. `events.jsonl` is append-only; status is a replaceable summary.
3. A run becomes `completed` only after its final completion event is persisted.
4. A stale worker is marked `interrupted`; it is never silently re-run.
5. API failure must not execute model code or corrupt completed artifacts.
6. Model logic has one source of truth: C++ core/CUDA; Python and UI call it.
7. Scientific results must record data version, seed, parameters, backend and code revision.
8. Run states use the centralized state machine; final states are immutable.

## Operating locally

```bash
cmake --preset linux-server-debug && cmake --build --preset linux-server-debug
./out/build/linux-server-debug/flylab-import-codex neurons.csv connections.csv selected_ids.txt data/my_bundle banc v888
./out/build/linux-server-debug/flylab-server 127.0.0.1:50051 "$PWD/runs"
# second terminal
./out/build/linux-server-debug/flylab-worker --watch "$PWD/runs"
# third terminal
./out/build/linux-server-debug/flylab-submit experiments/self_vs_external.json
# controlled pair:
./out/build/linux-server-debug/flylab-submit --pair experiments/self_vs_external.json experiments/external_perturbation.json
# cancellation: ./out/build/linux-server-debug/flylab-submit --cancel <run_id>
# status: ./out/build/linux-server-debug/flylab-submit --status <run_id>
# list: ./out/build/linux-server-debug/flylab-submit --list
# artifacts: ./out/build/linux-server-debug/flylab-submit --artifacts <run_id>
# download: ./out/build/linux-server-debug/flylab-submit --download <run_id> <name> <output>
# stale-run audit: ./out/build/linux-server-debug/flylab-recover "$PWD/runs" 30000
```

## Documentation rule

Use [`README.md`](README.md) as the documentation index. Update this guide and
add an ADR in `docs/adr/` when choosing an architectural
trade-off. Do not call a feature complete until a command demonstrating it has
been run and the evidence is recorded in the change.

Requirements for transferring the system to a physical Linux host and a clean
Windows workstation are maintained in [`DEPLOYMENT.md`](DEPLOYMENT.md). Update
that checklist whenever runtime dependencies, ports, artifacts or packaging
change.

## Code-quality gate

Run `clang-format -i` on changed C++ headers and sources, build with
`-DFLYLAB_WARNINGS_AS_ERRORS=ON`, and run `ctest --preset linux-server-debug` before
calling a server change complete. Run `bash scripts/smoke_test.sh` for the full
process/API/artifact path.

CUDA changes additionally require the `linux-cuda-debug` build/test preset and
`scripts/cuda_smoke_test.sh` on a supported CUDA device. V100 verification is
post-release and does not block release 0.1.

## Cancellation and recovery

Cancellation is cooperative: the server persists `cancel.request`, and workers
check it at every CPU simulation step. Cancellation requests are idempotent and
are rejected after a run reaches a final state. A heartbeat is written at the
same safe points. `flylab-recover` marks stale `running` runs as `interrupted`;
it never silently retries them.

## Server-stage completion boundary

The CPU reference workhorse is complete when the quality gate passes and a
clean process-level smoke test proves submission, claiming, progress streaming,
execution, final status, artifact listing and artifact download. The current
repository meets that boundary.

This does not mean the scientific model or V100 optimization is complete.
Authentication/TLS, multi-host queueing, durable database storage and production
telemetry are deliberate later layers. Their interfaces have extension points.

Prepared bundles are immutable during a worker session. The worker keeps each
validated, parsed graph in a process-wide RAM cache, so control/perturbation and
later runs with the same bundle identity do not parse CSV again. Restarting the
worker intentionally clears this cache.

## Desktop stage

The native Windows Qt shell has a real versioned handshake, six workspace
boundaries and configurable structured desktop logs. Its background API monitor
loads runs and selected-run events without blocking the UI. Settings discover
server-side CUDA devices, and the runs workspace displays live utilization,
VRAM, temperature and power. Linux owns execution and telemetry; Windows owns
presentation. Russian and English catalogs cover the current UI; language is
selected in settings and applied on the next launch. Read `docs/DESKTOP.md` for
the two-preset build and test workflow and `docs/LOCALIZATION.md` for catalog
maintenance.

The object workspace has a code-native interactive perspective renderer with
rotation, zoom and hover metadata. It labels its initial scene as demonstration
data, then replaces it with a selected completed run's validated `network.json`
and `activity.csv`. Provenance-labelled source coordinates are used when
available; otherwise the generated sphere remains explicitly synthetic. Neither
geometry nor simultaneous activity is presented as evidence of causal propagation.

The experiment workspace submits a validated control plus perturbation pair,
tracks both runs and compares their summary artifacts. Selecting an executable
server GPU changes the manifest to `rate/cuda`; CPU remains the automatic
default. Repeat/ensemble scheduling can be added without changing the pair
contract.

The Python workspace combines local project browsing, atomic saves, syntax
highlighting and non-executing `ast.parse` validation with a bounded server
runner. Server scripts only produce allow-listed standalone manifest variants;
ordinary C++/CUDA workers execute them. Source, plan, output and declared JSON
metadata remain attached to every generated run. See ADR 0010 and
`docs/PYTHON_RUNNER.md`.

GPU selection is recorded and enforced by the CUDA worker. The completed run's
`summary.json` is proof of the actual device; live telemetry alone is not.
Do not turn the bounded runner into arbitrary remote Python. Imports, file and
network calls, dynamic attributes and unbounded process access are outside the
release contract.

## Release 0.1 boundary

Release 0.1 requires the existing server and experiment workflow plus a tested
CUDA backend, enforced device selection, bounded Python runner and a basic 3D
network/activity view. Driver-visible GPUs that report
`execution_available=false` do not satisfy the CUDA requirement.
