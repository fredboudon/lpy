"""Measure common Python and C++ workflows with an installed or staged LPy kernel."""

import argparse
from pathlib import Path
from statistics import median
from time import perf_counter_ns

from openalea import lpy


PYTHON = """\
module PerformanceSeed, PythonValue(value)
Axiom: PerformanceSeed
production:
PerformanceSeed:
    for index in range({modules}):
        nproduce PythonValue(0.0)
PythonValue(value) --> PythonValue(value + 1.0)
endlsystem
"""

CPP = """\
module PerformanceSeed, NativeValue(double value)
Axiom: PerformanceSeed
production:
PerformanceSeed:
    for (int index = 0; index < {modules}; ++index) {{
        nproduce NativeValue(0.0)
    }}
NativeValue(value) --> NativeValue(value + 1.0)
endlsystem
"""


def check_derivation(system, steps, modules):
    seed = system.derive(1)

    def derive():
        return system.derive(seed, steps)

    tree = derive()
    if len(tree) != modules or tree[0].args != [float(steps)] or tree[-1].args != [float(steps)]:
        raise RuntimeError("The benchmark model did not produce the expected tree")
    return derive


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--modules", type=int, default=20_000)
    parser.add_argument("--steps", type=int, default=5)
    parser.add_argument("--samples", type=int, default=9)
    args = parser.parse_args()
    if min(args.modules, args.steps, args.samples) < 1:
        parser.error("modules, steps and samples must be positive")

    python = lpy.Lsystem()
    python.setCode(PYTHON.format(modules=args.modules))
    python_derive = check_derivation(python, args.steps, args.modules)

    cpp = lpy.LsystemCpp()
    cpp.setCode(CPP.format(modules=args.modules))
    cpp_derive = check_derivation(cpp, args.steps, args.modules)

    example = Path(__file__).resolve().parents[2] / "share/examples/lcpp/branching.lcpp"
    source = example.read_text(encoding="utf-8")
    prepared = lpy.CppCompilation(source, str(example))
    prepared.compile()
    render_model = prepared.load()
    branching = render_model.derive()

    def render():
        return render_model.sceneInterpretation(branching)

    candidate = lpy.CppCompilation(source, str(example))

    def revalidate():
        return prepared.isCurrent(candidate)

    if len(render()) != 63 or not revalidate():
        raise RuntimeError("The branching example or compilation cache yielded an unexpected result")

    operations = {
        "Python derive": python_derive,
        "C++ derive": cpp_derive,
        "Cached C++ input check": revalidate,
        "Load C++ artifact": prepared.load,
        "Interpret 63 shapes": render,
    }
    timings = {name: [] for name in operations}
    ordered = list(operations)
    for sample in range(args.samples):
        for name in ordered if sample % 2 == 0 else reversed(ordered):
            start = perf_counter_ns()
            result = operations[name]()
            elapsed = (perf_counter_ns() - start) / 1e6
            if operations[name] is revalidate and not result:
                raise RuntimeError("The cached model became invalid during measurement")
            timings[name].append(elapsed)
            del result

    print(f"{args.modules:,} modules × {args.steps} steps, {args.samples} samples")
    for name, samples in timings.items():
        print(f"{name:24s} {median(samples):9.3f} ms [{min(samples):.3f}–{max(samples):.3f}]")


if __name__ == "__main__":
    main()
