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


@pytest.mark.parametrize(
    "suffix, header, backend, host",
    [
        (".lpy", "", lpy.Lsystem, "distance = 3\n"),
        (".lcpp", "", lpy.LsystemCpp, "constexpr int distance = 3;\n"),
        (".lcpp", "%language: python\n", lpy.Lsystem, "distance = 3\n"),
        (".lpy", "%language: cpp\n", lpy.LsystemCpp, "constexpr int distance = 3;\n"),
        (".model", "%language: python\n", lpy.Lsystem, "distance = 3\n"),
    ],
)
def test_load_model_uses_the_header_or_the_legacy_extension(tmp_path, suffix, header, backend, host):
    filename = tmp_path / ("modèle" + suffix)
    filename.write_text(header + host + "Axiom: F(distance)\n")
    system = lpy.load_model(filename)
    assert type(system) is backend
    assert system.filename == str(filename)
    assert system.derive()[0].args == [3]


@pytest.mark.parametrize(
    "filename, header, fallback, expected",
    [
        ("modèle.lpy", "", "", "python"),
        ("modèle.lcpp", "", "python", "cpp"),
        ("modèle.lpy", "%language: cpp\n", "python", "cpp"),
        ("modèle.lcpp", "\ufeff%language: python\r\n", "", "python"),
        ("draft.model", "", "python", "python"),
    ],
)
def test_resolve_model_language_reads_an_uncompiled_buffer(tmp_path, filename, header, fallback, expected):
    source = header + "this source is incomplete and cannot be loaded\nAxiom:"
    assert lpy.resolve_model_language(source, tmp_path / filename, fallback) == expected


@pytest.mark.parametrize(
    "source, fallback, diagnostic",
    [
        ("Axiom: F", "", "cannot determine the model language"),
        ("Axiom: F", "missing", "unknown model backend 'missing'"),
        ("%language: missing\n", "python", "line 1: unknown model backend 'missing'"),
        ("%language: cpp\n%language: python\n", "python", "line 2: duplicate %language"),
    ],
)
def test_resolve_model_language_reports_selection_errors(source, fallback, diagnostic):
    with pytest.raises(ValueError, match=diagnostic):
        lpy.resolve_model_language(source, fallback=fallback)


@pytest.mark.parametrize(
    "source, diagnostic",
    [
        ("%language: unknown\nAxiom: F\n", r"line 1: unknown model backend 'unknown'"),
        ("Axiom: F\n", r"cannot determine the model language"),
        ("%language: cpp\n%language: python\n", r"line 2: duplicate %language"),
    ],
)
def test_load_model_reports_language_selection_errors(tmp_path, source, diagnostic):
    filename = tmp_path / "model.source"
    filename.write_text(source)
    with pytest.raises((ValueError, RuntimeError), match=diagnostic):
        lpy.load_model(filename)


def test_load_model_preserves_source_line_numbers(tmp_path):
    filename = tmp_path / "broken.lcpp"
    filename.write_text("%language: cpp\nAxiom: F\nproduction:\nignore +\n")
    with pytest.raises(RuntimeError, match=r"broken\.lcpp: line 4: Cannot find ':' after ignore"):
        lpy.load_model(filename)


def test_generated_cpp_reads_utf8_source(tmp_path):
    filename = tmp_path / "utf8.lcpp"
    filename.write_text(
        '%language: cpp\nconstexpr auto byte_count = sizeof("é") - 1;\nAxiom: F(byte_count)\n',
        encoding="utf-8",
    )
    assert lpy.load_model(filename).axiom[0].args == [2]


@pytest.mark.parametrize(
    "suffix, language, broken, error",
    [
        (".lcpp", "python", "x = )", SyntaxError),
        (".lpy", "cpp", "int x = missing_identifier;", RuntimeError),
    ],
)
def test_selected_backend_recovers_from_compile_failure(tmp_path, suffix, language, broken, error):
    filename = tmp_path / ("selected" + suffix)
    header = f"\n%language: {language}\n"
    filename.write_text(header + "Axiom: F(3)\n")
    system = lpy.load_model(filename)

    invalid = tmp_path / ("broken" + suffix)
    invalid.write_text(header + broken + "\nAxiom: F(9)\n")
    with pytest.raises(error) as failure:
        system.read(str(invalid))
    if language == "python":
        assert failure.value.lineno == 3
    else:
        assert "missing_identifier" in str(failure.value)
    assert system.filename == str(filename)
    assert system.derive()[0].args == [3]

    invalid.write_text("\n%language: missing\n")
    with pytest.raises((ValueError, RuntimeError), match="line 2: unknown model backend 'missing'"):
        lpy.load_model(invalid)
    assert lpy.load_model(filename).axiom[0].args == [3]
