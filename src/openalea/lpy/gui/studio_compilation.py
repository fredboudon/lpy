"""Compile immutable model inputs off-thread and deliver actions on the Qt thread."""

from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass

from openalea.plantgl.gui.qt.QtCore import QTimer


@dataclass(frozen=True)
class SourceSnapshot:
    source: str
    filename: str
    generation: int


@dataclass
class PendingAction:
    snapshot: SourceSnapshot
    job: object
    future: object
    action: str
    options: dict
    recheck: bool = False


def _prepare(job, cached, continue_untracked=False):
    # No references to the window, editor, live engine or PlantGL on this thread.
    if cached is not None:
        if cached.isCurrent(job) or (continue_untracked and not cached.canTrackDependencies()):
            return cached
    job.compile()
    return job


class StudioCompilation:
    def __init__(self, window):
        self.window = window
        self.executor = ThreadPoolExecutor(max_workers=1, thread_name_prefix="lpy-compiler")
        self.pending = {}
        self._preparationMessage = None
        self.timer = QTimer(window)
        self.timer.setInterval(20)
        self.timer.timeout.connect(self.deliver)

    def start(self, simulation, action, **options):
        if simulation in self.pending:
            return
        simulation.backupEditedCode()
        source = self.window.simulationSource(simulation)
        filename = simulation.fname or ""
        snapshot = SourceSnapshot(source, filename, simulation.documentGeneration)
        job = simulation.backend.compilation_factory(source, filename)
        cached = None
        if simulation.compilationCache is not None:
            previous, artifact = simulation.compilationCache
            if (source, filename) == (previous.source, previous.filename):
                cached = artifact
        # If an artifact cannot be revalidated, Step still needs to advance
        # its current tree on the library that created it. Run starts a new build.
        future = self.executor.submit(_prepare, job, cached, simulation.resumesExecution(action))
        self.pending[simulation] = PendingAction(snapshot, job, future, action, options)
        self.window.updateSimulationActions(False)

    def cancel(self, simulation):
        request = self.pending.pop(simulation, None)
        if request is None:
            return
        if request.future is not None:
            request.job.cancel()
            request.future.cancel()
        else:
            simulation.cancelExecution()
        self.refresh()

    def leave(self, simulation):
        request = self.pending.get(simulation)
        if request is None:
            return
        if request.future is None:
            self.cancel(simulation)
        else:
            # Headers or the toolchain may change while this tab is in the background.
            request.recheck = True

    def shutdown(self):
        for simulation in list(self.pending):
            self.cancel(simulation)
        self.timer.stop()
        self.executor.shutdown(wait=False, cancel_futures=True)

    def watch(self, simulation):
        request = self.pending.get(simulation)
        status = self.window.statusBar()
        if request is not None and request.future is not None:
            self._preparationMessage = f"Preparing {simulation.backend.label} model…"
            status.showMessage(self._preparationMessage)
            self.timer.start()
        else:
            self.timer.stop()
            if status.currentMessage() == self._preparationMessage:
                status.clearMessage()

    def refresh(self):
        self.window.updateSimulationActions(not self.window.isRunning())

    def deliver(self):
        # A background tab retains its completed preparation. Only its own active
        # editor may show diagnostics, start a derivation or touch the viewer.
        window = self.window
        if window.currentSimulationId is None or window.legacyTaskRunning():
            return
        simulation = window.currentSimulation()
        request = self.pending.get(simulation)
        if request is None or request.future is None or not request.future.done():
            return
        snapshot = request.snapshot
        if (simulation.documentGeneration != snapshot.generation
                or (simulation.fname or "") != snapshot.filename
                or window.simulationSource(simulation) != snapshot.source):
            self.cancel(simulation)
            return
        try:
            artifact = request.future.result()
            if request.recheck:
                request.recheck = False
                request.job = simulation.backend.compilation_factory(snapshot.source, snapshot.filename)
                request.future = self.executor.submit(_prepare, request.job, artifact)
                return
            request.future = None
            self.watch(simulation)
            cached = simulation.compilationCache
            resume = (cached is not None and cached[1] is artifact
                      and simulation.resumesExecution(request.action))
            if resume:
                model = simulation.lsystem
            elif cached is not None and cached[1] is artifact:
                # A fresh library resets ordinary C++ globals, but the
                # document's explicitly managed values survive Run/Rewind.
                model = artifact.load(simulation.lsystem.runtimeParameterValues())
            else:
                model = artifact.load()

            def done():
                if simulation.lsystem is model:
                    simulation.compilationCache = (snapshot, artifact)
                if self.pending.get(simulation) is request:
                    del self.pending[simulation]
                self.refresh()

            if self.pending.get(simulation) is not request:
                return
            window.codeeditor.clearErrorHightlight()
            simulation.isTextEdited()
            if self.pending.get(simulation) is not request:
                return
            simulation.executeAction(request.action, model, not resume, done, **request.options)
        except Exception:
            if self.pending.get(simulation) is request:
                del self.pending[simulation]
                self.refresh()
                window.graberror()
