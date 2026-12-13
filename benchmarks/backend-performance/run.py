"""Measure LPy builds in isolated processes and check model outputs before comparing."""
import argparse
import gc
import hashlib
import json
import os
from pathlib import Path
import random
import statistics
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
SEED = 49675
EXAMPLES = (
    "apicaldominancy", "dynamicprofile", "ex_lsys_markov", "ex_lsystem1",
    "ex_lsystem2", "ex_lsystem3", "ex_lsystem4", "ex_lsystem5", "ex_lsystem5b",
    "ex_lsystem6", "ex_lsystem7", "ex_pglsymbol", "ex_vonkoch", "sweepwithpyfunction",
)
TESTS = (
    "diese_bug", "fibonacci", "test_axial_matching", "test_axial_msmatch",
    "test_group", "test_kwd", "test_kwd2", "test_matching_future", "test_msmatch",
    "test_multiline_produce", "test_nproduce", "test_perf", "test_selection", "test_simple_matching",
    "extension/alias", "lpytest/test_complex_match", "lpytest/test_inheritance",
    "lpytest/test_ms_flow", "lpytest/test_newleftcontext", "lpytest/test_newrightcontext",
    "lpytest/test_recursiveinterpretation", "lpytest/test_repexp", "lpytest/test_scalars",
)
PORTS = {
    "share/examples/ex_lsystem2.lpy": "ex_lsystem2",
    "share/examples/ex_lsystem3.lpy": "ex_lsystem3",
    "share/examples/ex_vonkoch.lpy": "ex_vonkoch",
    "test/extension/alias.lpy": "test_alias",
    "test/lpytest/test_recursiveinterpretation.lpy": "test_recursiveinterpretation",
    "benchmarks/backend-performance/models/ex_lsystem5-40.lpy": "ex_lsystem5-40",
    "benchmarks/backend-performance/models/test_perf.lpy": "test_perf",
    "benchmarks/backend-performance/models/branching.lpy": REPO / "share/examples/lcpp/branching.lcpp",
}


def normalized(value):
    if type(value) is float:
        return ["float", format(value, ".12g")]
    if type(value) in (str, bool, int, type(None)):
        return value
    if isinstance(value, (tuple, list)):
        return [normalized(item) for item in value]
    if isinstance(value, dict):
        return {key: normalized(item) for key, item in value.items()}
    raise TypeError(type(value).__name__)


def fingerprint(tree):
    structure = hashlib.sha256()
    values = hashlib.sha256()
    unsupported = set()
    for module in tree:
        structure.update(json.dumps((module.name, len(module)), ensure_ascii=True).encode())
        try:
            values.update(json.dumps(normalized(list(module.args)), sort_keys=True).encode())
        except TypeError as error:
            unsupported.add(str(error))
    return {
        "modules": len(tree), "structure": structure.hexdigest(),
        "values": None if unsupported else values.hexdigest(), "unsupported": sorted(unsupported),
    }


def samples(action, *, compile_model=False):
    rounds = 3 if compile_model else 7
    batch = 1
    if not compile_model:
        t0 = time.perf_counter_ns()
        action()
        duration = max(time.perf_counter_ns() - t0, 1)
        batch = min(512, max(1, 15_000_000 // duration))
    timings_ms = []
    for _ in range(rounds):
        random.seed(SEED)
        gc.collect()
        t0 = time.perf_counter_ns()
        for _ in range(batch):
            action()
        timings_ms.append((time.perf_counter_ns() - t0) / batch / 1e6)
    return {"median_ms": statistics.median(timings_ms), "batch": batch, "samples_ms": timings_ms}


def measure(path, iterations, measure_scene):
    from openalea import lpy

    cpp = path.suffix == ".lcpp"
    factory = lpy.LsystemCpp if cpp else lpy.Lsystem
    os.chdir(path.parent)
    record = {"extension": lpy.__lpy_kernel__.__file__}

    def load():
        return factory(str(path))

    try:
        system = load()
        record["iterations"] = system.derivationLength if iterations is None else iterations
        record["load"] = samples(load, compile_model=cpp)
    except Exception as error:
        return {**record, "error": f"load: {type(error).__name__}: {error}"}
    for phase in ("derive", "interpret"):
        try:
            random.seed(SEED)
            if phase == "derive":
                def action():
                    return system.derive() if iterations is None else system.derive(iterations)

                derived = action()
                record["derived"] = fingerprint(derived)
            else:
                def action():
                    return system.interpret(derived)

                record["interpreted"] = fingerprint(action())
            record[phase] = samples(action)
        except Exception as error:
            record[f"{phase}_error"] = f"{type(error).__name__}: {error}"
            if phase == "derive":
                return record
    if measure_scene:
        try:
            from openalea.plantgl.all import BoundingBox

            def scene():
                return system.sceneInterpretation(derived)

            bounds = [BoundingBox(shape.geometry) for shape in scene()]
            record["scene_bounds"] = [
                [*box.lowerLeftCorner, *box.upperRightCorner] for box in bounds
            ]
            record["scene"] = samples(scene)
        except Exception as error:
            record["scene_error"] = f"{type(error).__name__}: {error}"
    return record


def worker(path, output, iterations, measure_scene):
    # Flush the result even when a legacy model has problematic shutdown hooks.
    try:
        result = measure(path, iterations, measure_scene)
    except Exception as error:
        result = {"error": f"{type(error).__name__}: {error}"}
    output.write_text(json.dumps(result), encoding="utf-8")


def run_case(edition, path, envdir, timeout, iterations, measure_scene=False):
    with tempfile.TemporaryDirectory() as tmp:
        result = Path(tmp) / "result.json"
        env = {
            **os.environ,
            "PYTHONPATH": str(envdir / f"python-{edition}"),
            "DYLD_LIBRARY_PATH": str(envdir / f"build-{edition}" / "src/cpp"),
            "QT_QPA_PLATFORM": "offscreen",
            "PYTHONHASHSEED": "0",
        }
        try:
            with tempfile.TemporaryFile() as logs:
                command = [sys.executable, __file__, "--worker", path, str(result)]
                if iterations is not None:
                    command.extend(("--iterations", str(iterations)))
                if measure_scene:
                    command.append("--scene")
                process = subprocess.run(
                    command,
                    env=env, stdout=logs, stderr=logs, timeout=timeout, check=False,
                )
                logs.seek(0, os.SEEK_END)
                logs.seek(max(0, logs.tell() - 1500))
                tail = logs.read().decode(errors="replace").strip()
        except subprocess.TimeoutExpired:
            return {"error": f"Timeout (> {timeout} s)"}
        if not result.exists():
            return {"error": f"Process exited {process.returncode}", "log_tail": tail}
        record = json.loads(result.read_text())
        if process.returncode:
            record["process_exit"] = process.returncode
            record["log_tail"] = tail
        return record


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--envdir", type=Path, help="Contains build-{baseline,current} and python-{baseline,current}")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--timeout", type=int, default=25)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--python-only", action="store_true")
    modes.add_argument("--current-only", action="store_true", help="Compare the two backends of the current build")
    modes.add_argument("--cpp-only", action="store_true", help="Measure the C++ backend of the current build")
    parser.add_argument("--ports-only", action="store_true")
    parser.add_argument("--model", action="append", help="Repository-relative LPy source to benchmark")
    parser.add_argument("--iterations", type=int, help="Override the model's default derivation length")
    parser.add_argument("--scene", action="store_true", help="Measure PlantGL scene construction and record geometry bounds")
    parser.add_argument("--worker", nargs=2, type=Path, metavar=("MODEL", "RESULT"), help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.worker:
        worker(*args.worker, args.iterations, args.scene)
        return
    if not (args.output and args.envdir):
        parser.error("--envdir and --output are required")
    corpus = [
        *(f"share/examples/{name}.lpy" for name in EXAMPLES),
        *(f"test/{name}.lpy" for name in TESTS),
        "benchmarks/backend-performance/models/ex_lsystem5-40.lpy",
        "benchmarks/backend-performance/models/test_perf.lpy",
    ]
    if args.ports_only:
        corpus = list(PORTS)
    if args.model:
        corpus = args.model
    results = {}
    for index, name in enumerate(corpus):
        modes = ["baseline", "current"] if index % 2 == 0 else ["current", "baseline"]
        if not args.python_only and name in PORTS:
            modes.append("cpp")
        if args.current_only:
            modes.remove("baseline")
            if index % 2:
                modes.reverse()
        if args.cpp_only:
            if name not in PORTS:
                parser.error(f"no C++ port for {name}")
            modes = ["cpp"]
        results[name] = record = {}
        for mode in modes:
            path = REPO / name
            if mode == "cpp":
                port = PORTS[name]
                path = port if isinstance(port, Path) else HERE / "models" / (port + ".lcpp")
            record[mode] = run_case(
                "current" if mode == "cpp" else mode, str(path), args.envdir, args.timeout, args.iterations, args.scene,
            )
            outcome = record[mode]
            status = next((outcome[key] for key in ("error", "derive_error", "interpret_error", "scene_error")
                           if key in outcome), "ok")
            print(name, mode, status, flush=True)
            args.output.write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
