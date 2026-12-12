import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


MODEL = Path(__file__).resolve().parents[1] / "fibonacci.lpy"
ROOT = MODEL.parents[1]
EXPECTED = "'+(90);(3)I(6765)I(4181)I(2584)I(1597)I(987)I(610)I(377)I(233)I(144)I(89)I(55)I(34)I(21)I(13)I(8)I(5)I(3)I(2)I(1)I(1)'"


def stage_python_package(kernel, staging, library_dir, base_env=os.environ):
    package = staging / "openalea" / "lpy"
    shutil.copytree(
        ROOT / "src" / "openalea" / "lpy", package,
        ignore=shutil.ignore_patterns("__pycache__", "__lpy_kernel__.*"),
    )
    shutil.copyfile(kernel, package / kernel.name)

    # Editable installs can preload the namespace from a different checkout.
    startup = [
        "from pathlib import Path",
        "import openalea",
        "openalea.__path__ = [str(Path(__file__).parent / 'openalea'), *openalea.__path__]",
    ]
    env = base_env.copy()
    env["PYTHONPATH"] = os.pathsep.join(filter(None, (str(staging), env.get("PYTHONPATH"))))
    if os.name == "nt":
        dll_dirs = [library_dir]
        if env.get("CONDA_PREFIX"):
            dll_dirs.append(Path(env["CONDA_PREFIX"]) / "Library" / "bin")
        paths = [str(path) for path in dll_dirs if path.is_dir()]
        startup.extend(("import os", f"_lpy_dll_handles = [os.add_dll_directory(path) for path in {paths!r}]"))
        env["PATH"] = os.pathsep.join([*paths, env.get("PATH", "")])
    (staging / "sitecustomize.py").write_text("\n".join(startup) + "\n", encoding="utf-8")
    return env


def check_embedding(executable, kernel, library_dir, ruleindex=False):
    with TemporaryDirectory() as staging:
        env = stage_python_package(kernel, Path(staging), library_dir)
        command = [str(executable)] if ruleindex else [str(executable), str(MODEL)]
        result = subprocess.run(command, env=env, text=True, capture_output=True, timeout=120)
        assert result.returncode == 0, (result.returncode, result.stdout, result.stderr)
        if not ruleindex:
            assert result.stdout.strip() == EXPECTED


def test_embeddedlpy():
    import pytest

    build = Path(os.environ.get("LPY_TEST_BUILD_DIR", ROOT / "build")).resolve()
    executable = build / "test" / "cembedding" / ("embeddedlpy.exe" if os.name == "nt" else "embeddedlpy")
    suffix = ".pyd" if os.name == "nt" else ".so"
    kernel = build / "src" / "wrapper" / ("__lpy_kernel__" + suffix)
    if not executable.is_file() or not kernel.is_file():
        pytest.skip("build the CMake embeddedlpy target or set LPY_TEST_BUILD_DIR")
    check_embedding(executable, kernel, build / "src" / "cpp")


if __name__ == "__main__":
    executable, kernel, library_dir = (Path(arg).resolve() for arg in sys.argv[1:4])
    check_embedding(executable, kernel, library_dir, ruleindex=sys.argv[4:] == ["--ruleindex"])
