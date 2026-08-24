# CUDA development environment

## Version decision

FlyLab pins CUDA Toolkit 12.9 for release 0.1. The supported build covers
Ampere compute capability 8.6 (`sm_86`) and Volta compute capability 7.0
(`sm_70`). CUDA 13 removed offline compilation and library
support for Volta, so it cannot be the common development/server toolchain.

The build will target both architectures:

```text
CMAKE_CUDA_ARCHITECTURES=70;86
```

## WSL installation

The Windows NVIDIA driver is already visible inside Ubuntu through WSL. Never
install a Linux NVIDIA display driver in this environment. Install only the
pinned toolkit from NVIDIA's WSL repository:

Run `bash scripts/install_cuda_toolkit.sh` from the repository root.

The script asks for `sudo`, installs `cuda-toolkit-12-9`, verifies `nvcc` and
prints the visible GPU. It deliberately does not install the `cuda`,
`cuda-12-9` or `cuda-drivers` package families.

After installation, reopen Ubuntu and verify:

```bash
/usr/local/cuda-12.9/bin/nvcc --version
nvidia-smi --query-gpu=name,compute_cap,driver_version,memory.total --format=csv
```

## Implemented reference backend

`rate/cuda` is opt-in and implements the same `SimulationEngine` contract as
`rate/cpu`. The correctness-first kernel uses double precision, one
edge-parallel accumulation kernel and copies each activity step back to the host
for the existing trace/artifact contract. It is functional, but is not yet the
final high-throughput sparse implementation.

```bash
cmake --preset linux-cuda-debug
cmake --build --preset linux-cuda-debug
ctest --preset linux-cuda-debug --output-on-failure
bash scripts/cuda_smoke_test.sh
```

The presets compile for `sm_70;sm_86`. A CUDA manifest uses
`model.backend = "cuda"` and a device ID `cuda:N`. Empty device ID means
`cuda:0`; invalid or unavailable IDs fail the run without CPU fallback.

Every CUDA summary records requested and actual device, name, UUID, compute
capability, CUDA runtime and elapsed CUDA time under `execution`. The parity
test compares every activity value with the CPU reference at tolerance `1e-9`.

The current verification matrix includes a consumer Ampere GPU. Exact versions
and results belong in [`RELEASE_TEST_REPORT.md`](RELEASE_TEST_REPORT.md), not in
installation instructions. Tesla V100 (`sm_70`) testing remains a separate
deployment compatibility check.

## Next CUDA work

1. Benchmark realistic graphs on a supported GPU and establish CPU/GPU baselines.
2. Replace per-step host copies with configurable trace sampling.
3. Benchmark sparse layouts, batching and ensembles before optimizing.
4. Add explicit out-of-memory, worker-crash and cancellation fault tests.
5. After release, repeat compatibility checks on the physical V100 server.

## Baseline measurements

Use one manifest to compare the same graph and numerical parameters:

```bash
flylab-benchmark experiments/self_vs_external.json --backend cpu --repeats 5 --warmup 1
flylab-benchmark experiments/self_vs_external.json --backend cuda --device cuda:0 --repeats 5 --warmup 1
```

The JSON result records the backend, actual device, bundle checksum,
wall-time minimum/median/mean and CUDA elapsed time when available. Wall time
includes bundle loading and trace capture, so it measures the worker-engine path
rather than an isolated kernel.

On the 5-neuron infrastructure bundle, the 2026-08-24 baseline was about
10.5 ms CPU and 18.1 ms CUDA end-to-end. This expected overhead comes from tiny
kernels and 50 device-to-host trace copies. Real subgraphs must establish the
optimization baseline.

The first Release scaling sweep found an end-to-end CPU/CUDA crossover near
20,000 synthetic neurons with fan-out 8. See [`BENCHMARKS.md`](BENCHMARKS.md)
for the full table, method and limitations.
