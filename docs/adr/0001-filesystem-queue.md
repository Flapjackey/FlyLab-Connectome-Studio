# ADR 0001: filesystem queue for the first worker boundary

**Status:** accepted

## Decision

The API server persists each run directory. A standalone worker polls runs with
status `queued` and executes them in a separate operating-system process.

## Why

This keeps manifests, queue state and logs inspectable without another service.
It is appropriate for one local machine and one V100 server while the model is
changing quickly.

## Consequences

Worker crashes are isolated from the API server. Workers claim jobs atomically
by creating an auditable `claim/` directory; a crash leaves the run in `running`
for an explicit recovery action instead of risking a duplicate experiment. A
later queue adapter may use a database or broker without changing `core`
interfaces.
