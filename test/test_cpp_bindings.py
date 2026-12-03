import pytest

from openalea import lpy
from openalea.lpy import (
    IteratorCaptureCpp,
    LsysContext,
    LsysContextCpp,
    LsysRuleCpp,
    LsystemCpp,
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
    eBackward,
    nproduceCpp,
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


def test_cpp_context_manages_declarations_and_restores_python_context():
    python_context = LsysContext()
    python_context.makeCurrent()
    try:
        context = LsysContextCpp()
        module_class = context.declare("CppScopedModule", ("weight",))
        context.declareAlias("CppScopedAlias", module_class)
        assert context.isDeclared(module_class)
        assert [module.name for module in context.declaredModules()] == ["CppScopedModule"]
        assert ModuleClassTable.get().find("CppScopedAlias") is None
        with pytest.raises(RuntimeError, match="leave native context"):
            with context as active:
                active.group = 2
                assert LsysContextCpp.current().getGroup() == 2
                assert ModuleClassTable.get().find("CppScopedAlias").id == module_class.id
                active.nproduce(MatchModuleCpp(module_class, [5]))
                assert active.get_nproduction()[0].args == [5]
                active.reset_nproduction()
                assert not active.get_nproduction()
                raise RuntimeError("leave native context")
        assert python_context.isCurrent()
        assert LsysContextCpp.current() is None
        assert ModuleClassTable.get().find("CppScopedAlias") is None
    finally:
        python_context.done()


def test_cpp_rule_wraps_captures_contexts_and_a_python_callable():
    value = PatternArgumentCpp.capture("value")
    item = PatternModuleCpp("CppRuleInput", [value])
    left = PatternModuleCpp("CppRuleLeft", [PatternArgumentCpp.capture("left")])
    result = MatchModuleCpp("CppRuleOutput", [7])
    rule = LsysRuleCpp(item, lambda captures: result if sum(captures) == 7 else None, left=left)
    source = ModuleStringCpp([MatchModuleCpp("CppRuleLeft", [5]), MatchModuleCpp("CppRuleInput", [2])])
    assert rule.parameterNames() == ["left", "value"]
    assert rule.match(source, start=1) == (2, [5, 2])
    assert rule.reverse_match(source) == (0, [5, 2])
    assert rule.match(source, start=0) is None
    assert rule.apply([5, 2])[0].args == [7]
    assert rule([5, 0]) is None
    assert [module.name for module in rule.process(source)] == ["CppRuleLeft", "CppRuleOutput"]
    assert LsysRuleCpp(item, lambda captures: []).apply([2]) is not None
    with pytest.raises(TypeError, match="body must be callable"):
        LsysRuleCpp(item, 42)


def test_cpp_lsystem_derives_decomposes_and_interprets_with_its_context():
    system = LsystemCpp()
    system.filename = "models/native.lcpp"
    system.axiom = [MatchModuleCpp("CppEngineInput", [4])]
    system.derivationLength = 1
    system.context().backward()
    system.context().group = 1
    assert system.direction == eBackward
    assert system.getShortFilename() == "native.lcpp"

    def produce(captures):
        context = LsysContextCpp.current()
        assert context.getIterationNb() == 1
        assert context.getGroup() == 1
        nproduceCpp(MatchModuleCpp("CppEngineBefore", [captures[0]]))
        return [MatchModuleCpp("CppEngineMid", [captures[0] + 1])]

    system.addProductionRule(
        LsysRuleCpp(PatternModuleCpp("CppEngineInput", [PatternArgumentCpp.capture("value")]), produce), group=1
    )
    system.addDecompositionRule(
        LsysRuleCpp(PatternModuleCpp("CppEngineMid", [PatternArgumentCpp.capture("value")]),
                    lambda captures: MatchModuleCpp("CppEngineDone", captures))
    )
    system.addInterpretationRule(
        LsysRuleCpp(PatternModuleCpp("CppEngineDone", [PatternArgumentCpp.capture("value")]),
                    lambda captures: MatchModuleCpp("CppEngineDrawing", captures))
    )
    assert system.nbProductionRules(1) == 1
    assert system.productionRule(-1, -1).parameterNames() == ["value"]
    assert system.nbTotalRules() == 3
    for generated in (system.derive(), system.derive(1), system.derive(system.axiom, 1)):
        assert [(module.name, module.args) for module in generated] == [
            ("CppEngineBefore", [4]), ("CppEngineDone", [5]),
        ]
    assert [module.name for module in system.interpret(generated)] == ["CppEngineBefore", "CppEngineDrawing"]
    assert system.decompose([MatchModuleCpp("CppEngineMid", [8])])[0].name == "CppEngineDone"
    assert LsysContextCpp.current() is None
    context = system.context()
    del system
    assert context.group == 1


def test_cpp_lsystem_owns_rule_callbacks_and_filters_after_copying_a_rule():
    class IgnoreModule(ModuleFilterCpp):
        def isIgnored(self, module):
            return module.name == "CppRuleIgnored"

    item = PatternModuleCpp("CppRuleCentre")
    right = PatternModuleCpp("CppRuleRight")
    rule = LsysRuleCpp(item, lambda captures: MatchModuleCpp("CppRuleMatched"), right=right)
    rule.consider(IgnoreModule())
    system = LsystemCpp()
    system.addProductionRule(rule)
    del rule
    source = [MatchModuleCpp(name) for name in ("CppRuleCentre", "CppRuleIgnored", "CppRuleRight")]
    assert [module.name for module in system.derive(source, 1)] == [
        "CppRuleMatched", "CppRuleIgnored", "CppRuleRight",
    ]


def test_cpp_rule_body_failure_leaves_the_context_reusable():
    system = LsystemCpp()
    system.axiom = MatchModuleCpp("CppRuleRetry")
    failed = False

    def body(captures):
        nonlocal failed
        if not failed:
            failed = True
            nproduceCpp(MatchModuleCpp("CppRuleDiscarded"))
            raise ValueError("rule failed")
        return (module for module in [MatchModuleCpp("CppRuleRetried")])

    system.addProductionRule(LsysRuleCpp(PatternModuleCpp("CppRuleRetry"), body))
    with pytest.raises(ValueError, match="rule failed"):
        system.derive()
    assert LsysContextCpp.current() is None
    assert [module.name for module in system.derive()] == ["CppRuleRetried"]
