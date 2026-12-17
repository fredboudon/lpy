from pathlib import Path

import pytest

from test_studio_backend import studio, studio_app, wait_until


MODEL = """\
Axiom: X F
derivation length: 12
production:
X --> X F
"""

HIDE_AND_STOP = """\
void EndEach(DerivationEvent& event) {
    if (event.iteration == 2) event.frameDisplay(false);
    if (event.iteration == 3) event.stop();
}
"""


def open_model(window, tmp_path, source=MODEL):
    filename = tmp_path / "frames.lcpp"
    filename.write_text(source)
    window.openfile(filename)
    return window.currentSimulation()


def test_cpp_step_continues_and_rewind_resets_the_native_context(studio, tmp_path):
    window, errors, _ = studio
    simulation = open_model(window, tmp_path)

    window.actionStep.trigger()
    wait_until(lambda: not window.isRunning())
    model = simulation.lsystem
    assert str(simulation.tree) == "XF"
    assert simulation.nbiterations == 0

    for iteration in (1, 2):
        window.actionStep.trigger()
        wait_until(lambda: not window.isRunning())
        assert simulation.lsystem is model
        assert simulation.nbiterations == iteration
        assert len(window.viewer.scenes[-1]) == iteration + 1

    artifact = simulation.compilationCache[1]
    window.actionRewind.trigger()
    wait_until(lambda: not window.isRunning())
    assert simulation.compilationCache[1] is artifact
    assert simulation.lsystem is not model
    assert simulation.nbiterations == 0
    assert str(simulation.tree) == "XF"
    assert len(window.viewer.scenes[-1]) == 1
    assert not errors


def test_cpp_record_saves_hidden_frames_and_honors_native_stop(studio, tmp_path, monkeypatch):
    from openalea.plantgl.gui.qt.QtCore import QThread
    from openalea.plantgl.gui.qt.QtWidgets import QFileDialog

    window, errors, _ = studio
    simulation = open_model(window, tmp_path, HIDE_AND_STOP + MODEL)
    image = tmp_path / "forest.png"
    monkeypatch.setattr(QFileDialog, "getSaveFileName", lambda *args: (str(image), ""))
    saved = []

    def save(filename, suffix):
        assert QThread.currentThread() == window.thread()
        saved.append((Path(filename), suffix, len(window.viewer.scenes[-1])))

    monkeypatch.setattr(window.plotter, "save", save)
    window.actionRecord.trigger()
    wait_until(lambda: not window.isRunning())

    assert [len(scene) for scene in window.viewer.scenes] == [1, 2, 4]
    assert saved == [
        (tmp_path / f"forest-{index:02}.png", "png", shapes)
        for index, shapes in enumerate([1, 2, 2, 4])
    ]
    assert simulation.nbiterations == 3
    assert str(simulation.tree) == "XFFFF"
    assert not simulation.lsystem.context().isEarlyReturnEnabled()
    assert not simulation.lsystem.context().isAnimationEnabled()
    assert not errors


def test_stop_cancels_the_next_cpp_animation_frame(studio, tmp_path):
    window, errors, _ = studio
    simulation = open_model(window, tmp_path)
    simulation.timestep = 2000
    window.actionAnimate.trigger()
    wait_until(lambda: simulation.tree is not None)
    assert window.actionStop.isEnabled()
    assert window.isRunning()

    window.actionStop.trigger()
    assert not window.isRunning()
    assert simulation.nbiterations == 0
    assert len(window.viewer.scenes) == 1
    assert window.actionAnimate.isEnabled()
    assert not errors


def test_failed_cpp_frame_keeps_last_rendered_result(studio, tmp_path):
    window, errors, _ = studio
    hooks = """\
void PostDraw(const DerivationEvent& event) {
    if (event.iteration == 2) throw 1;
}
"""
    simulation = open_model(window, tmp_path, hooks + MODEL)
    simulation.timestep = 0
    window.actionAnimate.trigger()
    wait_until(lambda: not window.isRunning())

    assert len(errors) == 1
    assert simulation.nbiterations == 1
    assert str(simulation.tree) == "XFF"
    assert [len(scene) for scene in window.viewer.scenes] == [1, 2]
    assert window.actionAnimate.isEnabled()


@pytest.mark.parametrize("legacy_framebuffer", [False, True])
def test_integrated_view_snapshot_calls_the_current_viewer(studio, tmp_path, monkeypatch, legacy_framebuffer):
    from types import SimpleNamespace

    from openalea.lpy.gui import lpyview3d

    window, _, _ = studio
    snapshots = []

    def remember(filename):
        snapshots.append(filename)
        return True

    view = SimpleNamespace(repaint=lambda: snapshots.append("paint"))
    setattr(view, "grabFrameBuffer" if legacy_framebuffer else "grabFramebuffer",
            lambda: SimpleNamespace(save=remember))
    view.saveToSnapshot = lambda filename: lpyview3d.LpyView3D.saveToSnapshot(view, filename)
    path = str(tmp_path / "frame.png")
    # Give the plotter an integrated view without opening a native OpenGL window.
    monkeypatch.setattr(window.plotter, "parent", SimpleNamespace(use_own_view3D=True, view3D=view))
    window.plotter.save(path, "png")
    assert snapshots == ["paint", path]
