import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


MODEL = Path(__file__).resolve().parents[1] / "fibonacci.lpy"
ROOT = MODEL.parents[1]
EXPECTED = "'+(90);(3)I(6765)I(4181)I(2584)I(1597)I(987)I(610)I(377)I(233)I(144)I(89)I(55)I(34)I(21)I(13)I(8)I(5)I(3)I(2)I(1)I(1)'"


def check_embedding(executable, kernel):
    with TemporaryDirectory() as staging:
        package = Path(staging) / "openalea" / "lpy"
        package.mkdir(parents=True)
        for module in (ROOT / "src" / "openalea" / "lpy").glob("*.py"):
            shutil.copyfile(module, package / module.name)
        shutil.copyfile(kernel, package / kernel.name)
        # Editable installs can preload the namespace from a different checkout.
        (Path(staging) / "sitecustomize.py").write_text(
            "from pathlib import Path\n"
            "import openalea\n"
            "openalea.__path__ = [str(Path(__file__).parent / 'openalea'), *openalea.__path__]\n",
            encoding="utf-8",
        )

        env = os.environ.copy()
        env["PYTHONPATH"] = os.pathsep.join(filter(None, (staging, env.get("PYTHONPATH"))))
        result = subprocess.run(
            [str(executable), str(MODEL)], env=env, text=True, capture_output=True, timeout=30
        )
        assert result.returncode == 0, (result.returncode, result.stdout, result.stderr)
        assert result.stdout.strip() == EXPECTED


def test_embeddedlpy():
    import pytest

    build = Path(os.environ.get("LPY_TEST_BUILD_DIR", ROOT / "build")).resolve()
    executable = build / "test" / "cembedding" / ("embeddedlpy.exe" if os.name == "nt" else "embeddedlpy")
    suffix = ".pyd" if os.name == "nt" else ".so"
    kernel = build / "src" / "wrapper" / ("__lpy_kernel__" + suffix)
    if not executable.is_file() or not kernel.is_file():
        pytest.skip("build the CMake embeddedlpy target or set LPY_TEST_BUILD_DIR")
    check_embedding(executable, kernel)


if __name__ == "__main__":
    executable, kernel = (Path(arg).resolve() for arg in sys.argv[1:])
    check_embedding(executable, kernel)
