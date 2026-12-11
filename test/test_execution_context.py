# SPDX-License-Identifier: GPL-2.0-or-later
import pytest

from openalea import lpy
from openalea.lpy import LsystemCpp, MatchingEngineCpp


@pytest.mark.parametrize("system_type", [lpy.Lsystem, LsystemCpp])
def test_matching_modes_follow_nested_contexts(system_type):
    code = """\
module MatchTrunk, MatchBranch, MatchLeaf, MatchResult
Axiom: MatchTrunk [ MatchBranch ] MatchLeaf
production:
MatchTrunk < MatchLeaf --> MatchResult
"""
    axial, flat = system_type(), system_type()
    axial.setCode(code)
    flat.setCode(code)
    assert axial.context().options.setSelection("String matching", "As AxialTree")
    assert flat.context().options.setSelection("String matching", "As String")
    with axial.context():
        assert axial.derive()[-1].name == "MatchResult"
        # A deferred selection on the already current context does not go
        # live while leaving the nested context, even when it raises.
        assert axial.context().options.setSelection("String matching", "As String")
        with pytest.raises(RuntimeError, match="nested"):
            with flat.context():
                assert flat.derive()[-1].name == "MatchLeaf"
                raise RuntimeError("nested")
        assert axial.isCurrent()
        assert axial.derive()[-1].name == "MatchResult"
        assert axial.context().options.activateSelection("String matching")
        assert axial.derive()[-1].name == "MatchLeaf"


def test_failed_python_reload_restores_matching_selection_and_active_mode():
    system = lpy.Lsystem()
    source = """\
module MatchTrunk, MatchBranch, MatchLeaf, MatchResult
Axiom: MatchTrunk [ MatchBranch ] MatchLeaf
production:
MatchTrunk < MatchLeaf --> MatchResult
endlsystem
"""
    system.setCode(source)
    context = system.context()
    assert context.options.setSelection("String matching", "As AxialTree")
    with context:
        with pytest.raises(RuntimeError, match="matching rollback"):
            system.setCode(source + """\
###### INITIALISATION ######
def __initialiseContext__(context):
    context.options.activate("String matching", "As String")
    raise RuntimeError("matching rollback")
""")
        assert context.options.find("String matching").currentValue() == "As AxialTree"
        assert system.derive()[-1].name == "MatchResult"


def test_native_inheritance_override_is_used_by_parallel_matching():
    code = """\
module MatchParent(int value)
module MatchChild: base = MatchParent
module MatchResult(int value)
Axiom: MatchChild(1) MatchChild(2) MatchChild(3) MatchChild(4)
production:
MatchParent(value):
    nproduce MatchResult(value)
    produce MatchResult(value + 10)
"""
    inherited, fallback = LsystemCpp(), LsystemCpp()
    for system in (inherited, fallback):
        system.setCode(code)
        system.setProductionRuleParallelizable(0)
    assert inherited.context().options.setSelection("Module inheritance", "Enabled")

    previous = MatchingEngineCpp.isInheritanceModuleMatchingActivated()
    MatchingEngineCpp.setInheritanceModuleMatchingActivated(False)
    try:
        fallback.productionThreadCount = 4
        with fallback.context():
            assert [mod.name for mod in fallback.derive()] == ["MatchChild"] * 4
            for threads in (1, 4):
                inherited.productionThreadCount = threads
                assert [(mod.name, mod.args) for mod in inherited.derive()] == [
                    ("MatchResult", [value]) for value in (1, 11, 2, 12, 3, 13, 4, 14)
                ]
            assert [mod.name for mod in fallback.derive()] == ["MatchChild"] * 4

        MatchingEngineCpp.setInheritanceModuleMatchingActivated(True)
        assert [mod.name for mod in fallback.derive()] == ["MatchResult"] * 8
        assert fallback.context().options.setSelection("Module inheritance", "Disabled")
        assert [mod.name for mod in fallback.derive()] == ["MatchChild"] * 4
        assert MatchingEngineCpp.isInheritanceModuleMatchingActivated()
    finally:
        MatchingEngineCpp.setInheritanceModuleMatchingActivated(previous)


@pytest.mark.parametrize("system_type", [lpy.Lsystem, LsystemCpp])
def test_plot_reentry_rejected_and_execution_state_released_on_exception(system_type):
    system = system_type()
    other = system_type()
    system.setCode("Axiom: F(1)")
    other.setCode("Axiom: F(2)")

    class Plotter:
        def plot(self, scene):
            assert system.isRunning()
            assert not other.isRunning()
            with pytest.raises(ValueError, match="Concurrent Access"):
                system.derive()
            assert other.derive()[0].args == [2]
            raise RuntimeError("plot failed")

    lpy.registerPlotter(Plotter())
    try:
        with pytest.raises(RuntimeError, match="plot failed"):
            system.plot(system.axiom)
    finally:
        lpy.cleanPlotter()
    assert not system.isRunning()
    assert system.derive()[0].args == [1]


def test_python_force_release_requests_stop_and_keeps_running_guard():
    system = lpy.Lsystem()
    system.setCode("""\
def EndEach():
    __lsystem__.forceRelease()
    assert __lsystem__.isRunning()
Axiom: A
derivation length: 3
production:
A --> AB
""")
    assert str(system.derive()) == "AB"
    assert not system.isRunning()
    assert not system.early_return
