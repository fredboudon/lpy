import traceback
from pathlib import Path
from uuid import uuid4

import pytest

from openalea.lpy import Lsystem


@pytest.fixture(params=["pastefile", "pastemodule"])
def included_source(request, tmp_path, monkeypatch):
    package = tmp_path / f"lpy_test_includes_{uuid4().hex}"
    package.mkdir()
    (package / "__init__.py").touch()
    included = package / "snippet.lpy"
    monkeypatch.syspath_prepend(str(tmp_path))
    target = str(included) if request.param == "pastefile" else f"{package.name}.snippet"
    return included, f"%{request.param} {target}"


@pytest.mark.parametrize("invalid", ["if True print('invalid')", "derivation length:"])
def test_pasted_syntax_errors_report_original_file_and_line(included_source, invalid):
    included, directive = included_source
    included.write_text(f"# included header\n{invalid}\n")
    lsystem = Lsystem()
    lsystem.filename = "parent.lpy"

    with pytest.raises(SyntaxError) as error:
        lsystem.setCode(f"# parent\nAxiom: F\n{directive}\n")

    assert (Path(error.value.filename), error.value.lineno) == (included, 2)


def test_pasted_runtime_error_during_loading_reports_original_location(included_source):
    included, directive = included_source
    included.write_text("# included header\nraise RuntimeError('included')\n")
    lsystem = Lsystem()

    with pytest.raises(RuntimeError) as error:
        lsystem.setCode(f"# parent\nAxiom: F\n{directive}\n")

    frame = traceback.extract_tb(error.value.__traceback__)[-1]
    assert (Path(frame.filename), frame.lineno) == (included, 2)


def test_pasted_rule_error_reports_original_location_during_derivation(included_source):
    included, directive = included_source
    included.write_text("F:\n    raise RuntimeError('rule')\n")
    lsystem = Lsystem()
    lsystem.setCode(f"Axiom: F\nproduction:\n{directive}\n")

    with pytest.raises(RuntimeError) as error:
        lsystem.iterate()

    frame = traceback.extract_tb(error.value.__traceback__)[-1]
    assert (Path(frame.filename), frame.lineno) == (included, 2)


def test_parent_error_after_pasted_lines_keeps_parent_location(included_source):
    included, directive = included_source
    included.write_text("# included header\nvalue = 1\n# included footer\n")
    lsystem = Lsystem()
    lsystem.filename = "parent.lpy"

    with pytest.raises(SyntaxError) as error:
        lsystem.setCode(f"{directive}\nAxiom: F\nif True print('parent error')\n")

    assert (error.value.filename, error.value.lineno) == ("parent.lpy", 3)


def test_pasted_invalid_group_reports_original_location(included_source):
    included, directive = included_source
    included.write_text("# included header\ngroup -1:\n")
    lsystem = Lsystem()

    with pytest.raises(ValueError) as error:
        lsystem.setCode(f"Axiom: F\nproduction:\n{directive}\n")

    assert (Path(error.value.filename), error.value.lineno) == (included, 2)
    assert str(error.value).startswith(f"{error.value.filename}:2:")


def test_pasted_error_at_eof_keeps_last_valid_model(included_source):
    included, directive = included_source
    included.write_text("# header\nif True print('invalid')")
    lsystem = Lsystem()
    lsystem.setCode("Axiom: A\nproduction:\nA --> B\n")
    with pytest.raises(SyntaxError) as error:
        lsystem.setCode(f"Axiom: F\n{directive}")
    assert (Path(error.value.filename), error.value.lineno) == (included, 2)
    assert str(lsystem.iterate()) == "B"
