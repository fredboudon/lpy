import gc
import json

import pytest

from test_studio_backend import compiler_gate, run_model, studio, studio_app, wait_until


SOURCE = """\
LPY_PARAMETER(lpy::model::Appearance, paint, lpy::model::Appearance{});
LPY_PARAMETER(lpy::model::Geometry, mesh, lpy::model::Geometry{});
LPY_PARAMETER(lpy::model::Curve2D, profile, lpy::model::Curve2D{});
LPY_PARAMETER(lpy::model::Function, growth, lpy::model::Function{});

module Shoot(double length)
Axiom: Shoot(1)
derivation length: 1

production:
Shoot(length):
    produce Shoot(growth ? growth(0.5) : double(length))

interpretation:
Shoot(length):
    if (paint) {
        nproduce SetColor(paint)
    }
    if (mesh) {
        nproduce @g(mesh)
    }
    produce F(length)
"""


def make_model(tmp_path):
    filename = tmp_path / "objects.lcpp"
    filename.write_text(SOURCE, encoding="utf-8")
    return filename


def select_parameter(editor, name):
    from openalea.plantgl.gui.qt.QtCore import Qt

    for group_index in range(editor.tree.topLevelItemCount()):
        group = editor.tree.topLevelItem(group_index)
        for index in range(group.childCount()):
            item = group.child(index)
            if item.data(0, Qt.UserRole) == name:
                editor.tree.setCurrentItem(item)
                return item
    pytest.fail(f"No graphical parameter row for {name!r}")


def test_graphical_widget_updates_scene_without_compiling(studio, compiler_gate, tmp_path, monkeypatch):
    from openalea.plantgl import all as pgl
    from openalea.plantgl.algo.jsonrep import to_json_rep
    from openalea.plantgl.gui.qt.QtWidgets import QFileDialog
    from openalea.lpy.lsysparameters.native import read_parameters, graphic_parameters, load_cpp_model

    window, errors, _ = studio
    calls, release = compiler_gate
    release.touch()
    filename = make_model(tmp_path)
    window.openfile(filename)
    run_model(window)
    assert not errors, [str(error) for error in errors]
    simulation = window.currentSimulation()
    editor = window.runtimeObjectEditor
    assert set(editor.parameters) == {"paint", "mesh", "profile", "growth"}
    assert select_parameter(editor, "paint").text(2) == "Unset"

    mesh_file = tmp_path / "sphere.json"
    mesh_file.write_text(json.dumps(to_json_rep(pgl.Sphere(0.25))), encoding="utf-8")
    monkeypatch.setattr(QFileDialog, "getOpenFileName", lambda *args: (str(mesh_file), "PlantGL JSON"))
    select_parameter(editor, "mesh")
    editor.importButton.click()
    assert select_parameter(editor, "mesh").text(2) == "Sphere"
    select_parameter(editor, "paint")
    monkeypatch.setattr(editor, "editObject", lambda *args: pgl.Material(pgl.Color3(24, 123, 61), 1.0))
    editor.editButton.click()
    select_parameter(editor, "growth")
    monkeypatch.setattr(editor, "editObject", lambda *args: pgl.Polyline2D([(0.0, 1.0), (1.0, 3.0)]))
    editor.editButton.click()
    assert simulation.isEdited()

    run_model(window)
    assert not errors, [str(error) for error in errors]
    previous_scene = window.viewer.scenes[-1]
    assert len(previous_scene) == 2
    assert tuple(previous_scene[0].appearance.ambient) == (24, 123, 61)
    assert simulation.tree[0].args[0] == pytest.approx(2.0)
    assert calls.read_text().splitlines() == ["compile"]

    window.savefile()
    configured = graphic_parameters(read_parameters(filename))
    assert set(configured) == {"paint", "mesh", "growth"}
    assert configured["mesh"][2].radius == pytest.approx(0.25)
    headless = load_cpp_model(filename)
    assert tuple(headless.sceneInterpretation(headless.derive())[0].appearance.ambient) == (24, 123, 61)

    select_parameter(editor, "mesh")
    editor.clearButton.click()
    run_model(window)
    assert len(window.viewer.scenes[-1]) == 1
    window.savefile()
    assert graphic_parameters(read_parameters(filename))["mesh"][2] is None
    window.closeDocument()
    del simulation, headless
    gc.collect()
    assert len(previous_scene) == 2
    assert tuple(previous_scene[0].appearance.ambient) == (24, 123, 61)
    assert not errors


def test_graphical_edit_does_not_apply_to_a_different_tab(studio, tmp_path, monkeypatch):
    from openalea.plantgl import all as pgl

    window, errors, _ = studio
    window.openfile(make_model(tmp_path))
    run_model(window)
    cpp = window.currentSimulation()
    editor = window.runtimeObjectEditor
    assert select_parameter(editor, "paint")

    def change_tab(*args):
        window.newfile()
        return pgl.Material(pgl.Color3(24, 123, 61), 1.0)

    monkeypatch.setattr(editor, "editObject", change_tab)
    editor.editButton.click()
    assert window.currentSimulation() is not cpp
    assert not editor.parameters
    assert cpp.lsystem.runtimeParameter("paint") is None
    assert not cpp.isEdited()
    window.changeDocument(cpp.index)
    assert editor.parameters["paint"][2] is None
    assert not errors
