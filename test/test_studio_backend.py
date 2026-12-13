import os
import sys
from types import SimpleNamespace

import pytest

from openalea import lpy


def test_studio_registers_an_adapter_under_its_core_language():
    from openalea.lpy.gui.studio_backend import StudioBackend, StudioBackendRegistry

    python = StudioBackend("python", "", object, frozenset())
    native = StudioBackend("cpp", "", object, frozenset())
    registry = StudioBackendRegistry(python)
    with pytest.raises(ValueError, match="backend 'cpp' is unavailable in Studio"):
        registry.resolve_for_editor("%language: cpp\n", "model.lpy")
    registry.register(native)
    assert registry.resolve_for_editor("%language: cpp\n", "model.lpy") == (native, True)
    assert registry.resolve_for_editor("%language: python\n", "model.lcpp") == (python, True)
    assert registry.resolve_for_editor("Axiom: F", "model.legacy") == (python, True)
    assert registry.resolve_for_editor("%language:\n", "model.lpy") == (python, False)
    with pytest.raises(ValueError, match="already registered"):
        registry.register(native)


@pytest.fixture
def studio(monkeypatch, tmp_path):
    monkeypatch.setenv("QT_QPA_PLATFORM", "offscreen")
    qtwidgets = pytest.importorskip("openalea.plantgl.gui.qt.QtWidgets")
    module = pytest.importorskip("openalea.lpy.gui.lpystudio")
    from openalea.plantgl.gui.qt.QtCore import QSettings

    class Viewer:
        def __init__(self):
            self.scenes = []

        def start(self):
            pass

        def stop(self):
            pass

        def setAnimation(self, mode):
            pass

        def display(self, scene):
            self.scenes.append(scene)

    app = qtwidgets.QApplication.instance() or qtwidgets.QApplication([])
    monkeypatch.chdir(tmp_path)
    monkeypatch.setattr(
        module.settings, "getSettings",
        lambda: QSettings(str(tmp_path / "studio.ini"), QSettings.IniFormat),
    )
    window = module.LPyWindow(withinterpreter=False)
    window.viewer = Viewer()
    window.viewAbortFunc = SimpleNamespace(reset=lambda: None)
    window.interpreter = SimpleNamespace(locals={})
    errors = []
    monkeypatch.setattr(window, "graberror", lambda: errors.append(sys.exc_info()[1]))
    window.fileBackupEnabled = False
    window.codeBackupEnabled = False
    window.with_thread = False
    yield window, errors, qtwidgets.QMessageBox
    window.end(force=True)
    lpy.cleanPlotter()
    app.processEvents()


def model_source(expression):
    return f"Axiom: F({expression})\nderivation length: 1\nproduction:\n\ninterpretation:\n\nendlsystem\n"


def test_python_tabs_preserve_legacy_parameters_and_support_run_and_save(studio, tmp_path):
    window, errors, _ = studio
    first = tmp_path / "legacy.lpy"
    first.write_text(
        model_source("size")
        + lpy.LpyParsing.InitialisationBeginTag
        + "\n__authors__ = 'Legacy author'\n"
        + "def __initialiseContext__(context):\n"
        + "    context['__scalars__'] = [('size', 3, 0, 10)]\n"
        + "    context['size'] = 3\n"
    )
    second = tmp_path / "declared.lcpp"
    second.write_text("\ufeff%language: python\n" + model_source(7), encoding="utf-8")

    window.openfile(str(first))
    legacy = window.currentSimulation()
    assert legacy.backend.language == "python"
    assert window.authorsEdit.toPlainText() == "Legacy author"
    assert [(scalar.name, scalar.value) for scalar in legacy.scalars] == [("size", 3)]
    window.actionRun.trigger()
    assert legacy.tree[0].args == [3]
    assert len(window.viewer.scenes[-1]) == 1

    window.authorsEdit.setText("Edited author")
    window.newfile()
    window.openfile(str(second))
    other = window.currentSimulation()
    assert other.backend is legacy.backend
    assert other.lsystem is not legacy.lsystem
    assert window.codeeditor.getCode().startswith("%language: python\n")
    window.actionRun.trigger()
    assert other.tree[0].args == [7]

    window.changeDocument(legacy.index)
    assert window.authorsEdit.toPlainText() == "Edited author"
    assert window.interpreter.locals["lsystem"] is legacy.lsystem
    window.codeeditor.setPlainText(model_source("size + 1"))
    window.savefile()
    saved = first.read_text()
    assert saved.startswith("Axiom: F(size + 1)")
    assert lpy.LpyParsing.InitialisationBeginTag in saved
    assert "Edited author" in saved
    window.closeDocument()
    window.openfile(str(first))
    window.actionRun.trigger()
    assert window.currentSimulation().tree[0].args == [4]
    assert window.actionRun.isEnabled()
    assert not errors


def test_reloading_an_unsupported_language_keeps_the_document(studio, tmp_path, monkeypatch):
    window, errors, message_box = studio
    model = tmp_path / "draft.lpy"
    model.write_text(model_source(2))
    window.openfile(str(model))
    simulation = window.currentSimulation()
    original = window.codeeditor.getCode()
    window.authorsEdit.setText("Old author")
    model.write_text("%language: cpp\nAxiom: F(8)\n")
    os.utime(model, (simulation.mtime + 2, simulation.mtime + 2))
    monkeypatch.setattr(message_box, "warning", lambda *args: message_box.Yes)
    simulation.monitorfile()
    assert "backend 'cpp' is unavailable in Studio" in str(errors.pop())
    assert window.currentSimulation() is simulation
    assert window.codeeditor.getCode() == original
    assert not hasattr(simulation, "monitoring")

    legacy_credit = lpy.LpyParsing.InitialisationBeginTag + "\n__authors__ = 'New author'\n"
    invalid_source = "%language:\n" + model_source(9) + legacy_credit
    model.write_text(invalid_source)
    os.utime(model, (simulation.mtime + 2, simulation.mtime + 2))
    simulation.monitorfile()
    assert window.codeeditor.getCode().startswith("%language:\n")
    window.savefile()
    assert model.read_text() == invalid_source
    window.codeeditor.setPlainText("%language: python\n" + model_source(9) + legacy_credit)
    window.actionRun.trigger()
    assert simulation.tree[0].args == [9]
    assert not errors


def test_recovery_resolves_the_selected_backup_source(studio, tmp_path, monkeypatch):
    from openalea.lpy.gui import lpytmpfile

    window, errors, message_box = studio
    filename = tmp_path / "alternate.lcpp"
    filename.write_text("%language: cpp\n")
    backup = tmp_path / "#alternate.lcpp#"
    backup.write_text("%language: python\n" + model_source(6))
    monkeypatch.setattr(message_box, "warning", lambda *args: message_box.Ok)
    window.openfile(str(filename))
    assert window.currentSimulation().backend.language == "python"
    assert window.currentSimulation().isEdited()
    assert window.codeeditor.getCode().startswith("%language: python\n")

    temporary = tmp_path / "lpytmp_1.lpy"
    temporary.write_text("%language: python\n" + model_source(4))
    monkeypatch.setattr(lpytmpfile, "getPreviousTmpLpyFiles", lambda: [str(temporary)])
    window.recoverPreviousFiles()
    recovered = window.currentSimulation()
    assert recovered.backend.language == "python"
    assert recovered.fname is None
    assert recovered.isEdited()
    assert recovered.getBackupName() == str(temporary)
    window.actionRun.trigger()
    assert recovered.tree[0].args == [4]
    assert not errors
