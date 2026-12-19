"""Load a compiled L-system with overrides and change growth between steps."""

from pathlib import Path

from openalea.lpy import CppCompilation


def main():
    path = Path(__file__).with_suffix(".lcpp")
    compilation = CppCompilation(path.read_text(encoding="utf-8"), str(path))
    compilation.compile()
    system = compilation.load({"initial_length": 3.0})
    first = system.derive(1)

    system.setRuntimeParameter("growth", 2.0)
    second = system.derive(first, 1, 1)
    print(f"Axiom: {system.axiom}")
    print(f"Step 1: {first}")
    print(f"Step 2: {second}")
    print(f"Parameters: {system.runtimeParameterValues()}")


if __name__ == "__main__":
    main()
