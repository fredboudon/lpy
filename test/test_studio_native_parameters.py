import os

from openalea.lpy.lsysparameters import LsystemParameters
from openalea.lpy.lsysparameters.native import (
    load_cpp_model, parameter_overrides, read_parameters, sidecar_path, write_parameters,
)
from openalea.lpy.lsysparameters.scalar import FloatScalar

from test_studio_backend import compiler_gate, run_model, studio, studio_app, wait_until


SOURCE = """\
LPY_PARAMETER(double, gain, 2.0);
LPY_PARAMETER(std::uint64_t, seed, 18446744073709551615ULL);
LPY_PARAMETER(bool, enabled, true);
LPY_PARAMETER(std::string, label, "tree");
LPY_PARAMETER(std::int8_t, depth, 12);
Axiom: F(gain)
derivation length: 2
production:
F(x) --> F(x + (enabled ? gain : 0.0))
"""


def make_model(tmp_path, name="forest.lcpp"):
    filename = tmp_path / name
    filename.write_text(SOURCE, encoding="utf-8")
    return filename


def set_gain(window, text):
    editor = window.scalarEditor
    _, _, item = editor.scalarmap["gain"]
    delegate = editor.itemDelegateForColumn(1)
    index = item.index()
    entry = delegate.createEditor(editor, None, index)
    delegate.setEditorData(entry, index)
    entry.setText(text)
    delegate.setModelData(entry, editor.model(), index)
    entry.deleteLater()


def test_runtime_editor_applies_and_persists_values_without_recompile(studio, compiler_gate, tmp_path):
    window, errors, _ = studio
    calls, release = compiler_gate
    release.touch()
    filename = make_model(tmp_path)
    parameters = LsystemParameters()
    parameters.get_category("Croissance").add_scalar(FloatScalar("gain", 3.5, 0.125, 10.0, 5))
    write_parameters(filename, parameters)
    window.openfile(filename)
    simulation = window.currentSimulation()
    assert not window.scalarEditor.isEnabled()

    run_model(window)
    assert not errors, [str(error) for error in errors]
    assert window.scalarEditor.isEnabled()
    assert window.scalarEditor.runtimeMode
    assert [scalar.name for scalar in window.scalarEditor.getScalars() if scalar.isCategory()] == [
        "Croissance", "default",
    ]
    assert simulation.tree[0].args == [10.5]
    assert simulation.lsystem.runtimeParameter("seed") == 2**64 - 1
    assert not simulation.isEdited()

    set_gain(window, "4.125")
    assert simulation.lsystem.runtimeParameter("gain") == 4.125
    assert simulation.tree[0].args == [10.5]
    assert simulation.isEdited()
    run_model(window)
    assert not errors, [str(error) for error in errors]
    assert simulation.tree[0].args == [12.375]
    assert calls.read_text().splitlines() == ["compile"]

    window.savefile()
    saved = read_parameters(filename)
    assert parameter_overrides(saved) == {"gain": 4.125}
    scalar = saved.get_category_scalars("Croissance")[0]
    assert (scalar.minvalue, scalar.maxvalue, scalar.precision) == (0.125, 10.0, 5)
    assert filename.read_text(encoding="utf-8") == SOURCE
    assert not simulation.isEdited()

    window.closeDocument()
    reopened = load_cpp_model(filename)
    assert reopened.axiom[0].args == [4.125]
    assert reopened.derive()[0].args == [12.375]
    window.openfile(filename)
    run_model(window)
    assert not errors, [str(error) for error in errors]
    assert window.currentSimulation().tree[0].args == [12.375]
    assert not errors


def test_rejected_edit_restores_value_and_does_not_dirty_document(studio, tmp_path):
    from openalea.plantgl.gui.qt.QtCore import Qt

    window, errors, _ = studio
    window.openfile(make_model(tmp_path))
    run_model(window)
    assert not errors, [str(error) for error in errors]
    simulation = window.currentSimulation()
    editor = window.scalarEditor
    scalar, _, item = editor.scalarmap["depth"]
    editor.commitValue(item, 128)
    assert (scalar.value, item.text()) == (12, "12")
    assert simulation.lsystem.runtimeParameter("depth") == 12
    assert "range" in window.statusBar().currentMessage()
    assert not simulation.isEdited()
    _, _, enabled = editor.scalarmap["enabled"]
    enabled.setCheckState(Qt.Unchecked)
    assert simulation.isEdited()
    assert simulation.lsystem.runtimeParameter("enabled") is False
    assert not errors


def test_companion_error_preserves_last_result_and_source_save(studio, tmp_path):
    window, errors, _ = studio
    filename = make_model(tmp_path)
    window.openfile(filename)
    run_model(window)
    assert not errors, [str(error) for error in errors]
    simulation = window.currentSimulation()
    model, tree, scene = simulation.lsystem, simulation.tree, window.viewer.scenes[-1]
    path = sidecar_path(filename)
    path.write_text("{bad", encoding="utf-8")
    run_model(window)
    assert str(path) in str(errors[-1])
    assert simulation.lsystem is model and simulation.tree is tree
    assert window.viewer.scenes[-1] is scene
    assert simulation.save()
    assert path.read_text(encoding="utf-8") == "{bad"

    parameters = LsystemParameters()
    parameters.get_category("Croissance").add_scalar(FloatScalar("gain", 5.0))
    write_parameters(filename, parameters)
    window.actionStep.trigger()
    wait_until(lambda: not window.isRunning())
    assert simulation.tree[0].args == [5.0]
    assert simulation.nbiterations == 0
    assert simulation.lsystem is not model


def test_save_as_copies_companion_and_recovery_retains_unsaved_parameters(studio, tmp_path, monkeypatch):
    window, errors, message_box = studio
    filename = make_model(tmp_path, name="original.lcpp")
    window.openfile(filename)
    run_model(window)
    assert not errors, [str(error) for error in errors]
    simulation = window.currentSimulation()
    window.codeBackupEnabled = True
    set_gain(window, "3.75")
    simulation.backupEditedCode()
    backup = simulation.getBackupName()
    assert parameter_overrides(read_parameters(backup))["gain"] == 3.75
    monkeypatch.setattr(message_box, "warning", lambda *args: message_box.Ok)
    simulation.reload()
    run_model(window)
    assert not errors, [str(error) for error in errors]
    assert simulation.lsystem.runtimeParameter("gain") == 3.75
    target = tmp_path / "copied.lcpp"
    assert simulation.saveNamedDocument(target)
    assert not os.path.exists(backup) and not sidecar_path(backup).exists()
    assert not sidecar_path(filename).exists()
    assert parameter_overrides(read_parameters(target))["gain"] == 3.75
    assert not errors


def test_a_companion_collision_can_cancel_save_as(studio, tmp_path, monkeypatch):
    window, errors, message_box = studio
    filename = make_model(tmp_path)
    window.openfile(filename)
    run_model(window)
    assert not errors, [str(error) for error in errors]
    set_gain(window, "4")
    simulation = window.currentSimulation()
    target = tmp_path / "copy.lcpp"
    companion = sidecar_path(target)
    companion.write_text("external")
    monkeypatch.setattr(message_box, "question", lambda *args: message_box.No)
    assert not simulation.saveNamedDocument(target)
    assert simulation.fname == str(filename) and simulation.isEdited()
    assert not target.exists() and companion.read_text() == "external"
    assert not errors


def test_distinct_tabs_restore_runtime_editor_and_python_behavior(studio, tmp_path):
    window, errors, _ = studio
    filename = make_model(tmp_path)
    window.openfile(filename)
    cpp = window.currentSimulation()
    run_model(window)
    assert not errors, [str(error) for error in errors]
    set_gain(window, "6")
    window.newfile()
    python = window.currentSimulation()
    assert not window.scalarEditor.runtimeMode
    assert not window.scalarEditor.scalarmap
    window.changeDocument(cpp.index)
    assert window.scalarEditor.runtimeMode
    assert window.scalarEditor.scalarmap["gain"][0].value == 6.0
    window.changeDocument(python.index)
    assert not window.scalarEditor.runtimeMode
    assert not errors


def test_float_rounding_outside_a_companion_range_is_rejected(studio, tmp_path):
    window, errors, _ = studio
    filename = tmp_path / "float.lcpp"
    filename.write_text("LPY_PARAMETER(float, gain, 0.25f);\nAxiom: F(gain)\n")
    parameters = LsystemParameters()
    parameters.get_category().add_scalar(FloatScalar("gain", 0.25, 0.25, 0.4))
    write_parameters(filename, parameters)
    window.openfile(filename)
    run_model(window)

    set_gain(window, "0.4")
    simulation = window.currentSimulation()
    assert simulation.lsystem.runtimeParameter("gain") == 0.25
    assert window.scalarEditor.scalarmap["gain"][2].text() == "0.25"
    assert "rounds outside" in window.statusBar().currentMessage()
    assert not simulation.isEdited()
    assert not errors


def test_signed_zero_widget_edit_is_persisted(studio, tmp_path):
    from math import copysign

    window, errors, _ = studio
    filename = tmp_path / "zero.lcpp"
    filename.write_text("LPY_PARAMETER(double, gain, 0.0);\nAxiom: F(gain)\n")
    window.openfile(filename)
    run_model(window)
    set_gain(window, "-0.0")
    assert window.currentSimulation().isEdited()
    window.savefile()
    assert copysign(1, parameter_overrides(read_parameters(filename))["gain"]) == -1
    assert not errors


def test_external_companion_update_is_detected_with_same_timestamp(studio, tmp_path):
    window, errors, _ = studio
    filename = make_model(tmp_path)
    parameters = LsystemParameters()
    parameters.get_category().add_scalar(FloatScalar("gain", 3.0))
    path = write_parameters(filename, parameters)
    window.openfile(filename)
    window.actionRewind.trigger()
    wait_until(lambda: not window.isRunning())
    simulation = window.currentSimulation()
    assert simulation.tree[0].args == [3.0]

    timestamps = path.stat()
    original = path.read_text()
    modified = original.replace('"value": 3.0', '"value": 4.0')
    assert original != modified and len(original) == len(modified)
    path.write_text(modified)
    os.utime(path, ns=(timestamps.st_atime_ns, timestamps.st_mtime_ns))

    window.actionStep.trigger()
    wait_until(lambda: not window.isRunning())
    assert simulation.tree[0].args == [4.0]
    assert simulation.nbiterations == 0
    assert not errors


def test_recovery_save_preserves_the_externally_modified_companion(studio, tmp_path, monkeypatch):
    window, errors, message_box = studio
    filename = make_model(tmp_path)
    window.openfile(filename)
    run_model(window)
    simulation = window.currentSimulation()
    window.codeBackupEnabled = True
    set_gain(window, "3")
    simulation.backupEditedCode()
    monkeypatch.setattr(message_box, "warning", lambda *args: message_box.Ok)
    simulation.reload()
    run_model(window)

    external = LsystemParameters()
    external.get_category().add_scalar(FloatScalar("gain", 7.0))
    write_parameters(filename, external)
    assert not simulation.save()
    assert "changed after recovery" in str(errors[-1])
    assert simulation.isEdited()
    assert parameter_overrides(read_parameters(filename)) == {"gain": 7.0}
    assert parameter_overrides(read_parameters(simulation.getBackupName())) == {"gain": 3.0}


def test_save_as_preserves_edits_after_an_external_companion_change(studio, tmp_path):
    window, errors, _ = studio
    filename = make_model(tmp_path)
    window.openfile(filename)
    run_model(window)
    simulation = window.currentSimulation()
    set_gain(window, "3")

    external = LsystemParameters()
    external.get_category().add_scalar(FloatScalar("gain", 7.0))
    write_parameters(filename, external)
    assert not simulation.save()
    assert "changed on disk" in str(errors[-1])
    target = tmp_path / "edited.lcpp"
    assert simulation.saveNamedDocument(target)
    assert parameter_overrides(read_parameters(filename)) == {"gain": 7.0}
    assert parameter_overrides(read_parameters(target)) == {"gain": 3.0}


def test_failed_companion_replace_rolls_back_source(studio, tmp_path, monkeypatch):
    window, errors, _ = studio
    filename = make_model(tmp_path)
    window.openfile(filename)
    run_model(window)
    simulation = window.currentSimulation()
    set_gain(window, "3")
    window.codeeditor.setPlainText(SOURCE + "\n// edited\n")

    replace = os.replace

    def reject_companion(staged, destination):
        if destination == sidecar_path(filename):
            raise OSError("companion is busy")
        replace(staged, destination)

    monkeypatch.setattr(os, "replace", reject_companion)
    assert not simulation.save()
    assert filename.read_text() == SOURCE
    assert not sidecar_path(filename).exists()
    assert simulation.isEdited()
    assert "companion is busy" in str(errors[-1])
