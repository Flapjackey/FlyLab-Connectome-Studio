# Bounded Python runner

## Boundary

Python is an experiment-planning language in FlyLab. It does not implement the
model, access CUDA objects or mutate C++ state. An accepted script produces one
or more validated `RunManifest` variants; ordinary workers then execute those
manifests through the C++/CUDA `SimulationEngine`.

This runner is deliberately not a general-purpose remote Python shell.

## Script contract

A script contains exactly one entry point:

```python
def experiment(flylab):
    flylab.set_parameter("model.gain", 1.2)
    flylab.log("gain variant")
    flylab.artifact("notes", {"reason": "sensitivity check"})
    flylab.run("gain-1.2")
```

Allowed FlyLab methods:

| Method | Effect | Limit |
|---|---|---:|
| `set_parameter(name, number)` | changes an allow-listed manifest value | six parameter names |
| `run(label)` | snapshots current parameters into a planned run | 32 runs |
| `log(message)` | adds a planning log entry | 64 KiB total |
| `artifact(name, json_value)` | attaches JSON metadata to every planned run | 16 artifacts |

Allowed parameter names are `model.leak`, `model.gain`, `model.steps`,
`model.trace_stride`, `scenario.expected_joint_angle`, and
`scenario.observed_joint_angle`. Model backend, bundle path, dataset provenance,
GPU choice and experiment role remain owned by the validated base manifest.

Small pure built-ins such as `range`, `len`, `min`, `max`, `sum`, `str` and
`print` are available. Imports, classes, lambdas, `open`, arbitrary attribute
access, exception machinery, private names and dynamic calls are rejected by an
AST allow-list before bytecode execution.

An example sweep lives in [`../experiments/python_gain_sweep.py`](../experiments/python_gain_sweep.py).

## Isolation and limits

The C++ parent process starts `/usr/bin/python3 -I -S` through
`unshare -Urn`. The child has a private user/network namespace, runs from
`/tmp`, and receives these default limits:

- 3 seconds wall time and 2 seconds CPU time;
- 256 MiB address space;
- one process, 32 file descriptors;
- 64 KiB source and user stdout;
- 1 MiB total runner response;
- no filesystem or network functions in the language allow-list.

Namespace isolation is enabled by default and remains required by production
callers. Unit tests execute the functional policy checks with isolation
explicitly disabled and then probe the real isolated path separately. On a
restricted CI host that rejects user namespaces, only that probe is reported as
skipped; production behavior is not weakened.

The current filesystem protection is capability-level rather than a private
mount namespace: the script cannot name or call file APIs, but the interpreter
still starts from the server filesystem. Do not weaken the AST policy. A future
deployment may add Bubblewrap/seccomp as another defense layer.

## API and audit

The `bounded-python-v1` unary API and `bounded-python-stream-v1` server stream
accept source plus a standalone base manifest. The stream reports validation,
sandbox execution, stdout chunks and created run IDs. Cancelling or disconnecting
the client terminates the sandbox process before it can enqueue unfinished work.
The server validates every generated manifest before enqueueing any run.
Accepted runs retain:

- `python_script.py`;
- `python_plan.json`;
- `python_stdout.txt` and `python_stderr.txt`;
- `python_<name>.json` for user-declared metadata;
- the ordinary simulation summary, activity and topology artifacts.

Command-line verification:

```bash
./out/build/linux-server-debug/flylab-submit --python \
  experiments/python_gain_sweep.py experiments/python_standalone.json
bash scripts/python_smoke_test.sh
```

The Windows editor uses the streaming RPC on a dedicated Qt worker thread. The
window remains responsive, `print` output appears while the script is running,
and “Cancel execution” propagates through gRPC to the isolated Linux process.
