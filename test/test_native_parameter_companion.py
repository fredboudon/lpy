import json

import pytest

from openalea.lpy.lsysparameters.native import (
    load_cpp_model,
    parameter_overrides,
    parameters_from_runtime,
    read_parameters,
    sidecar_path,
    validate_parameters,
    write_parameters,
)


def parameter(kind, value):
    return {"type": kind, "value": value, "default": value}


def test_scalar_companion_round_trip_preserves_categories_ranges_and_types(tmp_path):
    filename = tmp_path / "cime.lcpp"
    metadata = {
        "scale": parameter("real", 3.125),
        "enabled": parameter("boolean", True),
        "signed": parameter("signed", -(2 ** 63)),
        "unsigned": parameter("unsigned", 2 ** 64 - 1),
        "message": parameter("text", "éclat 🌱\0"),
    }
    parameters = parameters_from_runtime(metadata)
    geometry = parameters.get_category("Géométrie")
    geometry.info["enabled"] = False
    scale = parameters.categories["default"].scalars.pop("scale")
    scale.category = "Géométrie"
    scale.minvalue, scale.maxvalue, scale.precision = 0, 5, 3
    geometry.add_scalar(scale)
    assert read_parameters(filename) is None
    companion = write_parameters(filename, parameters)
    assert companion == tmp_path / "cime.lcpp.json"
    assert sidecar_path(filename) == companion
    raw = json.loads(companion.read_text(encoding="utf-8"))
    assert raw["schema"] == "lpy"
    assert raw["parameters"][0]["scalars"][-1] == {
        "name": "message", "type": "String", "value": "éclat 🌱\0"}
    reloaded = read_parameters(filename)
    assert reloaded.get_category_info("Géométrie")["enabled"] is False
    assert reloaded.get_category_scalars("Géométrie")[0].totuple() == scale.totuple()
    values = validate_parameters(metadata, reloaded)
    assert values == {name: desc["value"] for name, desc in metadata.items()}
    assert type(values["enabled"]) is bool
    assert type(values["scale"]) is float
    assert type(values["unsigned"]) is int

    updated = {**metadata, "scale": parameter("real", 4.5), "extra": parameter("signed", 0)}
    refreshed = parameters_from_runtime(updated, reloaded)
    assert parameter_overrides(refreshed)["scale"] == 4.5
    assert parameter_overrides(reloaded)["scale"] == 3.125
    assert refreshed.get_category_scalars("Géométrie")[0].precision == 3
    assert "extra" in refreshed.get_category("default").scalars


@pytest.mark.parametrize(("scalars", "error"), [
    ([{"name": "scale", "value": True}, {"name": "scale", "value": False}], "Duplicate parameter"),
    ([{"name": "scale", "type": "Float", "value": 4.5, "min": 0, "max": 2}], "outside"),
    ([{"name": "scale", "type": "Integer", "value": 1.5, "min": 0, "max": 2}], "Invalid type"),
    ([{"name": "scale", "type": "Float", "value": 1, "min": 0, "max": 2}], "Invalid type"),
    ([{"name": "scale", "type": "String", "value": 4.5}], "scalars"),
    ([{"name": "scale", "type": "Float", "value": float("inf"), "min": 0, "max": float("inf")}], "Non-finite JSON number"),
])
def test_invalid_companion_reports_path_and_reason(tmp_path, scalars, error):
    filename = tmp_path / "test.lcpp"
    sidecar_path(filename).write_text(json.dumps({
        "schema": "lpy", "version": "1.0", "parameters": [
            {"name": "Growth", "enabled": True, "items": [], "scalars": scalars},
        ],
    }))
    with pytest.raises(ValueError, match=rf"test\.lcpp\.json: .*{error}"):
        read_parameters(filename)


def test_failed_atomic_write_leaves_previous_file(tmp_path, monkeypatch):
    from openalea.lpy.lsysparameters import native

    filename = tmp_path / "growth.lcpp"
    old = parameters_from_runtime({"scale": parameter("real", 2.0)})
    path = write_parameters(filename, old)
    before = path.read_bytes()

    def fail(source, destination):
        assert destination == path
        assert source.parent == path.parent
        raise OSError("replacement rejected")

    monkeypatch.setattr(native.os, "replace", fail)
    with pytest.raises(ValueError, match="replacement rejected"):
        write_parameters(filename, parameters_from_runtime({"scale": parameter("real", 3.0)}))
    assert path.read_bytes() == before
    assert list(tmp_path.iterdir()) == [path]


def test_headless_loader_applies_companion_before_axiom_and_validates_names(tmp_path):
    filename = tmp_path / "height.lcpp"
    filename.write_text("LPY_PARAMETER(double, height, 1.5);\nAxiom: F(height)\n")
    model = load_cpp_model(filename)
    assert model.axiom[0].args == [1.5]
    parameters = parameters_from_runtime({"height": parameter("real", 2.5)})
    write_parameters(filename, parameters)
    model = load_cpp_model(filename)
    assert model.axiom[0].args == [2.5]
    assert load_cpp_model(filename, parameters=None).axiom[0].args == [1.5]
    write_parameters(filename, parameters_from_runtime({"unknown": parameter("real", 2.5)}))
    with pytest.raises(ValueError, match=r"height\.lcpp\.json: .*Unknown runtime parameter 'unknown'"):
        load_cpp_model(filename)


@pytest.mark.parametrize(("document", "message"), [
    ('{"schema": "lpy", "schema": "lpy", "version": "1.0"}', "Duplicate JSON key"),
    ('{"schema": "lpy", "version": "2.0"}', "Unsupported L-Py JSON version"),
    ('{"schema": "lpy", "version": "1.0", "runtime": {}}', "Unknown parameter document field"),
    ('{"schema": "lpy",', "line 1"),
])
def test_bad_structure_has_a_companion_diagnostic(tmp_path, document, message):
    filename = tmp_path / "growth.lcpp"
    path = sidecar_path(filename)
    path.write_text(document)
    with pytest.raises(ValueError, match=rf"growth\.lcpp\.json: .*{message}"):
        read_parameters(filename)
    assert path.read_text() == document
