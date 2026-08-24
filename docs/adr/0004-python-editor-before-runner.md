# ADR 0004: Local Python editor before remote execution

## Status

Accepted.

## Decision

The Windows application may browse, edit, atomically save, highlight and parse
local Python files. Syntax validation uses the local interpreter in isolated
mode and calls `ast.parse`; it does not execute the edited program.

Submitting arbitrary Python to Linux remains disabled until a separate runner
defines allowed APIs and enforces filesystem, network, wall-time, memory,
process and GPU limits. Model state continues to live in the C++ core.

## Consequences

- The editor is useful before remote code execution is safe.
- Syntax errors are caught without importing or evaluating user code.
- A future runner can use a narrow experiment API instead of exposing server
  internals.
- Python interpreter availability is a visible local prerequisite for syntax
  checking.

## Superseded

ADR 0010 supersedes the remote-execution portion of this decision. Local
`ast.parse` validation remains in effect; server execution now uses the bounded
planning runner rather than arbitrary Python.
