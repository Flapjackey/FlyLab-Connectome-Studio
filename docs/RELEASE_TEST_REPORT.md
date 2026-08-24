# FlyLab Connectome Studio 0.1 — отчёт тестового кандидата

Date: 2026-08-24

## Verdict

The current source tree passes the local release-candidate matrix in the
documented test environment. The C++ core, Linux service, bounded Python path,
CUDA worker path and native Windows shell are ready for continued prototype
work. This is not yet an installable release: packaging and a clean-machine
installation test remain open.

## Test environment

| Component | Verified environment |
|---|---|
| Client host | Windows x64 |
| Linux service | WSL2, Ubuntu 24.04 LTS |
| GPU class | NVIDIA Ampere (`sm_86`) |
| CUDA toolkit | 12.9 |

Tesla V100 verification is intentionally post-release. No result in this
report should be presented as V100 compatibility evidence.

## Automated matrix

| Preset or scenario | Result |
|---|---:|
| Linux CPU Debug | 13/13 passed after BANC finalizer addition |
| Linux CPU Release | 13/13 passed after BANC finalizer addition |
| Linux CUDA Debug | 14/14 passed after BANC finalizer addition |
| Linux CUDA Release | 14/14 passed after BANC finalizer addition |
| Windows desktop Debug | 3/3 passed |
| Windows desktop Release | 3/3 passed |
| API/server/worker process smoke | passed |
| Bounded Python process smoke | passed |
| CUDA process smoke | passed on `cuda:0` |
| Local BANC v888 vertical slice | passed on `cuda:0` |
| Translation catalogs | 231/231 RU and EN messages aligned |
| Repository and documentation preflight | passed |

Release test targets explicitly undefine `NDEBUG`. This keeps their `assert()`
checks and test-only expressions active while leaving production Release flags
unchanged.

## Scenario evidence

- A control/perturbation pair completed through gRPC and produced matching
  downloaded artifacts. Invalid pair submission and invalid cancellation were
  rejected.
- A bounded Python request planned and completed three worker runs. Unsafe code
  was rejected, and disconnecting the output stream cancelled the in-flight
  request.
- CUDA execution used an Ampere-class GPU, exported device metadata and telemetry,
  and produced a `network.json` artifact containing source coordinates.
- The Release Windows window and viewport were rendered to BMP and reviewed.
  Tabs, Russian labels, timeline state and coordinate-layout graph were visible.
- No FlyLab server or worker process remained after the smoke tests.
- A real BANC v888 DNp32 slice (173 neurons, 662 edges) completed on CPU and
  CUDA with identical `self_evidence`; its API artifacts contained finite
  activity and source coordinates.
- The Windows model catalog loaded the BANC profile and populated its dataset,
  bundle path, neuron indices and numerical defaults. Repeated engine instances
  reused a validated bundle through the worker process cache.

## Scaling smoke

The Release scaling script used 50 steps, fan-out 8, three measured repeats and
one warmup. Times are cached-engine means from this test environment and are not a
cross-machine performance claim.

| Neurons | Edges | CPU mean | CUDA host mean | CUDA elapsed mean |
|---:|---:|---:|---:|---:|
| 1,000 | 8,000 | 0.59 ms | 6.74 ms | 5.19 ms |
| 5,000 | 40,000 | 3.09 ms | 8.52 ms | 6.52 ms |
| 20,000 | 160,000 | 14.87 ms | 16.46 ms | 10.19 ms |

For these small graphs the CPU is faster because CUDA launch, transfer and
result-capture overhead dominates. Larger benchmark fixtures remain the useful
target for GPU scaling work.

## Remaining release risks

1. No packaging or installation test has been run on a separate clean Windows
   client and clean Linux server.
2. The real BANC import is currently a bounded engineering slice. Full-graph
   ingestion, signed neurotransmitter dynamics and scientific validation remain
   open.
3. Repeat/ensemble scheduling and aggregate comparisons are not implemented.
4. Tesla V100 deployment and compatibility testing remain post-release.
