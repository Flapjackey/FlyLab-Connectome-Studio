# ADR 0003: Server-validated controlled experiment pairs

## Status

Accepted.

## Decision

A comparison is represented by two immutable runs with one shared `group_id`
and explicit `control` and `perturbation` roles. The server accepts them through
one API operation only after validating both manifests, their roles, dataset
version and network bundle. Results remain ordinary per-run artifacts; clients
download both summaries and calculate the comparison.

The chosen compute device is recorded as a preference in each manifest. It is
not reported as the active backend until a worker can enforce CUDA execution.

## Consequences

- Each half remains independently auditable with its own events and artifacts.
- Pair identity and scientific provenance survive UI or client replacement.
- The server prevents mismatched datasets or networks from becoming a valid pair.
- Comparison formulas can evolve without changing stored simulation artifacts.
- Enqueue persistence is currently sequential after complete pair validation;
  a later database-backed queue may add a transactional batch operation.
