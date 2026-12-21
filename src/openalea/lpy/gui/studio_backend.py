"""Backend registration and language selection for Studio documents."""

from dataclasses import dataclass
from enum import Enum, auto
from typing import Optional, TYPE_CHECKING

from openalea.lpy import resolve_model_language

if TYPE_CHECKING:
    from .simulation import AbstractSimulation


class StudioCapability(Enum):
    RUN = auto()
    STEP = auto()
    ITERATE = auto()
    STEP_INTERPRETATION = auto()
    ANIMATE = auto()
    REWIND = auto()
    RECORD = auto()
    DEBUG = auto()
    PROFILE = auto()
    EXECUTE_IN_SHELL = auto()
    CANCEL = auto()
    RUNTIME_PARAMETERS = auto()


@dataclass(frozen=True)
class StudioBackend:
    language: str
    template: str
    simulation_type: type["AbstractSimulation"]
    capabilities: frozenset[StudioCapability]
    label: str = "Python"
    extension: str = ".lpy"
    editor_mode: str = "python"
    encoding: Optional[str] = None
    threaded_run: bool = True
    compilation_factory: Optional[type] = None

    @property
    def file_filter(self):
        return f"{self.label} Models (*{self.extension})"


class StudioBackendRegistry:
    """Map core language identifiers to the adapters available in Studio."""

    def __init__(self, default: StudioBackend):
        self.default = default
        self._backends = {default.language: default}

    def register(self, backend: StudioBackend):
        if backend.language in self._backends:
            raise ValueError(f"Studio backend '{backend.language}' is already registered")
        self._backends[backend.language] = backend

    def __iter__(self):
        return iter(self._backends.values())

    def open_filter(self):
        patterns = " ".join(f"*{backend.extension}" for backend in self)
        return ";;".join([f"L-Py Models ({patterns})", *(backend.file_filter for backend in self), "All Files (*)"])

    def resolve(self, source, filename="", fallback=None):
        language = resolve_model_language(source, filename, fallback or self.default.language)
        return self._get_backend(language, filename)

    def resolve_for_editor(self, source, filename):
        """Return the adapter and whether the language permits model initialization."""
        try:
            language = resolve_model_language(source, filename, self.default.language)
        except ValueError:
            # Keep invalid buffers editable when their suffix has a Studio adapter.
            # Their raw source can be repaired before running model initialization.
            language = resolve_model_language("", filename, self.default.language)
            if language not in self._backends:
                raise
            return self._backends[language], False
        return self._get_backend(language, filename), True

    def _get_backend(self, language, filename):
        if language not in self._backends:
            raise ValueError(f"{filename}: model backend '{language}' is unavailable in Studio")
        return self._backends[language]
