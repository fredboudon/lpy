# SPDX-License-Identifier: GPL-2.0-or-later
import pytest

from openalea.lpy import Lsystem, LsystemCpp
from openalea.plantgl.all import BoundingBox


MODEL = """\
module ContractStep(value)
Axiom: ContractStep(1)
derivation length: 2
production:
ContractStep(value) --> ContractStep(value + 1)
interpretation:
ContractStep(value) --> F(value) GetPos(0, 0, 0)
"""

PYTHON_HOOKS = """\
from openalea.plantgl.all import Scene
def EndEach():
    if getIterationNb() == 1:
        Stop()
    return Scene()

def End():
    pass
"""

CPP_HOOKS = """\
void EndEach(DerivationEvent& event) {
    if (event.iteration == 1) event.stop();
    event.replaceScene(event.makeScene());
}

void End() {}
"""


@pytest.mark.parametrize(
    ("system_type", "outer_type", "extension", "hooks"),
    [
        pytest.param(Lsystem, LsystemCpp, ".lpy", PYTHON_HOOKS, id="python"),
        pytest.param(LsystemCpp, Lsystem, ".lcpp", CPP_HOOKS, id="cpp"),
    ],
)
def test_backend_model_lifecycle(tmp_path, system_type, outer_type, extension, hooks):
    source = tmp_path / ("model" + extension)
    source.write_text(hooks + MODEL, encoding="utf-8")
    invalid = tmp_path / ("invalid" + extension)
    invalid.write_text("Axiom: F(99)\nderivation length: -1\n", encoding="utf-8")
    outer, system = outer_type(), system_type()

    with outer.context():
        system.read(str(source))
        assert outer.isCurrent()

        first = system.derive()
        assert first[0].args == [2]
        assert system.context().getIterationNb() == 1
        assert not system.isRunning()
        assert not system.early_return
        assert outer.isCurrent()
        assert len(system.getLastComputedScene()) == 0

        with pytest.raises((ValueError, RuntimeError), match="[Dd]erivation [Ll]ength"):
            system.read(str(invalid))
        assert outer.isCurrent()
        assert not system.isRunning()
        assert system.getShortFilename() == source.name
        assert system.context().getIterationNb() == 1
        assert len(system.getLastComputedScene()) == 0

        final = system.derive(first, 1, 1)
        assert first[0].args == [2]
        assert final[0].args == [3]
        assert system.context().getIterationNb() == 2
        assert not system.isRunning()

        commands = system.applyInterpretationRules(final)
        assert commands[1].args == [0, 0, 0]
        rendered = system.renderScene(commands)
        assert BoundingBox(rendered[0].geometry).upperRightCorner.z == pytest.approx(3)
        assert commands[1].args == [0, 0, 0]
        system.applyTurtleQueries(commands)
        assert commands[1].args == pytest.approx([0, 0, 3])
        assert len(system.getLastComputedScene()) == 0
        assert outer.isCurrent()

        system.setCode("Axiom: F(5)\n")
        assert system.getLastComputedScene() is None
        assert system.nbTotalRules() == 0
        assert system.derive()[0].args == [5]
        assert outer.isCurrent()
