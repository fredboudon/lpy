import pytest

from openalea import lpy


@pytest.mark.parametrize(
    "backend, language, other, code",
    [
        (lpy.Lsystem, "python", "cpp", "# -*- lpy version: 1.0 -*-\n%language: python\nAxiom: F(2)\n"),
        (lpy.LsystemCpp, "cpp", "python", "// a model\r\n%language: cpp\r\nAxiom: F(2)\r\n"),
    ],
)
def test_explicit_backend_accepts_its_language_and_preserves_model_on_conflict(
    tmp_path, backend, language, other, code
):
    model = tmp_path / "model.source"
    model.write_bytes(code.encode())
    system = backend(str(model))
    assert system.axiom[0].args == [2]
    assert system.filename == str(model)

    bad = tmp_path / "incompatible.source"
    bad.write_text(f"%language: {other}\nAxiom: F(8)\n")
    with pytest.raises((ValueError, RuntimeError), match=f"line 1: .*'{other}'.*'{language}'"):
        system.read(str(bad))
    with pytest.raises((ValueError, RuntimeError), match=f"line 1: .*'{other}'.*'{language}'"):
        system.setCode(bad.read_text())
    assert system.axiom[0].args == [2]
    assert system.filename == str(model)


@pytest.mark.parametrize("backend, language", [(lpy.Lsystem, "python"), (lpy.LsystemCpp, "cpp")])
@pytest.mark.parametrize(
    "source, diagnostic",
    [
        ("%language\nAxiom: F\n", r"line 1: expected %language"),
        ("%language: \nAxiom: F\n", r"line 1: expected %language"),
        ("%language: {lang}\n%language: {lang}\nAxiom: F\n", r"line 2: duplicate %language"),
        ("Axiom: F\n%language: {lang}\n", r"%language must appear before the model code"),
    ],
)
def test_invalid_language_declarations_are_diagnosed(backend, language, source, diagnostic):
    system = backend()
    with pytest.raises((ValueError, RuntimeError, SyntaxError), match=diagnostic):
        system.setCode(source.format(lang=language))


def test_language_like_text_inside_python_code_is_preserved():
    system = lpy.Lsystem()
    system.setCode('''\
%language: python
payload = """
%language: cpp
"""
Axiom: F(int("%language: cpp" in payload))
''')
    assert system.axiom[0].args == [1]
