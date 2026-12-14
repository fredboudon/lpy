import os
from pathlib import Path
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


def test_saving_a_reloaded_invalid_header_keeps_the_raw_source(studio, tmp_path, monkeypatch):
    window, errors, message_box = studio
    model = tmp_path / "draft.lpy"
    model.write_text(model_source(2))
    window.openfile(str(model))
    simulation = window.currentSimulation()
    window.authorsEdit.setText("Old author")
    monkeypatch.setattr(message_box, "warning", lambda *args: message_box.Yes)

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


def test_cpp_example_can_be_edited_and_reopened_alongside_python(studio, tmp_path):
    window, errors, _ = studio
    python_file = tmp_path / "python.lpy"
    python_file.write_text(model_source(8))
    window.openfile(python_file)
    python = window.currentSimulation()

    example = Path(__file__).resolve().parents[1] / "share/examples/lcpp/branching.lcpp"
    cpp_file = tmp_path / "ramification été.lcpp"
    cpp_file.write_text(example.read_text(encoding="utf-8"), encoding="utf-8")
    window.openfile(cpp_file)
    cpp = window.currentSimulation()
    assert isinstance(cpp.lsystem, lpy.LsystemCpp)
    assert cpp.tree is None
    assert window.codeeditor.editorMode == "cpp"
    assert window.actionRun.isEnabled()
    assert not window.actionStep.isEnabled()
    assert not window.actionExecute.isEnabled()
    assert not window.scalarEditor.isEnabled()
    assert "lsystem" not in window.interpreter.locals

    window.with_thread = True
    window.actionRun.trigger()
    assert window.computationThread is None
    assert cpp.nbiterations == 5
    assert len(window.viewer.scenes[-1]) == 63
    window.with_thread = False

    changed = "// 枝・葉 🌿\n" + window.codeeditor.getSourceText().replace("derivation length: 5", "derivation length: 3")
    window.codeeditor.setPlainText(changed)
    window.documentNames.switchDocument.emit(python.index, cpp.index)
    assert window.currentSimulation() is cpp
    assert window.documentNames.currentIndex() == cpp.index
    window.savefile()
    assert cpp_file.read_text(encoding="utf-8") == changed
    assert python_file.read_text() == model_source(8)
    window.closeDocument()
    assert window.currentSimulation() is python
    assert window.actionStep.isEnabled()
    assert window.scalarEditor.isEnabled()
    window.actionRun.trigger()
    assert python.tree[0].args == [8]
    window.openfile(cpp_file)
    assert window.codeeditor.getSourceText() == changed
    window.actionRun.trigger()
    assert window.currentSimulation().nbiterations == 3
    assert len(window.viewer.scenes[-1]) == 15
    assert not errors


def test_new_cpp_model_save_as_and_open_filters(studio, tmp_path, monkeypatch):
    from openalea.plantgl.gui.qt.QtWidgets import QFileDialog

    window, errors, _ = studio
    action = next(action for action in window.menuFile.actions() if action.objectName() == "new_model_cpp")
    action.trigger()
    simulation = window.currentSimulation()
    assert simulation.backend.language == "cpp"
    assert window.codeeditor.getSourceText().startswith("%language: cpp\n")
    window.actionRun.trigger()
    assert simulation.tree[0].args == [1]

    def save_dialog(parent, caption, initial, filters):
        assert filters.split(";;")[0] == "C++ Models (*.lcpp)"
        return str(tmp_path / "枝"), filters.split(";;")[0]

    monkeypatch.setattr(QFileDialog, "getSaveFileName", save_dialog)
    window.saveas()
    saved = tmp_path / "枝.lcpp"
    assert saved.read_text(encoding="utf-8") == window.codeeditor.getSourceText()
    window.closeDocument()

    def open_dialog(parent, caption, initial, filters):
        assert "*.lpy *.lcpp" in filters
        return str(saved), "C++ Models (*.lcpp)"

    monkeypatch.setattr(QFileDialog, "getOpenFileName", open_dialog)
    window.openfile()
    assert window.currentSimulation().fname == str(saved)
    assert window.currentSimulation().backend.language == "cpp"
    assert not errors


def test_editing_language_preserves_document_and_undo(studio, tmp_path):
    from openalea.plantgl.gui.qt.QtGui import QTextCursor

    window, errors, _ = studio
    model = tmp_path / "same-tab.lpy"
    model.write_text(
        model_source("size") + lpy.LpyParsing.InitialisationBeginTag
        + "\n__authors__ = 'Original author'\n"
        + "def __initialiseContext__(context):\n"
        + "    context['__scalars__'] = [('size', 2, 0, 10)]\n"
        + "    context['size'] = 2\n"
    )
    window.openfile(model)
    original = window.currentSimulation()
    editor = window.codeeditor
    document = editor.document()
    cursor = editor.textCursor()
    cursor.select(QTextCursor.Document)
    native_source = "%language: cpp\n// 苗 🌱\n" + model_source(9)
    cursor.insertText(native_source)
    editor.setTextCursor(cursor)
    position = cursor.position()

    window.actionRun.trigger()
    native = window.currentSimulation()
    assert native is not original
    assert native.fname == original.fname
    assert native.backend.language == "cpp"
    assert native.tree[0].args == [9]
    assert editor.document() is document
    assert editor.getSourceText() == native_source
    assert editor.textCursor().position() == position
    assert document.isUndoAvailable()
    editor.undo()
    window.actionRun.trigger()
    python = window.currentSimulation()
    assert python is original
    assert python.backend.language == "python"
    assert python.tree[0].args == [2]
    assert editor.document() is document
    assert window.authorsEdit.toPlainText() == "Original author"
    window.savefile()
    assert "Original author" in model.read_text()
    assert window.actionStep.isEnabled()
    assert not errors


def test_reloading_switches_backend_and_uses_header_over_suffix(studio, tmp_path, monkeypatch):
    window, errors, message_box = studio
    model = tmp_path / "reload.lcpp"
    model.write_text(model_source(1))
    window.openfile(model)
    native = window.currentSimulation()
    other = tmp_path / "other.lpy"
    other.write_text(model_source(3))
    window.openfile(other)

    model.write_text("%language: python\n" + model_source(5))
    os.utime(model, (native.mtime + 2, native.mtime + 2))
    monkeypatch.setattr(message_box, "warning", lambda *args: message_box.Yes)
    window.changeDocument(native.index)
    python = window.currentSimulation()
    assert python.backend.language == "python"
    assert window.codeeditor.getCode().startswith("%language: python\n")
    assert window.actionStep.isEnabled()
    window.actionRun.trigger()
    assert python.tree[0].args == [5]

    window.changeDocument(window.getSimuIndex(str(other)))
    model.write_text(model_source(7))
    os.utime(model, (python.mtime + 2, python.mtime + 2))
    window.closeDocument()
    native = window.currentSimulation()
    assert native.backend.language == "cpp"
    assert not window.actionStep.isEnabled()
    window.actionRun.trigger()
    assert native.tree[0].args == [7]
    assert not errors


def test_cpp_parser_and_compiler_errors_use_original_editor_lines(studio, tmp_path, monkeypatch):
    window, errors, _ = studio
    model = tmp_path / "modèle fleurs.lcpp"
    model.write_text(model_source(2))
    window.openfile(model)
    window.actionRun.trigger()
    simulation = window.currentSimulation()
    tree = simulation.tree
    scene = window.viewer.scenes[-1]
    lines = []
    monkeypatch.setattr(window.codeeditor, "hightlightError", lines.append)

    def grab_error(exc_info=None, displayDialog=True):
        info = exc_info or sys.exc_info()
        errors.append(info[1])
        window.errorEvent(info, str(info[1]), displayDialog=False)

    monkeypatch.setattr(window, "graberror", grab_error)
    for source in (model_source(2).replace("length: 1", "length: broken"),
                   model_source(2).replace("Axiom: F(2)\n", "// code\nAxiom: F(missing_value)\n")):
        window.codeeditor.setPlainText(source)
        window.actionRun.trigger()
        assert str(model) in str(errors[-1])
        assert lines[-1] == 2
        assert simulation.tree is tree
        assert window.viewer.scenes[-1] is scene
        assert window.actionRun.isEnabled()
        assert not window.isRunning()

    window.codeeditor.setPlainText(model_source(4))
    window.actionRun.trigger()
    assert simulation.tree[0].args == [4]
    assert len(errors) == 2


def test_cancelled_close_save_and_existing_auto_suffix_preserve_both_sources(studio, tmp_path, monkeypatch):
    from openalea.plantgl.gui.qt.QtWidgets import QFileDialog

    window, errors, message_box = studio
    action = next(action for action in window.menuFile.actions() if action.objectName() == "new_model_cpp")
    action.trigger()
    simulation = window.currentSimulation()
    replacement = "// 編集中\n" + model_source(9)
    window.codeeditor.setPlainText(replacement)
    monkeypatch.setattr(message_box, "warning", lambda *args: message_box.Save)
    monkeypatch.setattr(QFileDialog, "getSaveFileName", lambda *args: ("", ""))
    window.closeDocument()
    assert window.currentSimulation() is simulation
    assert simulation.isEdited()

    destination = tmp_path / "forest.lcpp"
    destination.write_text(model_source(1))
    monkeypatch.setattr(QFileDialog, "getSaveFileName",
                        lambda *args: (str(destination.with_suffix("")), simulation.backend.file_filter))
    monkeypatch.setattr(message_box, "question", lambda *args: message_box.No)
    window.closeDocument()
    assert window.currentSimulation() is simulation
    assert simulation.fname is None
    assert window.codeeditor.getSourceText() == replacement
    assert destination.read_text() == model_source(1)
    assert not errors


def test_saving_background_native_tab_keeps_current_editor_state(studio, tmp_path):
    window, errors, _ = studio
    python_file = tmp_path / "readonly-python.lpy"
    python_file.write_text(model_source(2))
    window.openfile(python_file)
    python = window.currentSimulation()
    native_file = tmp_path / "native.lcpp"
    native_file.write_text(model_source(3))
    window.openfile(native_file)
    source = "// 保存\n" + model_source(5)
    window.codeeditor.setPlainText(source)
    window.changeDocument(python.index)
    python.readonly = True
    python.updateReadOnly()
    window.saveallfiles()
    assert window.codeeditor.isReadOnly()
    assert window.currentSimulation() is python
    assert native_file.read_text(encoding="utf-8") == source
    assert not errors


def test_failed_python_thread_setup_releases_studio(studio, monkeypatch):
    window, errors, _ = studio
    window.codeeditor.setPlainText(model_source(2))
    window.with_thread = True
    starts = []

    def start():
        starts.append(True)
        if len(starts) == 2:
            raise RuntimeError("viewer setup failed")

    monkeypatch.setattr(window.viewer, "start", start)
    window.actionRun.trigger()
    assert str(errors.pop()) == "viewer setup failed"
    assert window.computationThread is None
    assert not window.isRunning()
    assert window.actionRun.isEnabled()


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

    temporary = tmp_path / "lpytmp_1.lcpp"
    temporary.write_text("// 植物\n" + model_source(4), encoding="utf-8")
    monkeypatch.setattr(lpytmpfile, "getPreviousTmpLpyFiles", lambda: [str(temporary)])
    window.recoverPreviousFiles()
    recovered = window.currentSimulation()
    assert recovered.backend.language == "cpp"
    assert recovered.fname is None
    assert recovered.isEdited()
    assert recovered.getBackupName() == str(temporary)
    window.actionRun.trigger()
    assert recovered.tree[0].args == [4]
    assert not errors
