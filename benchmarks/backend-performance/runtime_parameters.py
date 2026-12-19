"""Measure runtime parameter reads with the Python environment of the LPy build.

Run from the repository root with the LPy build's Python and compiler environment:

    python benchmarks/backend-performance/runtime_parameters.py
"""

import argparse
import statistics
import time

from openalea import lpy


def source(declaration, modules):
    return f"""
{declaration}

module Seed, BenchValue(double value)
Axiom: Seed
production:
Seed:
    for (int i = 0; i < {modules}; ++i) {{
        nproduce BenchValue(0.0)
    }}
BenchValue(value):
    produce BenchValue(value + static_cast<double>(gain))
endlsystem
"""


def check(tree, modules, expected):
    if len(tree) != modules:
        raise RuntimeError(f"Expected {modules} modules, got {len(tree)}")
    for index, module in enumerate(tree):
        if module.name != "BenchValue" or module.args != [expected]:
            raise RuntimeError(f"Unexpected module at index {index}: {module}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--modules", type=int, default=50_000)
    parser.add_argument("--steps", type=int, default=8)
    parser.add_argument("--samples", type=int, default=8)
    args = parser.parse_args()
    if args.modules < 1 or args.steps < 1 or args.samples < 2:
        parser.error("modules and steps must be positive, and samples must be at least two")

    declarations = {
        "global": "double gain = 1.0;",
        "parameter": "LPY_PARAMETER(double, gain, 1.0);",
    }
    models = {}
    seeds = {}
    for name, declaration in declarations.items():
        job = lpy.CppCompilation(source(declaration, args.modules), f"bench_gain_{name}.lcpp")
        job.compile()
        models[name] = job.load()
        seeds[name] = models[name].derive(1)
        check(models[name].derive(seeds[name], args.steps), args.modules, float(args.steps))

    timings = {name: [] for name in models}
    names = tuple(models)
    for sample in range(args.samples):
        order = names if sample % 2 == 0 else names[::-1]
        for name in order:
            start = time.perf_counter_ns()
            result = models[name].derive(seeds[name], args.steps)
            timings[name].append(time.perf_counter_ns() - start)
            del result

    parameter = models["parameter"]
    parameter.setRuntimeParameter("gain", 2.5)
    check(parameter.derive(seeds["parameter"], args.steps), args.modules, 2.5 * args.steps)

    productions = args.modules * args.steps
    print(f"LPy kernel: {lpy.__lpy_kernel__.__file__}")
    print(f"{args.modules:,} modules × {args.steps} steps, {args.samples} samples per variant")
    for name, samples in timings.items():
        values = [elapsed / productions for elapsed in samples]
        print(
            f"{name:9s} {statistics.median(values):.2f} ns/production "
            f"(range {min(values):.2f}–{max(values):.2f}), "
            f"samples [{', '.join(f'{value:.2f}' for value in values)}]"
        )
    deltas = [
        elapsed - baseline
        for elapsed, baseline in zip(timings["parameter"], timings["global"])
    ]
    print(f"Median paired difference: {statistics.median(deltas) / productions:+.2f} ns/production")
    print("Default output equivalence and hot update verified.")


if __name__ == "__main__":
    main()
