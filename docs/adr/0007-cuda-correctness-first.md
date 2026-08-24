# ADR 0007: Correctness-first CUDA backend

## Status

Accepted.

## Decision

The first `rate/cuda` backend implements the existing `SimulationEngine`
contract in a separate opt-in CUDA target. It uses double precision, supports
both `sm_70` and `sm_86`, enforces `cuda:N` selection and keeps `rate/cpu` as
the numerical reference. The complete activity trace is copied to the host at
each step until a versioned trace-sampling contract exists.

A device is advertised for execution only by a CUDA-enabled server build.
Completed artifacts record the actual device identity and CUDA runtime. CUDA
errors fail the run and never trigger an implicit CPU fallback.

## Consequences

- CPU-only builds remain independent of the CUDA toolkit.
- Numerical parity and observability exist before performance optimization.
- The current implementation has avoidable synchronization and transfer cost.
- Sparse layouts, batching and reduced trace capture require benchmarks and a
  later compatible extension rather than hidden changes to result semantics.
- Consumer Ampere validation does not prove compatibility with Tesla V100.
