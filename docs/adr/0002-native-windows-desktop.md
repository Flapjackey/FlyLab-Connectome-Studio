# ADR 0002: Native Windows desktop and Linux compute server

## Status

Accepted.

## Decision

FlyLab's operator GUI is built as a native Windows C++/Qt application. The
server, worker, scientific core and CUDA backend are built for Linux. The two
sides share only the versioned protobuf/gRPC contract.

Separate CMake presets enforce the boundary: `windows-desktop-*` disables
server components and `linux-server-*` disables the desktop. A Windows launcher
may manage a local WSL server for development, but it never launches a Linux
GUI.

## Consequences

- Visual Studio can build and debug the `.exe` directly.
- Production Linux hosts do not require Qt or desktop packages.
- UI code cannot depend on Linux-only implementation details.
- Cross-platform behavior is tested at the API boundary.
