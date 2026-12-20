import base64
import json

import pytest

from openalea.plantgl import all as pgl
from openalea.plantgl.algo.jsonrep import to_json_rep

from openalea.lpy.lsysparameters import LsystemParameters
from openalea.lpy.lsysparameters.native import (
    graphic_parameters,
    parameter_overrides,
    parameters_from_runtime,
    read_graphic_object,
    read_parameters,
    set_graphic_parameter,
    sidecar_path,
    validate_parameters,
    write_parameters,
)


def parameter(kind, value):
    return {"type": kind, "value": value, "default": None}


def make_curve():
    return pgl.Polyline2D([(0.0, 0.0), (1.0, 2.0)])


def make_patch():
    return pgl.NurbsPatch([[(0.0, u, v, 1.0) for v in range(4)] for u in range(4)])


def write_document(filename, items, scalars=()):
    sidecar_path(filename).write_text(json.dumps({
        "schema": "lpy", "version": "1.0",
        "parameters": [{"name": "Rendering", "enabled": True, "items": list(items),
                        "scalars": list(scalars)}],
    }), encoding="utf-8")


def graphic_item(name, kind, value):
    return {"type": "NativeGraphic", "name": name, "kind": kind, "value": value}


def test_graphic_companion_round_trip_without_gui_managers(tmp_path, monkeypatch):
    def require_no_qt(*args):
        pytest.fail("A native companion must not instantiate Qt object managers")

    monkeypatch.setattr(LsystemParameters, "get_graphicalparameter_managers", require_no_qt)
    filename = tmp_path / "cime.lcpp"
    appearance = pgl.Material("leaf green", pgl.Color3(34, 120, 35))
    metadata = {
        "contour": parameter("curve2d", make_curve()),
        "width": parameter("function", make_curve()),
        "surface": parameter("geometry", make_patch()),
        "color": parameter("appearance", appearance),
        "optional": parameter("geometry", None),
        "visible": parameter("boolean", False),
    }
    parameters = parameters_from_runtime(metadata)
    default_category = parameters.get_category()
    rendering = parameters.get_category("Végétation")
    rendering.info["enabled"] = False
    rendering.add_item(*default_category.items.pop("color"))
    path = write_parameters(filename, parameters)
    rd = json.loads(path.read_text(encoding="utf-8"))
    item = rd["parameters"][1]["items"][0]
    assert item["type"] == "NativeGraphic" and item["name"] == "color"
    assert item["value"]["name"] == appearance.name

    reloaded = read_parameters(filename)
    assert reloaded.is_valid()
    assert reloaded.get_category_info("Végétation")["enabled"] is False
    got = graphic_parameters(reloaded)
    assert got["color"][:2] == ("Végétation", "appearance")
    overrides = validate_parameters(metadata, reloaded)
    assert overrides["visible"] is False
    assert overrides["color"].ambient == appearance.ambient
    assert [tuple(p) for p in overrides["contour"].pointList] == [(0.0, 0.0), (1.0, 2.0)]
    assert isinstance(overrides["width"], pgl.Polyline2D)
    assert isinstance(overrides["surface"], pgl.NurbsPatch)
    assert overrides["optional"] is None

    # Legacy LsystemParameters can open the same valid document without Qt.
    other = LsystemParameters()
    assert other.retrieve_from_json_dict(rd)
    assert graphic_parameters(other)["optional"][2] is None


def test_graphic_snapshot_replaces_values_retaining_categories(tmp_path):
    source = pgl.Sphere(2.0)
    previous = LsystemParameters()
    set_graphic_parameter(previous, "Render", "surface", "geometry", source)
    parameters = parameters_from_runtime({"surface": parameter("geometry", source)}, previous)
    new = graphic_parameters(parameters)["surface"]
    assert new[:2] == ("Render", "geometry")
    new[2].radius = 3.0
    assert source.radius == 2.0
    set_graphic_parameter(parameters, "Render", "surface", "geometry", None)
    assert parameter_overrides(parameters)["surface"] is None
    with pytest.raises(ValueError, match="Duplicate parameter"):
        set_graphic_parameter(parameters, "Other", "surface", "geometry", source)
    with pytest.raises(ValueError, match="Cannot change the kind"):
        set_graphic_parameter(parameters, "Render", "surface", "appearance", pgl.Material())


def test_legacy_curves_functions_and_patch_entries_remain_readable(tmp_path):
    filename = tmp_path / "legacy.lcpp"
    curve, profile, surface = make_curve(), make_curve(), make_patch()
    curve.name, profile.name, surface.name = "curve", "profile", "surface"
    write_document(filename, [
        to_json_rep(curve), {**to_json_rep(profile), "is_function": True}, to_json_rep(surface),
    ])
    values = graphic_parameters(read_parameters(filename))
    assert {name: kind for name, (_, kind, _) in values.items()} == {
        "curve": "curve2d", "profile": "function", "surface": "geometry",
    }


def test_texture_relative_to_json_can_be_copied_to_another_document(tmp_path):
    first = tmp_path / "first"
    first.mkdir()
    second = tmp_path / "second"
    second.mkdir()
    texture_path = first / "texture.png"
    texture_path.write_bytes(base64.b64decode(
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVQIHWP4z8DwHwAFgAI/"
        "l7Z7AAAAAElFTkSuQmCC"
    ))
    standalone = first / "texture.json"
    raw = {"type": "Texture2D", "image": {"type": "ImageTexture", "filename": "texture.png"}}
    standalone.write_text(json.dumps(raw), encoding="utf-8")
    assert read_graphic_object(standalone, "appearance").image.filename == str(texture_path)

    source = first / "tree.lcpp"
    write_document(source, [graphic_item("bark", "appearance", raw)])
    params = read_parameters(source)
    target = second / "copy.lcpp"
    write_parameters(target, params)
    assert parameter_overrides(read_parameters(target))["bark"].image.filename == str(texture_path)


@pytest.mark.parametrize(("items", "scalars", "message"), [
    ([graphic_item("g", "geometry", {"type": "Material"})], [], "requires PlantGL geometry"),
    ([graphic_item("g", "texture", None)], [], "items"),
    ([graphic_item("g", "geometry", None)] * 2, [], "Duplicate parameter 'g'"),
    ([graphic_item("g", "geometry", None)], [{"name": "g", "value": True}], "Duplicate parameter 'g'"),
    ([graphic_item("g", "geometry", {"type": "Translated", "geometry": {"type": "get_pgl_version"}})],
     [], "Unsupported PlantGL JSON type"),
])
def test_bad_graphic_reports_companion_path(tmp_path, items, scalars, message):
    filename = tmp_path / "invalid.lcpp"
    write_document(filename, items, scalars)
    with pytest.raises(ValueError, match=rf"invalid\.lcpp\.json: .*{message}"):
        read_parameters(filename)


def test_same_curve_payload_cannot_change_native_kind(tmp_path):
    filename = tmp_path / "profile.lcpp"
    write_document(filename, [graphic_item("width", "curve2d", to_json_rep(make_curve()))])
    with pytest.raises(ValueError, match="requires a function value"):
        validate_parameters({"width": parameter("function", None)}, read_parameters(filename))
