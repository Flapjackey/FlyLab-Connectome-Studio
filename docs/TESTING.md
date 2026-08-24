# Testing and quality gates

## Test layers

| Layer | Scope | Command |
|---|---|---|
| Linux unit | core, manifests, stores, importer, telemetry parser | `ctest --preset linux-server-debug` |
| Process smoke | gRPC, server, worker, pair validation, artifacts | `bash scripts/smoke_test.sh` |
| Windows unit/UI contract | logging, widgets, localization, Python syntax, timeline and viewport render | `ctest --preset windows-desktop-debug` |
| Visual review | deterministic viewport image | set `FLYLAB_TEST_SCREENSHOT` to a `.bmp` path before Windows `ctest` |
| Full-window visual review | native shell including timeline controls | set `FLYLAB_TEST_WINDOW_SCREENSHOT` to a `.bmp` path |
| GPU parity | full CPU/CUDA activity trace and actual device metadata | `ctest --preset linux-cuda-debug` |
| GPU process smoke | gRPC selection, worker CUDA execution and summary metadata | `bash scripts/cuda_smoke_test.sh` |
| Benchmark baseline | repeatable CPU/CUDA engine timing for one manifest | `flylab-benchmark <manifest> ...` |
| Scaling sweep | deterministic Release graphs across several sizes | `bash scripts/scaling_benchmark.sh` |
| Bounded Python | AST policy, OS limits, RPC enqueue and audit artifacts | `bash scripts/python_smoke_test.sh` |
| Local BANC vertical slice | Feather provenance, real graph, CUDA and artifacts | `bash scripts/banc_smoke_test.sh` |

## Required gate before handoff

1. Format changed C++ files with `clang-format`.
2. Build with warnings as errors through the relevant preset.
3. Run every affected unit-test preset.
4. Run the process smoke test for protocol, worker or artifact changes.
5. Review a screenshot for layout/localization changes.
6. Run `scripts/check_translations.ps1` after changing visible UI text.
7. Run `scripts/check_repository.ps1`; it also validates internal documentation links.
8. Stop test server and worker processes.
9. Keep generated output under ignored runtime/build directories.

## CUDA gate

```bash
cmake --preset linux-cuda-debug
cmake --build --preset linux-cuda-debug
ctest --preset linux-cuda-debug --output-on-failure
bash scripts/cuda_smoke_test.sh
```

## Python runner gate

```bash
ctest --preset linux-server-debug --output-on-failure
bash scripts/python_smoke_test.sh
```

The unit test must reject imports, file calls and executable default expressions,
and must prove the wall-time kill path. The process smoke test must verify three
completed worker runs, audit artifacts and rejection without enqueueing.

CUDA tests validate the actual device through summary metadata and must not
hard-code a particular consumer GPU model. Tesla V100 verification remains a
separate deployment compatibility check.

Tests must use temporary directories. They must not leave run artifacts or
desktop log sessions in the repository root.

All assert-based test targets are compiled with `NDEBUG` undefined, including
Release presets. Production targets keep their normal Release flags. Do not put
observable test actions inside an assertion unless the target is registered
through `flylab_enable_test_assertions` in the root CMake file.

The Qt test environment has no optional PNG image plugin. Use BMP for automated
render evidence; PNG save failure is an environment limitation, not a renderer
failure.
