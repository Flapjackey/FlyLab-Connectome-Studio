# ADR 0010: Python produces bounded experiment plans

## Status

Accepted.

## Decision

Server-side Python is restricted to an AST allow-listed experiment API. It
produces parameterized standalone run manifests; it never receives C++ model,
filesystem, network or CUDA objects. The C++ server validates the base manifest,
applies only six numerical parameter paths, validates every result and then
enqueues ordinary worker runs.

The runner uses a separate Linux process, private user/network namespace and
resource limits. Submitted source, plan, output and declared metadata are stored
with each run for audit.

## Consequences

- Python improves experiment ergonomics without becoming a second model core.
- Existing queue, cancellation, CUDA selection and artifact behavior are reused.
- General Python packages and arbitrary remote code are intentionally unsupported.
- Synchronous bounded output is implemented first; streaming is a compatible
  later protocol addition.
- The language allow-list and OS isolation tests are security-critical gates.
