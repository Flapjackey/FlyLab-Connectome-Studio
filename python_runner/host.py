"""Restricted Python host for FlyLab experiment planning.

This file is infrastructure, not a user module. The C++ parent starts it with
python -I -S inside a private Linux network/user namespace and applies rlimits.
"""

import ast
import contextlib
import io
import json
import math
import sys


MAX_AST_NODES = 2_000
MAX_RUNS = 32
MAX_ARTIFACTS = 16
MAX_TEXT = 64 * 1024
ALLOWED_METHODS = {"set_parameter", "run", "log", "artifact"}
ALLOWED_CALLS = {
    "abs": abs,
    "bool": bool,
    "enumerate": enumerate,
    "float": float,
    "int": int,
    "len": len,
    "max": max,
    "min": min,
    "print": print,
    "range": range,
    "round": round,
    "str": str,
    "sum": sum,
    "zip": zip,
}
ALLOWED_PARAMETERS = {
    "model.leak",
    "model.gain",
    "model.steps",
    "model.trace_stride",
    "scenario.expected_joint_angle",
    "scenario.observed_joint_angle",
}
DENIED_NODES = (
    ast.AsyncFor,
    ast.AsyncFunctionDef,
    ast.Await,
    ast.ClassDef,
    ast.Delete,
    ast.Global,
    ast.Import,
    ast.ImportFrom,
    ast.Lambda,
    ast.Nonlocal,
    ast.Raise,
    ast.Try,
    ast.While,
    ast.With,
    ast.Yield,
    ast.YieldFrom,
)


class PolicyError(ValueError):
    pass


class StreamingText(io.TextIOBase):
    def __init__(self):
        self.size = 0

    def write(self, value):
        if not isinstance(value, str):
            value = str(value)
        encoded_size = len(value.encode("utf-8"))
        if self.size + encoded_size > MAX_TEXT:
            raise PolicyError("stdout exceeds 64 KiB")
        self.size += encoded_size
        if value:
            respond({"event": "stdout", "text": value})
        return len(value)

    def flush(self):
        sys.__stdout__.flush()


def validate_source(source):
    if not isinstance(source, str) or not source or len(source.encode("utf-8")) > MAX_TEXT:
        raise PolicyError("source must contain 1..65536 UTF-8 bytes")
    tree = ast.parse(source, filename="<FlyLab server script>", mode="exec")
    if len(list(ast.walk(tree))) > MAX_AST_NODES:
        raise PolicyError("script exceeds 2000 AST nodes")
    if len(tree.body) != 1 or not isinstance(tree.body[0], ast.FunctionDef):
        raise PolicyError("script must contain only def experiment(flylab)")
    function = tree.body[0]
    if (
        function.name != "experiment"
        or len(function.args.args) != 1
        or function.args.args[0].arg != "flylab"
        or function.args.vararg
        or function.args.kwarg
        or function.args.kwonlyargs
        or function.args.defaults
        or function.args.kw_defaults
        or function.decorator_list
        or function.returns is not None
        or function.args.args[0].annotation is not None
    ):
        raise PolicyError("entry point must be exactly def experiment(flylab)")

    for node in ast.walk(tree):
        if isinstance(node, DENIED_NODES):
            raise PolicyError(f"{type(node).__name__} is not allowed")
        if isinstance(node, ast.Name) and node.id.startswith("_"):
            raise PolicyError("private names are not allowed")
        if isinstance(node, ast.Attribute):
            if (
                not isinstance(node.value, ast.Name)
                or node.value.id != "flylab"
                or node.attr not in ALLOWED_METHODS
            ):
                raise PolicyError("only allow-listed flylab methods may be accessed")
        if isinstance(node, ast.Call):
            allowed = False
            if isinstance(node.func, ast.Name):
                allowed = node.func.id in ALLOWED_CALLS
            elif isinstance(node.func, ast.Attribute):
                allowed = (
                    isinstance(node.func.value, ast.Name)
                    and node.func.value.id == "flylab"
                    and node.func.attr in ALLOWED_METHODS
                )
            if not allowed or any(keyword.arg is None for keyword in node.keywords):
                raise PolicyError("call is outside the FlyLab allow-list")
    return tree


def json_value(value, field):
    try:
        encoded = json.dumps(value, ensure_ascii=False, allow_nan=False)
    except (TypeError, ValueError) as error:
        raise PolicyError(f"{field} must be finite JSON data") from error
    if len(encoded.encode("utf-8")) > MAX_TEXT:
        raise PolicyError(f"{field} exceeds 64 KiB")
    return value


class ExperimentApi:
    def __init__(self):
        self.parameters = {}
        self.runs = []
        self.logs = []
        self.artifacts = {}

    def set_parameter(self, name, value):
        if name not in ALLOWED_PARAMETERS:
            raise PolicyError(f"parameter is not allowed: {name}")
        if isinstance(value, float) and not math.isfinite(value):
            raise PolicyError("parameter value must be finite")
        if not isinstance(value, (int, float)) or isinstance(value, bool):
            raise PolicyError("parameter value must be numeric")
        if name in {"model.steps", "model.trace_stride"} and (
            not isinstance(value, int) or value <= 0
        ):
            raise PolicyError(f"{name} must be a positive integer")
        if name == "model.leak" and not 0.0 < value <= 1.0:
            raise PolicyError("model.leak must be in (0, 1]")
        self.parameters[name] = value

    def run(self, label):
        if not isinstance(label, str) or not label or len(label) > 80:
            raise PolicyError("run label must contain 1..80 characters")
        if len(self.runs) >= MAX_RUNS:
            raise PolicyError("script exceeds 32 planned runs")
        self.runs.append({"label": label, "parameters": dict(self.parameters)})

    def log(self, message):
        text = str(message)
        if len(text.encode("utf-8")) > 4096:
            raise PolicyError("log message exceeds 4 KiB")
        if sum(len(value.encode("utf-8")) for value in self.logs) + len(text.encode("utf-8")) > MAX_TEXT:
            raise PolicyError("log output exceeds 64 KiB")
        self.logs.append(text)

    def artifact(self, name, value):
        if (
            not isinstance(name, str)
            or not name
            or len(name) > 64
            or not all(character.isalnum() or character in "._-" for character in name)
        ):
            raise PolicyError("artifact name is invalid")
        if len(self.artifacts) >= MAX_ARTIFACTS and name not in self.artifacts:
            raise PolicyError("script exceeds 16 artifacts")
        self.artifacts[name] = json_value(value, "artifact")

    def plan(self):
        if not self.runs:
            raise PolicyError("script must call flylab.run(label) at least once")
        return {"runs": self.runs, "logs": self.logs, "artifacts": self.artifacts}


def respond(value):
    sys.__stdout__.write(json.dumps(value, ensure_ascii=False, allow_nan=False) + "\n")
    sys.__stdout__.flush()


def main():
    try:
        request = json.load(sys.stdin)
        source = request.get("source")
        tree = validate_source(source)
        namespace = {"__builtins__": ALLOWED_CALLS}
        compiled = compile(tree, "<FlyLab server script>", "exec", dont_inherit=True, optimize=2)
        exec(compiled, namespace, namespace)
        api = ExperimentApi()
        with contextlib.redirect_stdout(StreamingText()):
            namespace["experiment"](api)
        respond({"event": "result", "status": "completed", "stderr": "", "plan": api.plan()})
    except SyntaxError as error:
        respond({"event": "result", "status": "rejected", "stderr": f"line {error.lineno or 0}: {error.msg}", "plan": {}})
    except Exception as error:
        respond({"event": "result", "status": "rejected", "stderr": str(error), "plan": {}})


if __name__ == "__main__":
    main()
