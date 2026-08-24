# ADR 0008: Consumer GPU is the release CUDA gate

## Status

Accepted. This supersedes only the V100 release-gate requirement in ADR 0007;
the correctness-first CUDA design remains unchanged.

## Decision

FlyLab 0.1 is developed and verified on an ordinary Ampere-class NVIDIA GPU.
Release checks must work on an ordinary supported NVIDIA GPU and must not
require access to Tesla V100. V100 remains a target architecture (`sm_70`) in
the build, but physical-server installation and compatibility testing happen
after the local release.

Tests validate the selected device and compute capability from runtime metadata
instead of matching the product name. Optimization decisions use measurements
from the available consumer GPU until the server is deployed.

## Consequences

- Slow server migration does not block the Windows/client and local CUDA work.
- Release evidence is reproducible on the existing development computer.
- V100-specific performance and operational behavior remain unverified at 0.1.
- Keeping `sm_70` in the binary reduces later porting risk but is not proof of
  successful execution on V100.
