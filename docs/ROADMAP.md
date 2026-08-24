# План развития FlyLab Connectome Studio 0.1

## Release definition

FlyLab 0.1 is a locally controlled research prototype with a native Windows
operator application and a Linux compute service. Release requires:

1. reproducible control/perturbation experiments and auditable artifacts;
2. real CUDA execution with enforced device selection and CPU/CUDA parity;
3. bounded Python control scripts using an allow-listed API;
4. basic interactive 3D network and activity visualization;
5. one-command local startup, diagnostics and documented recovery;
6. automated unit, process, API and desktop integration checks.

## Current state

| Area | State | Release estimate |
|---|---|---:|
| C++ core, manifests, bundles | implemented | 96% |
| Connectome ingestion | Codex CSV and real BANC Feather vertical slice operational | 94% |
| Server, worker, gRPC, artifacts | implemented | 97% |
| Control/perturbation workflow | implemented | 90% |
| Windows shell and telemetry | partial | 86% |
| Python editor and bounded runner | streaming, cancellable and non-blocking | 96% |
| CUDA execution | functional; cached and sampled scaling measured | 88% |
| 3D visualization | coordinates, timeline and deterministic LOD implemented | 90% |
| Full release verification | local matrix passed; clean-machine test remains | 96% |

The weighted FlyLab 0.1 estimate is maintained in user-facing progress reports;
it is not a substitute for the release checklist above.

Current reviewed estimate (2026-08-24): **98% complete, 2% remaining**.
CUDA now executes through the full API/worker/artifact path on a supported GPU with
CPU parity. The bounded Python runner now creates validated worker runs through
the Windows editor and preserves its source, plan and output. Python output now
streams without blocking the window and in-flight planning is cancellable.
Release packaging and repeat/ensemble scheduling remain unfinished. The full
local CPU/CUDA/Windows Debug and Release matrix passed; see
[`RELEASE_TEST_REPORT.md`](RELEASE_TEST_REPORT.md).
Real-data ingestion now handles quoted CSV and a pinned BANC v888 Feather
adapter. A 173-neuron/662-edge DNp32 slice passed CPU, CUDA, API and artifact
checks with real coordinates and source hashes.
Benchmarking now covers deterministic graphs up to 100,000 neurons. A validated
bundle cache and configurable trace sampling reduced the 100,000-neuron CUDA
median from 347.40 ms end-to-end to 22.10 ms for cached execution with five
captured frames. Full-connectome signed dynamics and server-side artifact LOD
remain future scientific work. V100 verification is post-release.

## Ordered remaining work

1. Add repeat/ensemble scheduling and aggregate comparisons.
2. Run release packaging, failure recovery and clean-machine installation tests.

Tesla V100 installation and compatibility testing are explicitly post-release
work because transferring the complete environment to that server is costly.
Release work must remain usable and testable on ordinary supported NVIDIA GPUs.

Authentication/TLS, multi-host queues and durable database storage are post-0.1
unless deployment outside a trusted local network makes them mandatory earlier.
