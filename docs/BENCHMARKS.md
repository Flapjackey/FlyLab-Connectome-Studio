# Performance baselines

## Method

Performance fixtures are deterministic synthetic graphs generated only to test
software scaling. They are not connectome data and must never be used as
scientific evidence. Each generated metadata file contains
`scientific_data: false`.

The baseline command uses the CUDA Release build, fan-out 8, 50 activity steps,
one warm-up and three measured repetitions. The warm-up fills the per-engine
validated bundle cache; measured repetitions do not parse the CSV bundle again:

```bash
cmake --preset linux-cuda-release
cmake --build --preset linux-cuda-release
bash scripts/scaling_benchmark.sh
```

Pass explicit neuron counts to extend the sweep:

```bash
bash scripts/scaling_benchmark.sh 50000 100000
```

Set the trace sampling interval independently from simulation steps:

```bash
FLYLAB_BENCHMARK_TRACE_STRIDE=10 bash scripts/scaling_benchmark.sh 20000 50000 100000
```

The script writes generated bundles, inspection reports and raw CPU/CUDA JSON
results to a new `/tmp/flylab-scaling.*` directory. Runtime artifacts are not
committed to Git.

## Ampere development baseline — 2026-08-24

Environment: CUDA 12.9, Release build, WSL, NVIDIA Ampere (`sm_86`). Times are
median end-to-end engine times and include CSV bundle parsing plus full trace
capture.

| Neurons | Edges | CPU ms | CUDA ms | CPU/CUDA | CUDA device ms |
|---:|---:|---:|---:|---:|---:|
| 1,000 | 8,000 | 3.41 | 9.29 | 0.37× | 6.41 |
| 5,000 | 40,000 | 17.47 | 21.66 | 0.81× | 5.54 |
| 20,000 | 160,000 | 72.00 | 71.92 | 1.00× | 7.17 |
| 50,000 | 400,000 | 222.19 | 180.43 | 1.23× | 12.79 |
| 100,000 | 800,000 | 390.42 | 347.40 | 1.12× | 18.07 |

The first observed end-to-end crossover is around 20,000 neurons for this
specific topology and trace policy. CUDA wins at larger sizes, but its advantage
is masked by repeated text parsing and device-to-host capture of every activity
step. The lower speedup at 100,000 neurons confirms that the next optimization
target is data/trace handling rather than arithmetic kernels alone.

These numbers are a reproducible engineering baseline, not a promise for real
connectome topology. Repeat the same sweep after every storage, trace or kernel
change and compare raw JSON rather than a single best run.

## Cached and sampled baseline — 2026-08-24

The following sweep uses the same test environment, graph generator and 50 simulation
steps, but records every tenth step. Five frames are retained and the final
model step is always included. Times cover a cached engine run after warm-up.

| Neurons | Edges | CPU ms | CUDA ms | CPU/CUDA | CUDA device ms |
|---:|---:|---:|---:|---:|---:|
| 20,000 | 160,000 | 12.27 | 6.13 | 2.00× | 1.83 |
| 50,000 | 400,000 | 31.12 | 12.79 | 2.43× | 3.97 |
| 100,000 | 800,000 | 77.72 | 22.10 | 3.52× | 5.05 |

Compared with the original full-trace end-to-end baseline, this separates graph
validation/loading from repeated execution and removes 45 unnecessary full-state
device-to-host copies. It does not hide simulation work: all 50 mathematical
steps still execute on both backends.

## Real BANC v888 engineering slice — 2026-08-24

The DNp32 one-hop import contains 173 neurons and 662 directed edges after the
proofreading, coordinate and five-synapse filters. Its canonical checksum is
`334766b5cde1e3c9`. A repeated import with identical options produced the same
checksum.

The 50-step engineering model completed on CPU and Ampere-class CUDA with the
same final `self_evidence` value (`0.03817604261356175`). The CUDA run reported
about 1.72 ms of device execution and about 2.59 ms host median time. At this
size the result is a correctness and integration check, not a GPU performance
claim. The end-to-end API smoke also verified finite activity, source
coordinates, downloaded artifacts and actual `cuda:0` execution.
