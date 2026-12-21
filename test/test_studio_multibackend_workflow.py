"""Cross-backend Studio workflows over complete saved documents."""

from pathlib import Path
from shutil import copyfile

from openalea import lpy

from test_studio_backend import model_source, run_model, studio, studio_app


def test_save_all_mixed_tabs_and_reload_equivalent_models(studio, tmp_path):
    from openalea.plantgl import all as pgl
    from openalea.lpy.lsysparameters.native import load_cpp_model, sidecar_path

    window, errors, _ = studio
    python_file = tmp_path / "legacy.lcpp"
    python_file.write_text(
        "%language: python\n" + model_source("width")
        + lpy.LpyParsing.InitialisationBeginTag
        + "\ndef __initialiseContext__(context):\n"
          "    context['__scalars__'] = [('width', 3, 0, 10)]\n"
          "    context['width'] = 3\n",
        encoding="utf-8",
    )
    example = Path(__file__).resolve().parents[1] / "share/examples/lcpp/graphic_parameters.lcpp"
    cpp_file = tmp_path / "plants.lpy"
    cpp_file.write_text(
        "%language: cpp\nLPY_PARAMETER(double, gain, 1.0);\n"
        + example.read_text(encoding="utf-8").replace("growth(0.5)", "growth(0.5) * gain"),
        encoding="utf-8",
    )
    copyfile(sidecar_path(example), sidecar_path(cpp_file))

    window.openfile(python_file)
    python = window.currentSimulation()
    window.openfile(cpp_file)
    native = window.currentSimulation()
    run_model(window)
    assert native.tree[0].args == [2.0]
    assert len(window.viewer.scenes[-1]) == 2

    editor = window.scalarEditor
    editor.commitValue(editor.scalarmap["gain"][2], 1.5)
    objects = window.runtimeObjectEditor
    rust = (169, 75, 35)
    objects.publish("paint", objects.revision, pgl.Material(pgl.Color3(*rust), 1.0))
    assert native.isEdited()

    window.changeDocument(python.index)
    assert not objects.parameters
    assert window.interpreter.locals["lsystem"] is python.lsystem
    window.authorsEdit.setText("Legacy metadata")
    run_model(window)
    assert python.tree[0].args == [3]
    assert len(window.viewer.scenes[-1]) == 1

    # Save the graphical/scalar edits from the background C++ tab.
    window.saveallfiles()
    assert window.currentSimulation() is python
    assert not python.isEdited() and not native.isEdited()
    assert not sidecar_path(python_file).exists()

    window.closeDocument(native.index)
    window.closeDocument(python.index)
    window.openfile(cpp_file)
    reopened_native = window.currentSimulation()
    run_model(window)
    rendered = window.viewer.scenes[-1]
    headless = load_cpp_model(cpp_file)
    derived = headless.derive()
    assert reopened_native.tree[0].args == derived[0].args == [3.0]
    standalone_scene = headless.sceneInterpretation(derived)
    assert len(rendered) == len(standalone_scene) == 2
    assert [tuple(shape.appearance.ambient) for shape in rendered] == [rust, rust]
    assert [tuple(shape.appearance.ambient) for shape in standalone_scene] == [rust, rust]

    window.openfile(python_file)
    reopened_python = window.currentSimulation()
    run_model(window)
    standalone_python = lpy.load_model(python_file)
    assert reopened_python.tree[0].args == standalone_python.derive()[0].args == [3]
    assert window.authorsEdit.toPlainText() == "Legacy metadata"
    assert not objects.parameters
    assert not errors


def test_studio_dispatches_resolved_third_backend_to_its_adapter(studio, tmp_path, monkeypatch):
    from openalea.lpy.gui import simulation, studio_backend

    class ThirdAdapter:
        def __init__(self, owner, index, *, backend):
            self.identity = owner, index, backend

        def loadFileSource(self, filename, source, recovered, initialize):
            self.source = filename, source, recovered, initialize

    window, _, _ = studio
    registry = studio_backend.StudioBackendRegistry(simulation.STUDIO_BACKENDS.default)
    backend = studio_backend.StudioBackend(
        language="third", template="", simulation_type=ThirdAdapter, capabilities=frozenset(),
        label="Third", extension=".lthird", encoding="utf-8",
    )
    registry.register(backend)
    monkeypatch.setattr(simulation, "STUDIO_BACKENDS", registry)
    # ModelLoaderRegistry is already exercised by its native backend fixture.
    # Here Studio receives the language identifier that the core resolved.
    monkeypatch.setattr(
        studio_backend, "resolve_model_language",
        lambda source, filename, fallback: "third" if filename.endswith(".lthird") else fallback,
    )
    model = tmp_path / "third.lthird"
    source = "%language: third\nλ\n"
    model.write_text(source, encoding="utf-8")

    adapter = simulation.create_simulation(window, 2, model)
    assert isinstance(adapter, ThirdAdapter)
    assert adapter.identity == (window, 2, backend)
    assert adapter.source == (str(model), source, False, True)
    assert backend.file_filter in registry.open_filter()
