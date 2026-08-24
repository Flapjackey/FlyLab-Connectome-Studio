# ADR 0009: Synthetic fixtures for pre-dataset scaling tests

## Status

Accepted.

## Decision

Before licensed connectome exports are available, FlyLab uses deterministic
ring-lattice bundles to measure parser, trace and numerical backend scaling.
The generator records `scientific_data: false`, a seed, fan-out and generator
identity. Generated large bundles live in temporary or ignored data paths and
are never committed as source data.

CPU and CUDA use the same generated bundle and manifest parameters. Benchmark
results record the actual GPU and bundle checksum. Release builds, warm-up runs
and medians are required for performance conclusions.

## Consequences

- Performance bottlenecks can be found before acquiring the full dataset.
- Results are reproducible without pretending the topology is biological.
- Real connectome degree distributions and memory locality may produce
  different performance and require a fresh baseline.
- The synthetic generator is infrastructure, not a model or scientific fixture.
