"""Backend registration and language selection for Studio documents."""

from dataclasses import dataclass
from enum import Enum, auto
from typing import TYPE_CHECKING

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


@dataclass(frozen=True)
class StudioBackend:
    language: str
    template: str
    simulation_type: type["AbstractSimulation"]
    capabilities: frozenset[StudioCapability]


class StudioBackendRegistry:
    """Map core language identifiers to the adapters available in Studio."""

    def __init__(self, default: StudioBackend):
        self.default = default
        self._backends = {default.language: default}

    def register(self, backend: StudioBackend):
        if backend.language in self._backends:
            raise ValueError(f"Studio backend '{backend.language}' is already registered")
        self._backends[backend.language] = backend

    def resolve_for_editor(self, source: str, filename):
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
        if language not in self._backends:
            raise ValueError(f"{filename}: model backend '{language}' is unavailable in Studio")
        return self._backends[language], True
