# ADR 0006: Code-native network viewport before a full 3D engine

## Status

Accepted.

## Decision

The first object visualization uses a custom Qt widget with a small perspective
projection, depth ordering and direct mouse interaction. It introduces no new
rendering dependency and establishes the UI contracts for rotation, zoom,
neuron inspection and animated traces.

The initial topology is deterministic demonstration data and is labelled as
such in the viewport. Real scientific display requires a validated subgraph,
the run's neuron mapping and recorded activity. A later renderer may replace
the projection implementation without changing those data contracts.

## Consequences

- The interaction design can be tested before CUDA or large graph rendering.
- Widget rendering has a deterministic image-content smoke test.
- The demonstration scene cannot be presented as an experiment result.
- A GPU scene engine is selected only after real graph sizes and frame-time
  measurements justify it.
