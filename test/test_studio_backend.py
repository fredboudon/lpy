import os
from pathlib import Path
import sys
import shutil
import shlex
from time import monotonic, sleep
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


@pytest.fixture(scope="session")
def studio_app():
    with pytest.MonkeyPatch.context() as environment:
        environment.setenv("QT_QPA_PLATFORM", "offscreen")
        widgets = pytest.importorskip("openalea.plantgl.gui.qt.QtWidgets")
        yield widgets.QApplication.instance() or widgets.QApplication([])


@pytest.fixture
def studio(monkeypatch, tmp_path, studio_app):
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

    monkeypatch.chdir(tmp_path)
    monkeypatch.setattr(
        module.settings, "getSettings",
        lambda: QSettings(str(tmp_path / "studio.ini"), QSettings.IniFormat),
    )
    window = module.LPyWindow(withinterpreter=False)
    window.viewer = Viewer()
    window.viewAbortFunc = SimpleNamespace(reset=lambda: None, shouldAbort=lambda: None)
    window.interpreter = SimpleNamespace(locals={})
    errors = []
    monkeypatch.setattr(window, "graberror", lambda: errors.append(sys.exc_info()[1]))
    window.fileBackupEnabled = False
    window.codeBackupEnabled = False
    window.with_thread = False
    yield window, errors, qtwidgets.QMessageBox
    window.end(force=True)
    lpy.cleanPlotter()
    studio_app.processEvents()


def wait_until(predicate):
    from openalea.plantgl.gui.qt.QtWidgets import QApplication

    deadline = monotonic() + 40
    while not predicate():
        assert monotonic() < deadline, "Studio did not reach the expected state"
        QApplication.processEvents()
        sleep(0.005)


def run_model(window):
    window.actionRun.trigger()
    wait_until(lambda: not window.isRunning())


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
    assert window.actionStep.isEnabled()
    assert not window.actionExecute.isEnabled()
    assert not window.scalarEditor.isEnabled()
    assert "lsystem" not in window.interpreter.locals

    window.with_thread = True
    run_model(window)
    assert window.computationThread is None
    assert cpp.nbiterations == 5
    original_tree, original_scene = cpp.tree, window.viewer.scenes[-1]
    assert len(original_scene) == 63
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
    del cpp
    assert original_tree[0].args == [5]
    assert len(original_scene) == 63
    assert window.currentSimulation() is python
    assert window.actionStep.isEnabled()
    assert window.scalarEditor.isEnabled()
    run_model(window)
    assert python.tree[0].args == [8]
    window.openfile(cpp_file)
    assert window.codeeditor.getSourceText() == changed
    run_model(window)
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
    run_model(window)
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

    run_model(window)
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
    run_model(window)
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
    run_model(window)
    assert python.tree[0].args == [5]

    window.changeDocument(window.getSimuIndex(str(other)))
    model.write_text(model_source(7))
    os.utime(model, (python.mtime + 2, python.mtime + 2))
    window.closeDocument()
    native = window.currentSimulation()
    assert native.backend.language == "cpp"
    assert window.actionStep.isEnabled()
    run_model(window)
    assert native.tree[0].args == [7]
    assert not errors


def test_cpp_parser_and_compiler_errors_use_original_editor_lines(studio, tmp_path, monkeypatch):
    window, errors, _ = studio
    model = tmp_path / "modèle fleurs.lcpp"
    model.write_text(model_source(2))
    window.openfile(model)
    run_model(window)
    simulation = window.currentSimulation()
    compiled = simulation.lsystem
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
        run_model(window)
        assert str(model) in str(errors[-1])
        assert lines[-1] == 2
        assert simulation.lsystem is compiled
        assert compiled.derive()[0].args == [2]
        assert simulation.tree is tree
        assert window.viewer.scenes[-1] is scene
        assert window.actionRun.isEnabled()
        assert not window.isRunning()

    window.codeeditor.setPlainText(model_source(4))
    run_model(window)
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
    run_model(window)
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
    run_model(window)
    assert recovered.tree[0].args == [4]
    assert not errors


def write_compiler_gate(driver, compiler, calls, release, python):
    # Conda-build's test prefix can exceed the kernel's shebang length limit.
    # A short POSIX shebang plus exec also supports interpreter paths with spaces.
    script = (
        "import os, sys, time\n"
        f"if '-E' in sys.argv: os.execv({compiler!r}, [{compiler!r}, *sys.argv[1:]])\n"
        f"with open({str(calls)!r}, 'a') as log: log.write('compile\\n')\n"
        "deadline = time.monotonic() + 30\n"
        f"while not os.path.exists({str(release)!r}):\n"
        "    if time.monotonic() > deadline: sys.exit(1)\n"
        "    time.sleep(0.01)\n"
        f"os.execv({compiler!r}, [{compiler!r}, *sys.argv[1:]])\n"
    )
    driver.write_text(f'#!/bin/sh\nexec {shlex.quote(python)} -c {shlex.quote(script)} "$@"\n', encoding="utf-8")
    driver.chmod(0o755)


@pytest.fixture
def compiler_gate(tmp_path, monkeypatch):
    """Hold the real compiler at a deterministic point while Qt processes events."""
    if os.name == 'nt':
        pytest.skip("This compiler driver fixture uses a POSIX executable script")
    compiler = shutil.which(os.environ.get("CXX", "c++"))
    assert compiler
    calls = tmp_path / "compiler calls"
    release = tmp_path / "release compiler"
    driver = tmp_path / "c++"
    write_compiler_gate(driver, compiler, calls, release, sys.executable)
    monkeypatch.setenv("CXX", str(driver))
    try:
        yield calls, release
    finally:
        release.touch()


@pytest.mark.skipif(os.name == "nt", reason="Uses a POSIX compiler wrapper")
def test_compiler_gate_supports_long_interpreter_paths(tmp_path, monkeypatch):
    compiler = shutil.which(os.environ.get("CXX", "c++"))
    assert compiler
    directory = tmp_path / ("placeholder" * 14) / ("placeholder" * 14)
    directory.mkdir(parents=True)
    python = directory / "python with spaces"
    python.write_text(f'#!/bin/sh\nexec {shlex.quote(sys.executable)} "$@"\n', encoding="utf-8")
    python.chmod(0o755)
    assert len(os.fsencode(python)) > 256
    calls, release, driver = (tmp_path / name for name in ("compiler calls", "release compiler", "c++"))
    release.touch()
    write_compiler_gate(driver, compiler, calls, release, str(python))
    monkeypatch.setenv("CXX", str(driver))
    job = lpy.CppCompilation(model_source(3), "")
    job.compile()
    assert job.load().axiom[0].args == [3]
    assert calls.read_text().splitlines() == ["compile"]


@pytest.mark.parametrize("operation", ["edit", "stop", "close", "save_as"])
def test_pending_compile_can_be_invalidated(studio, compiler_gate, operation, tmp_path):
    window, errors, _ = studio
    calls, release = compiler_gate
    path = tmp_path / "first.lcpp"
    path.write_text(model_source(1))
    window.openfile(path)
    native = window.currentSimulation()
    window.actionRun.trigger()
    wait_until(calls.exists)
    assert window.actionStop.isEnabled()
    assert window.documentNames.isEnabled() and window.actionClose.isEnabled()
    future = window.compilation.pending[native].future
    if operation == "edit":
        window.codeeditor.setPlainText(model_source(9))
    elif operation == "stop":
        window.actionStop.trigger()
    elif operation == "save_as":
        native.saveNamedDocument(str(tmp_path / "second.lcpp"))
    else:
        window.closeDocument()
    assert not window.isRunning()
    wait_until(future.done)
    assert native.tree is None
    assert not window.viewer.scenes and not errors
    release.touch()
    if operation != "close":
        run_model(window)
        assert native.tree[0].args == [9 if operation == "edit" else 1]
        assert not errors


def test_background_compile_is_delivered_to_its_own_tab(studio, compiler_gate, tmp_path):
    from openalea.plantgl.gui.qt.QtCore import QTimer

    window, errors, _ = studio
    calls, release = compiler_gate
    path = tmp_path / "background.lcpp"
    path.write_text(model_source(6))
    window.openfile(path)
    native = window.currentSimulation()
    window.actionRun.trigger()
    # This timer can fire while the real native binding is waiting for the compiler.
    ticks = []
    wait_until(calls.exists)
    QTimer.singleShot(0, lambda: ticks.append(True))
    wait_until(lambda: ticks)
    future = window.compilation.pending[native].future
    assert not future.done()
    window.newfile()
    window.codeeditor.setPlainText(model_source(3))
    run_model(window)
    python_scene = window.viewer.scenes[-1]
    release.touch()
    wait_until(future.done)
    assert native.tree is None
    assert window.viewer.scenes[-1] is python_scene
    window.changeDocument(native.index)
    wait_until(lambda: not window.isRunning())
    assert native.tree[0].args == [6]
    assert len(calls.read_text().splitlines()) == 1
    assert not errors


def test_compiler_cache_tracks_included_headers(studio, compiler_gate, tmp_path):
    window, errors, _ = studio
    calls, release = compiler_gate
    release.touch()
    header = tmp_path / "model values.hpp"
    nested = tmp_path / "nested values.hpp"
    header.write_text(f'#include "{nested.name}"\n')
    nested.write_text("#define LENGTH 2\n")
    model = tmp_path / "cache.lcpp"
    model.write_text(f'#include "{header}"\n' + model_source("LENGTH"))
    window.openfile(model)
    simulation = window.currentSimulation()
    run_model(window)
    previous = simulation.compilationCache[1]
    tree, scene = simulation.tree, window.viewer.scenes[-1]
    run_model(window)
    assert simulation.compilationCache[1] is previous
    assert len(calls.read_text().splitlines()) == 1
    old_time = nested.stat()
    nested.write_text("#define LENGTH 8\n")
    os.utime(nested, ns=(old_time.st_atime_ns, old_time.st_mtime_ns))
    run_model(window)
    assert simulation.compilationCache[1] is not previous
    assert simulation.tree[0].args == [8] and tree[0].args == [2]
    assert len(scene) == 1
    assert len(calls.read_text().splitlines()) == 2
    assert not errors


def test_python_simulation_controls_after_cpp_tab(studio, tmp_path):
    window, errors, _ = studio
    cpp = tmp_path / "cpp.lcpp"
    cpp.write_text(model_source(6))
    window.openfile(cpp)
    window.newfile()
    window.codeeditor.setPlainText(
        "module Grow(x)\nAxiom: Grow(1)\nderivation length: 3\nproduction:\n"
        "Grow(x) --> Grow(x+1)\ninterpretation:\nGrow(x) --> F(x)\nendlsystem\n"
    )
    simulation = window.currentSimulation()
    simulation.timestep = 0
    window.fitAnimationView = False
    for action, step, value in ((window.actionRun, 3, 4), (window.actionRewind, 0, 1),
                                (window.actionStep, 1, 2), (window.actionAnimate, 3, 4)):
        action.trigger()
        assert (simulation.nbiterations, simulation.tree[0].args) == (step, [value])
    assert not errors


def test_native_diagnostic_skips_warnings_and_notes(studio, tmp_path):
    window, _, _ = studio
    model = tmp_path / "flower.lcpp"
    model.write_text(model_source(2))
    window.openfile(model)
    simulation = window.currentSimulation()
    for location in (f"{model}:3:7: error: invalid value", f"{model}(3,7): error C1: invalid value"):
        line, message = simulation.errorDiagnostic(RuntimeError(
            f"{model}:1:2: warning: preceding warning\n{model}:2:3: note: a note\n{location}"
        ))
        assert line == 3 and "invalid value" in message
    line, message = simulation.errorDiagnostic(RuntimeError("header.hpp:3:5: error: external value"))
    assert line is None and "header.hpp:3" in message


def test_latest_request_wins_when_previous_compiler_is_stopping(studio, compiler_gate, tmp_path):
    window, errors, _ = studio
    calls, release = compiler_gate
    path = tmp_path / "successive.lcpp"
    path.write_text(model_source("undefined_name"))
    window.openfile(path)
    simulation = window.currentSimulation()
    window.actionRun.trigger()
    wait_until(calls.exists)
    window.codeeditor.setPlainText(model_source(7))
    window.actionRun.trigger()
    release.touch()
    wait_until(lambda: not window.isRunning())
    assert simulation.tree[0].args == [7]
    assert len(window.viewer.scenes) == 1
    assert not errors


def test_window_close_reaps_compilation_without_publication(studio, compiler_gate, tmp_path):
    window, errors, _ = studio
    calls, _ = compiler_gate
    path = tmp_path / "closing.lcpp"
    path.write_text(model_source(1))
    window.openfile(path)
    simulation = window.currentSimulation()
    window.actionRun.trigger()
    wait_until(calls.exists)
    future = window.compilation.pending[simulation].future
    window.end(force=True)
    wait_until(future.done)
    assert simulation.tree is None
    assert not window.compilation.pending and not window.compilation.timer.isActive()
    assert not errors


def test_run_restarts_native_globals_without_recompiling(studio, compiler_gate, tmp_path):
    window, errors, _ = studio
    calls, release = compiler_gate
    release.touch()
    model = tmp_path / "restart.lcpp"
    model.write_text("int counter = 0;\nAxiom: F(0)\nderivation length: 1\nproduction:\nF(x) --> F(++counter)\n")
    window.openfile(model)
    simulation = window.currentSimulation()
    for _ in range(2):
        run_model(window)
        assert simulation.tree[0].args == [1]
    assert len(calls.read_text().splitlines()) == 1
    assert not errors


def test_cache_notices_a_new_higher_priority_include(studio, compiler_gate, tmp_path, monkeypatch):
    window, errors, _ = studio
    calls, release = compiler_gate
    release.touch()
    first, second = tmp_path / "first", tmp_path / "second"
    first.mkdir()
    second.mkdir()
    monkeypatch.setenv("CPLUS_INCLUDE_PATH", os.pathsep.join(map(str, (first, second))))
    name = "studio-test-length.hpp"
    (second / name).write_text("#define LENGTH 2\n")
    model = tmp_path / "search-path.lcpp"
    model.write_text(f"#include <{name}>\n" + model_source("LENGTH"))
    window.openfile(model)
    simulation = window.currentSimulation()
    run_model(window)
    assert simulation.tree[0].args == [2]
    (first / name).write_text("#define LENGTH 9\n")
    run_model(window)
    assert simulation.tree[0].args == [9]
    assert len(calls.read_text().splitlines()) == 2
    assert not errors


def test_background_build_rechecks_headers_before_publication(studio, compiler_gate, tmp_path):
    window, errors, _ = studio
    calls, release = compiler_gate
    header = tmp_path / "changing_background.hpp"
    header.write_text("#define LENGTH 2\n")
    model = tmp_path / "background-cache.lcpp"
    model.write_text(f'#include "{header.as_posix()}"\n' + model_source("LENGTH"))
    window.openfile(model)
    simulation = window.currentSimulation()
    window.actionRun.trigger()
    wait_until(calls.exists)
    future = window.compilation.pending[simulation].future
    window.newfile()
    header.write_text("#define LENGTH 9\n")
    release.touch()
    wait_until(future.done)
    assert simulation.tree is None
    window.changeDocument(simulation.index)
    wait_until(lambda: not window.isRunning())
    assert simulation.tree[0].args == [9]
    assert len(calls.read_text().splitlines()) == 2
    assert not errors


def test_runtime_parameters_survive_same_artifact_restart_and_rewind(studio, compiler_gate, tmp_path):
    window, errors, _ = studio
    calls, release = compiler_gate
    release.touch()
    source = (
        "LPY_PARAMETER(double, gain, 2.0);\n"
        "Axiom: F(gain)\nderivation length: 2\nproduction:\n"
        "F(x) --> F(x + gain)\n"
    )
    path = tmp_path / "hot_parameters.lcpp"
    path.write_text(source)
    window.openfile(path)
    simulation = window.currentSimulation()
    run_model(window)
    artifact = simulation.compilationCache[1]
    assert simulation.tree[0].args == [6.0]
    simulation.lsystem.setRuntimeParameter("gain", 4.0)
    assert simulation.tree[0].args == [6.0]

    window.actionRewind.trigger()
    wait_until(lambda: not window.isRunning())
    assert simulation.tree[0].args == [4.0]
    assert simulation.lsystem.runtimeParameter("gain") == 4.0
    assert simulation.compilationCache[1] is artifact

    window.actionStep.trigger()
    wait_until(lambda: not window.isRunning())
    assert simulation.tree[0].args == [8.0]
    run_model(window)
    assert simulation.tree[0].args == [12.0]
    assert simulation.lsystem.runtimeParameter("gain") == 4.0
    assert len(calls.read_text().splitlines()) == 1

    # A new artifact defines a new schema/defaults: do not inject values from
    # the previous source, even if a parameter happens to have the same name.
    window.codeeditor.setPlainText(source.replace("2.0", "3.0"))
    run_model(window)
    assert simulation.tree[0].args == [9.0]
    assert simulation.lsystem.runtimeParameter("gain") == 3.0
    assert simulation.compilationCache[1] is not artifact
    assert len(calls.read_text().splitlines()) == 2
    assert not errors
