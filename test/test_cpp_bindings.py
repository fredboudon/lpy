import pytest

from openalea import lpy
from openalea.lpy import (
    IteratorCaptureCpp,
    MatchModuleCpp,
    MatchingEngineCpp,
    Module,
    ModuleClass,
    ModuleClassTable,
    ModuleFilterCpp,
    ModuleStringCpp,
    ParamModuleCpp,
    PatternArgumentCpp,
    PatternModuleCpp,
    PatternStringCpp,
    PatternVariableCpp,
)


def test_cpp_modules_share_classes_and_preserve_typed_values():
    for duplicate in ("ModuleCpp", "ModuleClassCpp", "ModuleClassTableCpp"):
        assert not hasattr(lpy, duplicate)

    module = MatchModuleCpp("CppBindingValues", [True, -(2**63), 2**64 - 1, 1.25, "é\0x"])
    assert module.args == [True, -(2**63), 2**64 - 1, 1.25, "é\0x"]
    assert [type(value) for value in module.args] == [bool, int, int, float, str]
    assert isinstance(module, Module)
    declared = ModuleClassTable.get().find(module.mclass.id)
    assert isinstance(declared, ModuleClass)
    assert module.isinstance(declared)

    copy = MatchModuleCpp(module)
    copy[-1] = "copy"
    del copy[0]
    copy.prepend(False)
    assert copy[-1] == "copy" and copy[0] is False and module[0] is True
    with pytest.raises(IndexError):
        module[len(module)]
    with pytest.raises(OverflowError):
        module.append(2**64)
    with pytest.raises(OverflowError):
        module.append(-(2**63) - 1)
    with pytest.raises(TypeError):
        module.append(object())

    module.mclass.parameterNames = ["label"]
    assert module.getParameterPosition("label") == 4
    assert module.getParameter("label") == "é\0x"
    assert module.getNamedParameters() == {"label": "é\0x"}
    module.setParameter("label", "updated")
    assert module[-1] == "updated"
    packs = PatternModuleCpp(module.mclass, [PatternArgumentCpp.capture("*args"), PatternArgumentCpp.capture("**kwds")])
    assert MatchingEngineCpp.module_match(module, packs) == [[True, -(2**63), 2**64 - 1, 1.25], {"label": "updated"}]

    numeric = ParamModuleCpp("CppBindingNumeric", [1.5, 2])
    assert numeric.args == [1.5, 2.0]
    assert MatchModuleCpp(numeric).args == [1.5, 2.0]


def test_cpp_patterns_match_in_both_directions_and_keep_capture_positions():
    a = MatchModuleCpp("CppBindingA", [1])
    b = MatchModuleCpp("CppBindingA", [2])
    c = MatchModuleCpp("CppBindingC", [3])
    source = ModuleStringCpp((a, b, c))
    slot = PatternArgumentCpp.capture("value")
    assert isinstance(slot.getCapture(), PatternVariableCpp)
    assert slot.getCapture().varname() == "value"
    item = PatternModuleCpp(a.mclass, [slot])
    repeat = PatternModuleCpp("x", [PatternArgumentCpp.subpattern(PatternStringCpp(item)), PatternArgumentCpp.literal(2)])
    tail = PatternModuleCpp(c.mclass, [PatternArgumentCpp.capture("tail")])
    pattern = PatternStringCpp([repeat, tail])
    assert pattern.getVarNames() == ["value", "tail"]
    assert pattern.getFirstClassId() == [a.mclass.id]
    assert pattern.getLastClassId() == [c.mclass.id]
    assert MatchingEngineCpp.match(source, pattern) == [[1, 2], 3]
    assert MatchingEngineCpp.reverse_match(source, pattern) == [[1, 2], 3]

    exact = PatternModuleCpp(a.mclass, [PatternArgumentCpp.literal(1)])
    assert MatchingEngineCpp.module_match(a, exact) == []
    assert MatchingEngineCpp.module_match(b, exact) is None
    assert MatchingEngineCpp.module_match(MatchModuleCpp(a.mclass, [True]), exact) is None

    copy = PatternStringCpp(pattern)
    copy.setUnnamedVariable(1)
    assert copy.getVarNames() == ["value"]
    assert pattern.getVarNames() == ["value", "tail"]
    assert source[-1].args == [3]
    assert [module.args for module in source] == [[1], [2], [3]]


def test_cpp_axial_filter_and_native_capture_objects():
    start = MatchModuleCpp("CppBindingRoot")
    skip = MatchModuleCpp("CppBindingIgnored")
    end = MatchModuleCpp("CppBindingEnd", [8])
    source = ModuleStringCpp([start, skip, end])

    class IgnoreModule(ModuleFilterCpp):
        def isIgnored(self, module):
            return module.name == skip.name

    iterator = PatternModuleCpp("?I", [PatternArgumentCpp.capture("position")])
    captured = PatternModuleCpp("$", [PatternArgumentCpp.capture("module"), PatternArgumentCpp.moduleClass(end.mclass)])
    pattern = PatternStringCpp([iterator, captured])
    assert MatchingEngineCpp.right_match(source, pattern, 0) is None
    position, module = MatchingEngineCpp.right_match(source, pattern, 0, filter=IgnoreModule())
    assert isinstance(position, IteratorCaptureCpp) and position.position == 2
    assert isinstance(module, MatchModuleCpp) and module.args == [8]
    assert MatchingEngineCpp.left_match(source, PatternStringCpp(PatternModuleCpp(start.mclass)), -1, IgnoreModule()) == []
