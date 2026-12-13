import pytest

from openalea.lpy import (
    LsysRule,
    LsysVar,
    Lsystem,
    Module,
    ModuleClass,
    ModuleClassTable,
    ParamModule,
    PatternModule,
    PatternString,
)


def test_module_keeps_registered_identity_and_bracket_kind():
    original = Module("[")
    copy = Module(original)
    assert copy == original and copy.isLeftBracket() and copy.isBracket()
    copy.name = "]"
    assert copy != original and copy.isRightBracket()
    assert original.name == "["


def test_python_arguments_keep_identity_through_module_copy_and_derivation():
    payload = object()
    original = ParamModule("A", payload, 2**80)
    copy = ParamModule(original)
    assert copy == original and copy[0] is payload
    copy[0] = None
    copy.prepend("extra")
    assert copy.args == ["extra", None, 2**80]
    assert original[0] is payload and original[1] == 2**80

    system = Lsystem()
    system.setCode(
        "Axiom: A(payload)\nproduction:\nA(x): produce B(x)\n",
        {"payload": payload},
    )
    result = system.derive(1)
    assert result[0].name == "B" and result[0][0] is payload


def test_module_registry_resolves_aliases_and_inherits_metadata():
    system = Lsystem()
    system.setCode(
        "module SharedBase(weight): scale = 3\n"
        "module SharedBranch(length): base = SharedBase\n"
        "module SharedBranchTip=SharedBranch\n"
        "Axiom: SharedBranchTip(2,7)SharedBase(1)\n"
    )
    context = system.context()
    context.makeCurrent()
    try:
        table = ModuleClassTable.get()
        branch = table.find("SharedBranch")
        base = ModuleClass.get("SharedBase")
        assert branch.name == "SharedBranch"
        assert table.find(branch.id).id == table.find("SharedBranchTip").id
        assert branch.issubclass(base) and branch.scale == 3
        assert branch.parameterNames == ["length", "weight"]
        assert branch.getParameterPosition("weight") == 1
        assert [(module.name, module.args) for module in system.axiom] == [
            ("SharedBranch", [2, 7]), ("SharedBase", [1]),
        ]

        module = ParamModule(system.axiom[0])
        module.prepend("prefix")
        assert module.getParameterPosition("weight") == 2
        assert module.getParameterPosition("unknown") == branch.getParameterPosition("unknown")
        assert module.getParameter("length") == 2
        module.setParameter("weight", 8)
        parameters = {}
        module.getNamedParameters(parameters, fromIndex=1)
        assert parameters == {"weight": 8}
        with pytest.raises(ValueError, match="Invalid parameter name"):
            module.getParameter("unknown")
        with pytest.raises(ValueError, match="Inexisting value for parameter"):
            ParamModule("SharedBranch", 2).getParameter("weight")
    finally:
        context.done()


def test_pattern_module_traverses_nested_captures():
    system = Lsystem()
    context = system.context()
    context.makeCurrent()
    try:
        pattern = PatternModule("or(A(value),x(B(child),1,2))")
        assert list(pattern.varnames()) == ["value", "child"]
        assert pattern.getVarNb() == 2
        pattern_string = PatternString("A(a)or(B(b),x(C(c)D(d),1,2))E(e)")
        assert list(pattern_string.varnames()) == ["a", "b", "c", "d", "e"]
        assert pattern_string.getVarNb() == 5
        assert str(PatternString("AB")) == "AB"
        assert repr(PatternString("AB")) == "PatternString(AB)"
    finally:
        context.done()
    variable = LsysVar("*rest")
    assert variable.name == "*rest" and variable.varname() == "rest"
    assert variable.isArgs() and not variable.isKwds()
    variable.name = "**keywords"
    assert variable.varname() == "keywords" and variable.isKwds()


def test_python_rule_process_preserves_the_predecessor_when_the_body_declines():
    system = Lsystem()
    system.setCode("module RuleProbe(x)\nmodule RuleResult(x)\nAxiom: RuleProbe(0)RuleProbe(2)\n")
    context = system.context()
    context.makeCurrent()
    try:
        rule = LsysRule()
        rule.set("RuleProbe(x):\n    if x > 0:\n        produce RuleResult(x + 1)\n")
        result = rule.process(system.axiom)
        assert [(module.name, module.args) for module in result] == [
            ("RuleProbe", [0]),
            ("RuleResult", [3]),
        ]
    finally:
        context.done()


def test_partial_derivation_keeps_predecessors_within_the_requested_range():
    for direction in ("forward", "backward"):
        system = Lsystem()
        system.setCode(f"{direction}()\nAxiom: AB\nproduction:\nAB --> C\n")
        assert str(system.partial_derivation(system.axiom, 0, 1)) == "A"
        assert str(system.partial_derivation(system.axiom, 1, 1)) == "B"
        assert str(system.partial_derivation(system.axiom, 0, 2)) == "C"
        assert not system.partial_derivation(system.axiom, 99, 1)


def test_nested_python_contexts_restore_aliases_in_the_common_registry():
    outer = Lsystem()
    outer.setCode("module ScopeOuter\nmodule ScopeAlias=ScopeOuter\nAxiom: ScopeAlias\n")
    inner = Lsystem()
    inner.setCode("module ScopeInner\nmodule ScopeAlias=ScopeInner\nAxiom: ScopeAlias\n")
    table = ModuleClassTable.get()
    outer.context().makeCurrent()
    try:
        assert table.find("ScopeAlias").name == "ScopeOuter"
        inner.context().makeCurrent()
        try:
            assert table.find("ScopeAlias").name == "ScopeInner"
        finally:
            inner.context().done()
        assert table.find("ScopeAlias").name == "ScopeOuter"
    finally:
        outer.context().done()
    assert table.find("ScopeAlias") is None


def test_system_filename_uses_the_python_namespace_and_common_basename():
    system = Lsystem()
    system.filename = "runs/plante.été.lpy"
    assert system.filename == "runs/plante.été.lpy"
    assert system.context()["__name__"] == "plante"
    system.context()["__file__"] = "second.lpy"
    assert system.filename == "second.lpy"
    system.clear()
    assert system.filename == ""
