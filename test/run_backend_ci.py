"""Build and validate LPy against the dependencies in the active Conda environment."""

import argparse
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from cembedding.test_cembedding import stage_python_package


ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("backend", choices=("native", "python"))
    parser.add_argument("--build-dir", type=Path)
    args = parser.parse_args()
    build = (args.build_dir or ROOT / "build" / f"ci-{args.backend}").resolve()
    prefix = Path(os.environ["CONDA_PREFIX"])
    dependency_prefixes = [prefix, prefix / "Library"] if os.name == "nt" else [prefix]
    env = os.environ.copy()
    env.setdefault("QT_QPA_PLATFORM", "offscreen")
    env.setdefault("CXX", "cl" if os.name == "nt" else "c++")

    def run(*command, test_env=env):
        subprocess.run(command, cwd=ROOT, env=test_env, check=True)

    def configure(source, directory, prefixes, *options):
        run("cmake", "-S", source, "-B", directory, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
            "-DCMAKE_PREFIX_PATH=" + ";".join(str(path) for path in prefixes), *options)

    python_enabled = args.backend == "python"
    configure(ROOT, build, dependency_prefixes, "-DBUILD_TESTING=ON",
              f"-DLPY_BUILD_PYTHON={'ON' if python_enabled else 'OFF'}",
              *(["-DPython3_EXECUTABLE=" + sys.executable] if python_enabled else []))
    run("cmake", "--build", build)
    run("ctest", "--test-dir", build, "--output-on-failure", "--no-tests=error")

    with TemporaryDirectory(prefix="lpy-ci-") as directory:
        staging = Path(directory)
        if python_enabled:
            suffix = ".pyd" if os.name == "nt" else ".so"
            kernel = build / "src" / "wrapper" / ("__lpy_kernel__" + suffix)
            test_env = stage_python_package(kernel, staging, build / "src" / "cpp", env)
            test_env["LPY_TEST_BUILD_DIR"] = str(build)
            # The legacy GUI smoke tests require interactive window and viewer setup.
            run(sys.executable, "-m", "pytest", "-q", "test", "--ignore=test/test_ui.py", test_env=test_env)
        else:
            sdk = staging / "sdk"
            run("cmake", "--install", build, "--prefix", sdk)
            consumers = {
                "example": sdk / "share" / "lpy" / "examples" / "lcpp" / "embed",
                "minimal-backend": ROOT / "test" / "core" / "minimal_backend",
            }
            for name, source in consumers.items():
                directory = staging / name
                configure(source, directory, [sdk, *dependency_prefixes])
                run("cmake", "--build", directory)
                run("ctest", "--test-dir", directory, "--output-on-failure", "--no-tests=error")


if __name__ == "__main__":
    main()
