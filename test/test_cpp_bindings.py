import pytest

from openalea import lpy
from openalea.lpy import (
    AxialTree,
    IteratorCaptureCpp,
    LsysContext,
    LsysContextCpp,
    LsysRuleCpp,
    LsystemCpp,
    MatchingEngineCpp,
    Module,
    ModuleClass,
    ModuleClassTable,
    ModuleFilterCpp,
    ParamModule,
    PatternArgumentCpp,
    PatternModuleCpp,
    PatternStringCpp,
    PatternVariableCpp,
    eBackward,
    nproduceCpp,
)


def test_cpp_modules_share_classes_and_preserve_typed_values():
    system = LsystemCpp()
    for duplicate in ("ModuleCpp", "ModuleClassCpp", "ModuleClassTableCpp", "ParamModuleCpp", "MatchModuleCpp"):
        assert not hasattr(lpy, duplicate)

    module = system.makeModule("CppBindingValues", True, -(2**63), 2**64 - 1, 1.25, "é\0x")
    assert module.args == [True, -(2**63), 2**64 - 1, 1.25, "é\0x"]
    assert [type(value) for value in module.args] == [bool, int, int, float, str]
    assert isinstance(module, Module)
    declared = ModuleClassTable.get().find(module.mclass.id)
    assert isinstance(declared, ModuleClass)
    assert module.isinstance(declared)

    copy = ParamModule(module)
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

    numeric = system.makeModule("CppBindingNumeric", 1.5, 2)
    assert numeric.args == [1.5, 2]
    assert [type(value) for value in numeric.args] == [float, int]
    assert ParamModule(numeric).args == [1.5, 2]


@pytest.mark.parametrize(
    ("system_type", "extension", "expression"),
    [(lpy.Lsystem, ".lpy", "result = value + 1"), (LsystemCpp, ".lcpp", "auto result = value + 1;")],
)
def test_system_parsing_from_code_and_file(tmp_path, system_type, extension, expression):
    source = f"""module ParserInput(value), ParserOutput(value)
Axiom: ParserInput(41)
derivation length: 1
production:
ParserInput(value):
    {expression}
    produce ParserOutput(result)
"""
    path = tmp_path / ("modèle" + extension)
    path.write_text(source, encoding="utf-8")
    from_code, from_file = system_type(), system_type()
    from_code.setCode(source)
    from_file.read(str(path))

    for system in (from_code, from_file):
        assert [(module.name, module.args) for module in system.derive()] == [("ParserOutput", [42])]
        assert system.nbProductionRules() == 1
    assert from_file.getShortFilename() == path.name
    from_file.setCode(source.replace("41", "7"))
    assert from_file.getShortFilename() == path.name
    assert from_file.derive()[0].args == [8]


@pytest.mark.parametrize("filename", [None, "modèle édité.lcpp", 'modèle "cité" \\ édité.lcpp'])
def test_native_compiler_diagnostic_uses_buffer_filename(tmp_path, filename):
    system = LsystemCpp()
    if filename is not None:
        system.filename = str(tmp_path / filename)
    label = system.filename or "<string>"

    with pytest.raises(RuntimeError, match="C\\+\\+ compilation failed") as error:
        system.setCode("// Edited buffer\n\nconstexpr int distance = missing_value;\nAxiom: F(distance)\n")

    diagnostics = str(error.value).splitlines()[1:]
    locations = (f"{label}:3:", f"{label}(3)", f"{label}(3,")
    assert any(line.startswith(locations) and "missing_value" in line for line in diagnostics)


@pytest.mark.parametrize(("system_type", "extension"), [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_system_loads_axiom_without_rules(tmp_path, system_type, extension):
    source = "Axiom: A(41)\n"
    path = tmp_path / ("axiom" + extension)
    path.write_text(source)
    from_code = system_type()
    from_code.setCode(source)

    for system in (from_code, system_type(str(path))):
        assert system.nbProductionRules() == 0
        assert [(module.name, module.args) for module in system.derive()] == [("A", [41])]


@pytest.mark.parametrize("system_type", [lpy.Lsystem, LsystemCpp])
def test_system_context_controls_use_the_owning_context(system_type):
    outer, inner = lpy.Lsystem(), system_type()
    outer.makeCurrent()
    try:
        inner.makeCurrent()
        try:
            assert inner.isCurrent() and inner.context().isCurrent()
            assert not outer.isCurrent()
            inner.early_return = True
            assert inner.context().isEarlyReturnEnabled()
            assert not outer.early_return
            inner.early_return = False
            assert not inner.context().isEarlyReturnEnabled()
        finally:
            inner.done()
        assert outer.isCurrent()
    finally:
        outer.done()


@pytest.mark.parametrize("system_type", [lpy.Lsystem, LsystemCpp])
def test_assigning_axiom_uses_the_selected_decomposition_rules(system_type):
    system = system_type()
    system.setCode("Axiom: A\ndecomposition:\nA --> B\n")
    axiom = system.axiom
    system.context().axiomDecompositionEnabled = True
    system.axiom = axiom
    assert str(system.axiom) == "B"
    assert str(axiom) == "A"
    system.context().axiomDecompositionEnabled = False
    system.axiom = axiom
    assert str(system.axiom) == "A"


@pytest.mark.parametrize(
    ("system_type", "extension", "host", "broken_host", "expression"),
    [
        (lpy.Lsystem, ".lpy", "delta = 7", "delta = 99\nraise RuntimeError('reload failed')",
         "value + delta"),
        (LsystemCpp, ".lcpp", "int delta = 7;", "int delta = 99;",
         "value + undeclared_identifier"),
    ],
)
def test_system_preserves_model_on_failed_reload(tmp_path, system_type, extension, host, broken_host, expression):
    source = f"""{host}
module ReloadInput(value), ReloadOutput(value), ReloadAlias = ReloadInput
Axiom: ReloadAlias(41)
derivation length: 2
production:
ReloadInput(value) --> ReloadOutput(value + delta)
"""
    invalid = f"""{broken_host}
module ReloadInput(renamed), ReloadAlias = ReloadInput
Axiom: ReloadAlias(99)
production:
ReloadInput(value) --> ReloadOutput({expression})
"""
    original = tmp_path / ("original" + extension)
    original.write_text(source)
    broken = tmp_path / ("invalid" + extension)
    broken.write_text(invalid)
    system = system_type(str(original))

    def assert_original_model():
        assert system.getShortFilename() == original.name
        assert system.derivationLength == 2
        assert system.nbProductionRules() == 1
        assert system.makeModule("ReloadAlias", 7).getParameter("value") == 7
        assert [(module.name, module.args) for module in system.derive()] == [("ReloadOutput", [48])]

    with pytest.raises((ValueError, RuntimeError)):
        system.read(str(tmp_path / ("missing" + extension)))
    assert_original_model()
    with pytest.raises(RuntimeError):
        system.read(str(broken))
    assert_original_model()
    with pytest.raises(RuntimeError):
        system.setCode(invalid)
    assert_original_model()

    invalid_syntax = "Axiom: A(99)\nderivation length:\n"
    broken.write_text(invalid_syntax)
    with pytest.raises((SyntaxError, ValueError, RuntimeError), match="[Ll]ength"):
        system.read(str(broken))
    assert_original_model()
    with pytest.raises((SyntaxError, ValueError, RuntimeError), match="[Ll]ength"):
        system.setCode(invalid_syntax)
    assert_original_model()

    system.setCode("Axiom: A(8)\n")
    assert system.nbProductionRules() == 0
    assert system.derive()[0].args == [8]


@pytest.mark.parametrize(("system_type", "hook"), [
    (lpy.Lsystem, "def EndEach(tree, scene):\n    return scene\n"),
    (LsystemCpp, "void EndEach(DerivationEvent& event) { event.replaceScene(event.renderScene()); }\n"),
])
def test_late_reload_failure_preserves_cached_scene(system_type, hook):
    system = system_type()
    system.setCode(hook + "Axiom: F(2)\nproduction:\nF(x) --> F(x+1) F(x+2)\n")
    expected = str(system.derive())
    assert len(system.getLastComputedScene()) == 2
    context = system.context()
    pending = AxialTree([system.makeModule("F", 77)])
    context.nproduce(pending)

    with pytest.raises((ValueError, RuntimeError), match="[Dd]erivation [Ll]ength"):
        system.setCode("Axiom: F(99)\nderivation length: -1\n")

    assert str(system.axiom) == "F(2)"
    assert len(system.getLastComputedScene()) == 2
    assert context.get_nproduction()[0].args == [77]
    assert str(system.derive()) == expected
    assert len(system.getLastComputedScene()) == 2

    context.nproduce(pending)
    system.setCode("Axiom: F(3)\n")
    assert system.getLastComputedScene() is None
    assert not context.get_nproduction()


def test_python_failed_initialisation_restores_the_live_context():
    system = lpy.Lsystem()
    system.setCode("Axiom: A(1)\n")
    context = system.context()
    context.turtle.add_parameter("reloaded_value", 7)
    context.frameDisplay(False)
    context.animation_timestep = 0.125
    system.makeCurrent()
    try:
        with pytest.raises(RuntimeError, match="initialisation failed"):
            system.setCode("""Axiom: A(2)
###### INITIALISATION ######
def __initialiseContext__(context):
    context.turtle.add_parameter("reloaded_value", 99)
    context.declare("FailedReloadModule")
    context.frameDisplay(True)
    context.animation_timestep = 0.75
    raise RuntimeError("initialisation failed")
""")
        assert system.isCurrent()
        assert not lpy.isDeclared("FailedReloadModule")
        assert context.turtle.reloaded_value == 7
        assert not context.isFrameDisplayed()
        assert context.animation_timestep == 0.125
        assert system.derive()[0].args == [1]
    finally:
        system.done()


@pytest.mark.parametrize("context_type", [LsysContext, LsysContextCpp])
def test_context_clear_resets_derivation_and_production(context_type):
    context = context_type()
    with context:
        context.declareModule("ClearContextModule")
        context.set_nproduction(AxialTree("ClearContextModule"))
        context.backward()
        context.useGroup(2)
        context.stop()
        context.clear()
        assert context.isCurrent()
        assert context.isForward()
        assert context.getGroup() == 0
        assert not context.isEarlyReturnEnabled()
        assert not context.get_nproduction()
        assert not context.isDeclared("ClearContextModule")


@pytest.mark.parametrize("context_type", [LsysContext, LsysContextCpp])
def test_context_exposes_shared_execution_options(context_type):
    context = context_type()
    assert context.options.find("Module inheritance").currentValue() == "Disabled"
    assert context.options.find("String matching").currentValue() == "As AxialTree"
    context.options.setSelection("Early return when no matching", 1)
    context.options.setSelection("Axiom decomposition", 1)
    context.options.setSelection("Bracket mapping optimization", 2)
    context.activateOptions()
    assert context.returnIfNoMatching
    assert context.axiomDecompositionEnabled
    assert context.bracketMappingOptimLevel == 2
    context.animation_timestep = 0.125
    context.frameDisplay(False)
    assert context.animation_timestep == 0.125
    assert not context.isFrameDisplayed()


def test_typed_param_module_round_trips_through_a_native_axial_tree_and_rule():
    system = LsystemCpp()
    values = [True, 2**53 + 1, 2**64 - 1, "é\0x"]
    module = system.makeModule("CppTypedAxiom", *values)
    pattern = PatternModuleCpp(module.mclass, [PatternArgumentCpp.capture("*values")])
    system.axiom = AxialTree(module)
    system.addProductionRule(LsysRuleCpp(pattern, lambda captures: system.makeModule(module.mclass, *captures[0])))

    derived = system.derive(1)
    assert type(derived) is AxialTree
    assert type(derived[0]) is ParamModule
    assert derived[0].args == values
    assert [type(value) for value in derived[0].args] == [bool, int, int, str]


def test_cpp_patterns_match_in_both_directions_and_keep_capture_positions():
    system = LsystemCpp()
    a = system.makeModule("CppBindingA", 1)
    b = system.makeModule("CppBindingA", 2)
    c = system.makeModule("CppBindingC", 3)
    source = AxialTree((a, b, c))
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
    assert MatchingEngineCpp.module_match(system.makeModule(a.mclass, True), exact) is None

    copy = PatternStringCpp(pattern)
    copy.setUnnamedVariable(1)
    assert copy.getVarNames() == ["value"]
    assert pattern.getVarNames() == ["value", "tail"]
    assert source[-1].args == [3]
    assert [module.args for module in source] == [[1], [2], [3]]


def test_cpp_axial_filter_and_native_capture_objects():
    system = LsystemCpp()
    start = system.makeModule("CppBindingRoot")
    skip = system.makeModule("CppBindingIgnored")
    end = system.makeModule("CppBindingEnd", 8)
    source = AxialTree([start, skip, end])

    class IgnoreModule(ModuleFilterCpp):
        def isIgnored(self, module):
            return module.name == skip.name

    iterator = PatternModuleCpp("?I", [PatternArgumentCpp.capture("position")])
    captured = PatternModuleCpp("$", [PatternArgumentCpp.capture("module"), PatternArgumentCpp.moduleClass(end.mclass)])
    pattern = PatternStringCpp([iterator, captured])
    assert MatchingEngineCpp.right_match(source, pattern, 0) is None
    position, module = MatchingEngineCpp.right_match(source, pattern, 0, filter=IgnoreModule())
    assert isinstance(position, IteratorCaptureCpp) and position.position == 2
    assert isinstance(module, ParamModule) and module.args == [8]
    next(iter(position))[0] = 9
    assert next(iter(position))[0] == 9 and source[-1][0] == 8
    assert MatchingEngineCpp.left_match(source, PatternStringCpp(PatternModuleCpp(start.mclass)), -1, IgnoreModule()) == []


def test_consider_filter_and_axial_navigation_are_shared_by_both_backends():
    plus = ModuleClassTable.get().find("+")
    ignored = lpy.ConsiderFilter.ignore([plus])
    assert isinstance(ignored, lpy.ModuleFilter)
    assert lpy.ModuleFilter is ModuleFilterCpp
    assert ignored.isIgnored(plus)
    assert ignored.isConsidered("F")
    assert lpy.ConsiderFilter.consider([]) is None
    assert lpy.ConsiderFilter.ignorePredefined().isConsidered("[")

    python_tree = lpy.AxialTree("F+f")
    native_system = LsystemCpp()
    native_tree = AxialTree([native_system.makeModule(name) for name in ("F", "+", "f")])
    for tree in (python_tree, native_tree):
        assert tree.direct_child(0, ignored) == 2
        assert tree.parent(2, ignored) == 0
        assert [module.name for module in tree[::-1]] == ["f", "+", "F"]
        copy = tree[:]
        del copy[::2]
        assert [module.name for module in copy] == ["+"]
        assert len(tree) == 3

    python_system = lpy.Lsystem()
    python_system.axiom = python_tree
    python_system.addProductionRule("F < f --> F", filter=ignored)

    native_system.axiom = native_tree
    forward = native_system.makeModule("F")
    rule = LsysRuleCpp(PatternModuleCpp("f"), lambda _: forward, left=PatternModuleCpp("F"))
    rule.consider(ignored)
    native_system.addProductionRule(rule)
    for system in (python_system, native_system):
        assert [module.name for module in system.derive(1)] == ["F", "+", "F"]


@pytest.mark.parametrize("loader", [lpy.Lsystem, LsystemCpp])
def test_shared_system_and_context_controls(loader):
    system = loader()
    context = system.context()
    assert system.nbGroups() == system.nbTotalRules() == 0
    with context:
        assert context.isCurrent()
        system.group = 2
        system.direction = eBackward
        assert context.group == context.getGroup() == 2
        assert system.direction == context.direction == eBackward
        context.returnIfNoMatching = False
        context.bracketMappingOptimLevel = 2
        assert context.returnIfNoMatching is False
        assert context.bracketMappingOptimLevel == 2
    assert not context.isCurrent()


def test_cpp_context_manages_declarations_and_restores_python_context():
    python_context = LsysContext()
    python_context.makeCurrent()
    try:
        system = LsystemCpp()
        context = system.context()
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
                active.nproduce(system.makeModule(module_class, 5))
                assert active.get_nproduction()[0].args == [5]
                active.reset_nproduction()
                assert not active.get_nproduction()
                raise RuntimeError("leave native context")
        assert python_context.isCurrent()
        assert LsysContextCpp.current() is None
        assert ModuleClassTable.get().find("CppScopedAlias") is None
    finally:
        python_context.done()


@pytest.mark.parametrize("context_type", [LsysContext, LsysContextCpp])
def test_context_declaration_api_is_shared(context_type):
    context = context_type()
    registry = ModuleClassTable.get()
    declared = context.declareModule("SharedContextModule", ("weight",))
    alias = context.declareAlias("SharedContextAlias", "SharedContextModule")
    assert alias.id == declared.id
    assert context.isDeclared("SharedContextModule")
    assert context.isDeclared("SharedContextAlias")
    assert declared.getParameterPosition("weight") == 0
    assert registry.find("SharedContextModule") is None

    with context:
        assert context_type.currentContext().isCurrent()
        assert registry.find("SharedContextAlias").id == declared.id
        context.undeclareModule("SharedContextAlias")
        assert registry.find("SharedContextAlias") is None
        assert context.isDeclared(declared)
        context.declareAlias("SharedContextAlias", declared)
        context.undeclareModule(declared)
        assert context.empty() and not context.isDeclared("SharedContextAlias")
        assert registry.find("SharedContextModule") is None


def test_module_metadata_follows_context_switches_between_backends():
    python, cpp = lpy.Lsystem(), LsystemCpp()
    source = """module SharedContextMetadata: scale = {}
Axiom: SharedContextMetadata
production:
SharedContextMetadata:
    produce SharedContextMetadata
"""
    python.setCode(source.format(2))
    cpp.setCode(source.format(4))
    module = python.axiom[0].mclass
    assert module.id == cpp.axiom[0].mclass.id
    with python.context():
        assert module.scale == 2
        with cpp.context():
            assert module.scale == 4
        assert module.scale == 2
    assert module.scale not in (2, 4)


def test_cpp_rule_wraps_captures_contexts_and_a_python_callable():
    system = LsystemCpp()
    value = PatternArgumentCpp.capture("value")
    item = PatternModuleCpp("CppRuleInput", [value])
    left = PatternModuleCpp("CppRuleLeft", [PatternArgumentCpp.capture("left")])
    result = system.makeModule("CppRuleOutput", 7)
    rule = LsysRuleCpp(item, lambda captures: result if sum(captures) == 7 else None, left=left)
    source = AxialTree([system.makeModule("CppRuleLeft", 5), system.makeModule("CppRuleInput", 2)])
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
    system.axiom = [system.makeModule("CppEngineInput", 4)]
    system.derivationLength = 1
    system.context().backward()
    system.context().group = 1
    assert system.direction == eBackward
    assert system.getShortFilename() == "native.lcpp"

    def produce(captures):
        context = LsysContextCpp.current()
        assert context.getIterationNb() == 1
        assert context.getGroup() == 1
        nproduceCpp(system.makeModule("CppEngineBefore", captures[0]))
        return [system.makeModule("CppEngineMid", captures[0] + 1)]

    system.addProductionRule(
        LsysRuleCpp(PatternModuleCpp("CppEngineInput", [PatternArgumentCpp.capture("value")]), produce), group=1
    )
    system.addDecompositionRule(
        LsysRuleCpp(PatternModuleCpp("CppEngineMid", [PatternArgumentCpp.capture("value")]),
                    lambda captures: system.makeModule("CppEngineDone", *captures))
    )
    system.addInterpretationRule(
        LsysRuleCpp(PatternModuleCpp("CppEngineDone", [PatternArgumentCpp.capture("value")]),
                    lambda captures: system.makeModule("CppEngineDrawing", *captures))
    )
    assert system.nbProductionRules(1) == 1
    assert system.productionRule(-1, -1).parameterNames() == ["value"]
    assert system.nbTotalRules() == 3
    for generated in (system.derive(), system.derive(1), system.derive(system.axiom, 1)):
        assert [(module.name, module.args) for module in generated] == [
            ("CppEngineBefore", [4]), ("CppEngineDone", [5]),
        ]
    assert [module.name for module in system.interpret(generated)] == ["CppEngineBefore", "CppEngineDrawing"]
    assert system.decompose([system.makeModule("CppEngineMid", 8)])[0].name == "CppEngineDone"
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
    rule = LsysRuleCpp(item, lambda captures: LsystemCpp().makeModule("CppRuleMatched"), right=right)
    rule.consider(IgnoreModule())
    system = LsystemCpp()
    system.addProductionRule(rule)
    del rule
    source = [system.makeModule(name) for name in ("CppRuleCentre", "CppRuleIgnored", "CppRuleRight")]
    assert [module.name for module in system.derive(source, 1)] == [
        "CppRuleMatched", "CppRuleIgnored", "CppRuleRight",
    ]


def test_cpp_rule_body_failure_leaves_the_context_reusable():
    system = LsystemCpp()
    system.axiom = system.makeModule("CppRuleRetry")
    failed = False

    def body(captures):
        nonlocal failed
        if not failed:
            failed = True
            nproduceCpp(system.makeModule("CppRuleDiscarded"))
            raise ValueError("rule failed")
        return (module for module in [system.makeModule("CppRuleRetried")])

    system.addProductionRule(LsysRuleCpp(PatternModuleCpp("CppRuleRetry"), body))
    with pytest.raises(ValueError, match="rule failed"):
        system.derive()
    assert LsysContextCpp.current() is None
    assert [module.name for module in system.derive()] == ["CppRuleRetried"]


def test_cpp_lsystem_loads_compiled_rule_and_uses_shared_derivation(tmp_path):
    model = tmp_path / "croissance native.lcpp"
    model.write_text(r"""
#include <algorithm>
constexpr auto preamble = R"lpy(
production:
Axiom: Z
)lpy";

Axiom: A(1.5) X
derivation length: 3
production:
A(x):
    const auto text = R"lpy(
produce Z
endlsystem
)lpy";
    // produce Z
    if (x < 0) return;
    if (x > 10)
        produce
    for (int i = 0; i < 2; ++i) {
        x = grow(x);
    }
    produce A(std::max<double>(x, 0.0)) /* comment starts on the production line
       and ends on the next one */
endlsystem

double grow(double value) { return value + 1; }
""")
    system = LsystemCpp(str(model))
    assert system.filename == str(model)
    assert system.derivationLength == 3
    assert [(m.name, m.args) for m in system.axiom] == [("A", [1.5]), ("X", [])]
    assert system.nbProductionRules() == 1
    assert [(m.name, m.args) for m in system.derive()] == [("A", [7.5]), ("X", [])]
    assert [(m.name, m.args) for m in system.derive([system.makeModule("A", -1)], 1)] == [
        ("A", [-1]),
    ]
    assert len(system.derive([system.makeModule("A", 11)], 1)) == 0

    # A copy of the native rule also keeps its compiled body callable.
    rule = system.productionRule()
    assert rule.match(system.axiom) == (1, [1.5])
    system.clear()
    assert rule.apply([3])[0].args == [5.0]
    system.read(str(model))
    assert system.derive(1)[0].args == [3.5]


def test_cpp_lsystem_reports_compile_errors_and_keeps_current_model(tmp_path):
    model = tmp_path / "invalid.lcpp"
    model.write_text("""\
Axiom: A(2)
production:
A(x):
    produce A(undeclared_identifier)
""")
    system = LsystemCpp()
    system.axiom = [system.makeModule("X")]
    with pytest.raises(RuntimeError, match=r"(?s)invalid\.lcpp.*C\+\+ compilation failed.*undeclared_identifier"):
        system.read(str(model))
    assert [m.name for m in system.derive()] == ["X"]


def test_cpp_lsystem_reads_indented_rules_and_adjacent_successor_modules(tmp_path):
    model = tmp_path / "successors.lcpp"
    model.write_bytes(
        b"axiom: A(1) X\r\n"
        b"production:\r\n"
        b"A(x):\r\n"
        b"\tconst double next = x + 1;\r\n"
        b"\r\n"
        b"\tproduce A(next) B(sizeof(\"(\"));\r\n"
        b"X:\r\n"
        b"\tproduce Y"
    )
    system = LsystemCpp(str(model))
    assert system.nbProductionRules() == 2
    assert [(m.name, m.args) for m in system.derive()] == [("A", [2]), ("B", [2]), ("Y", [])]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_produce_translates_the_same_multiline_successor_in_both_backends(tmp_path, loader, suffix):
    model = tmp_path / ("shared-production" + suffix)
    model.write_text("""\
Axiom: A(2)
derivation length: 1
production:
A(x):
    produce (
        A((x + 1))B(x * 2)
    )
endlsystem
""")
    system = loader(str(model))
    result = system.derive()
    assert [(module.name, module.args) for module in result] == [
        ("A", [3]), ("B", [4]),
    ]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_nproduce_accumulates_and_continues_in_both_backends(tmp_path, loader, suffix):
    model = tmp_path / ("nonterminal-production" + suffix)
    model.write_text("""\
Axiom: A(2) X Y Z
derivation length: 1
production:
A(x):
    nproduce (
        B(x + 1) C(x * 2)
    )
    nproduce D(x)
    produce E(x - 1)
    nproduce G
X:
    nproduce F
Y:
    nproduce
Z:
    nproduce H
    produce
endlsystem
""")
    system = loader(str(model))
    result = system.derive()
    assert [(module.name, module.args) for module in result] == [
        ("B", [3]), ("C", [4]), ("D", [2]), ("E", [1]), ("F", []), ("H", []), ("", []),
    ]


@pytest.mark.parametrize(
    "loader, suffix, helper, body",
    [
        (lpy.Lsystem, ".lpy", """\
def build(x):
    return makestring(
        B(x + 1) C(x * 2)
    )
""", """\
    sample = build(x)
    unused = makestring D(99)
    nsproduce(makestring())
    nsproduce(sample)
    produce E(sample[0].args[0])
"""),
        (LsystemCpp, ".lcpp", """\
auto build(double x) {
    return makestring(
        B(x + 1) C(x * 2)
    );
}
""", """\
    const auto sample = build(x);
    const auto unused = makestring(D(99));
    nsproduce(makestring());
    nsproduce(sample);
    produce E(sample[0].args[0])
"""),
    ],
)
def test_makestring_builds_a_value_before_producing_it(tmp_path, loader, suffix, helper, body):
    model = tmp_path / ("construct-string" + suffix)
    model.write_text(helper + "Axiom: A(2)\nderivation length: 1\nproduction:\nA(x):\n" + body + "endlsystem\n")
    system = loader(str(model))
    result = system.derive()
    assert [(module.name, module.args) for module in result] == [
        ("B", [3]), ("C", [4]), ("E", [3]),
    ]


@pytest.mark.parametrize(
    "loader, suffix, helper, body",
    [
        (lpy.Lsystem, ".lpy", """\
def read_left(captures):
    return InLeftContext(,A(left), captures)
""", """\
    captures = {}
    assert not InLeftContext(G)
    assert read_left(captures)
    assert InLeftContext(D) and not InLeftContext(D)
    assert not InRightContext(C(unmatched) G, captures)
    assert InRightContext(C(right), captures)
    assert "unmatched" not in captures
    assert InRightContext(E(7))
    assert not InRightContext(E(7))
    produce F(captures["left"] + captures["right"])
"""),
        (LsystemCpp, ".lcpp", """\
bool read_left(LpyCaptures& captures) {
    return InLeftContext(,A(left), captures);
}
""", """\
    LpyCaptures captures;
    if (InLeftContext(G) || !read_left(captures)) return;
    if (!InLeftContext(D) || InLeftContext(D)) return;
    if (InRightContext(C(unmatched) G, captures)) return;
    if (!InRightContext(C(right), captures) || captures.count("unmatched")) return;
    if (!InRightContext(E(7)) || InRightContext(E(7))) return;
    produce F(captures.at("left") + captures.at("right"))
"""),
    ],
)
def test_context_queries_follow_axial_context_and_capture_values(tmp_path, loader, suffix, helper, body):
    model = tmp_path / ("context-queries" + suffix)
    model.write_text(
        helper + "Axiom: D ,A(2)[X]B[K]C(5)E(7)\nderivation length: 1\nproduction:\nB:\n" + body + "endlsystem\n"
    )
    system = loader(str(model))
    result = system.derive()
    assert [(module.name, module.args) for module in result if module.name in ("B", "F")] == [("F", [7])]

    if suffix == ".lcpp":
        rule = system.productionRule()
        assert rule.match(system.axiom, start=6) == (7, [])
        with pytest.raises(RuntimeError, match="Context query requires an active rule match"):
            rule.apply()


def test_python_context_query_is_restored_after_a_nested_rule():
    system = lpy.Lsystem()
    system.setCode('''Axiom: B C D
production:
C:
    assert InLeftContext(B, {})
    try:
        nested_rule()
    except RuntimeError as error:
        assert str(error) == "nested rule"
    else:
        raise AssertionError("the nested rule did not run")
    assert InRightContext(D, {})
    produce E
Q:
    raise RuntimeError("nested rule")
''')
    system.context()["nested_rule"] = system.productionRule(1)
    assert str(system.derive(1)) == "BED"


def test_module_declarations_share_names_and_parameter_positions(tmp_path):
    source = """\
module SharedGrowth(length, weight), SharedYield(total) # named modules
Axiom: SharedGrowth(2, 5)
derivation length: 1
production:
SharedGrowth(length, weight):
    produce SharedYield(length + weight)
endlsystem
"""
    lpy_model = tmp_path / "declarations.lpy"
    lcpp_model = tmp_path / "declarations.lcpp"
    lpy_model.write_text(source)
    lcpp_source = source.replace("SharedGrowth(length, weight), SharedYield(total)",
                                 "SharedGrowth(std::int64_t length, std::int64_t weight), "
                                 "SharedYield(std::int64_t total)")
    lcpp_model.write_text(lcpp_source)
    python_system = lpy.Lsystem(str(lpy_model))
    cpp_system = LsystemCpp(str(lcpp_model))

    classes = []
    for system in (python_system, cpp_system):
        context = system.context()
        context.makeCurrent()
        try:
            module_class = ModuleClassTable.get().find("SharedGrowth")
            classes.append(module_class.id)
            assert module_class.id in {entry.id for entry in context.declaredModules()}
            assert module_class.parameterNames == ["length", "weight"]
            axiom = system.axiom
            assert axiom[0].name == "SharedGrowth"
            assert axiom[0].getParameter("weight") == 5
            assert axiom[0].getParameterPosition("weight") == 1
            result = system.derive()
            assert result[0].name == "SharedYield"
            assert result[0].getParameter("total") == 7
        finally:
            context.done()
    assert classes[0] == classes[1]

    invalid_model = tmp_path / "invalid_declarations.lcpp"
    invalid_model.write_text(lcpp_source.replace("std::int64_t length, std::int64_t weight),",
                                                "std::int64_t weight, std::int64_t length),").replace(
        "length + weight", "undeclared_function(length, weight)"
    ))
    with pytest.raises(RuntimeError, match=r"C\+\+ compilation failed"):
        cpp_system.read(str(invalid_model))
    axiom = cpp_system.axiom
    assert axiom[0].getParameter("weight") == 5


def test_typed_module_preserves_user_object_between_cpp_derivations(tmp_path):
    model = tmp_path / "typed-object.lcpp"
    model.write_text("""\
struct Position { std::string label; int coordinate; };
module Seed, A(double length, Position pos, double diameter)
module Result(std::int64_t coordinate, std::string label, double ratio)
Axiom: Seed
derivation length: 2
production:
Seed:
    const Position pos{"branch", 7};
    produce A(2.5, pos, 0.5)
A(length, pos, diameter):
    const auto& position = pos.as<Position>();
    produce Result(position.coordinate, position.label, length / diameter)
endlsystem
""")
    system = LsystemCpp(str(model))
    first = system.derive(1)
    assert first[0].name == "A"
    assert first[0].getParameter("length") == 2.5
    result = system.derive(first, 1)
    assert result[0].name == "Result"
    assert result[0].args == [7, "branch", 5.0]
    assert system.derive()[0].args == result[0].args

    # A retained result can be released after the original model is replaced.
    system.setCode("Axiom: B\nproduction:\nB --> C\n")
    assert first[0].name == "A"
    assert first[0].getParameter("length") == 2.5
    del first


def test_compiled_cpp_rules_can_opt_into_parallel_production():
    system = LsystemCpp()
    system.setCode("""\
void EndEach(DerivationEvent& event) {
    if (event.tree.size() != 8) throw 1;
    event.replaceScene(event.makeScene());
}
void End() {}

module ParallelSeed(int x), ParallelOut(int x)
Axiom: ParallelSeed(1) ParallelSeed(2) ParallelSeed(3) ParallelSeed(4)
derivation length: 1
production:
ParallelSeed(x):
    nproduce ParallelOut(x)
    produce ParallelOut(x+10)
""")
    system.setProductionRuleParallelizable(0)
    expected = [("ParallelOut", [value]) for value in (1, 11, 2, 12, 3, 13, 4, 14)]
    for count in (1, 2, 4):
        system.productionThreadCount = count
        assert [(module.name, module.args) for module in system.derive()] == expected
        scene = system.getLastComputedScene()
        assert scene is not None and len(scene) == 0


def test_cpp_rule_with_python_callback_keeps_sequential_execution():
    import threading

    system = LsystemCpp()
    caller = threading.get_ident()
    calls = []

    def production(captures):
        calls.append(threading.get_ident())
        return [system.makeModule("CallbackOut", captures[0])]

    predecessor = PatternModuleCpp("CallbackInput", [PatternArgumentCpp.capture("x")])
    system.addProductionRule(LsysRuleCpp([predecessor], production))
    system.axiom = [system.makeModule("CallbackInput", index) for index in range(4)]
    system.setProductionRuleParallelizable(0)
    system.productionThreadCount = 4
    assert [(module.name, module.args) for module in system.derive()] == [
        ("CallbackOut", [index]) for index in range(4)
    ]
    assert calls == [caller] * 4


def test_python_host_parallelizes_imported_native_rules_with_sequential_fallback():
    import threading

    source = LsystemCpp()
    source.setCode("""\
#include <thread>

static const auto importing_thread = std::this_thread::get_id();

module ImportedParallelStem(double length), ImportedParallelTag(double value)
module ImportedParallelProbe(bool worker), ImportedParallelHeight(double z)
Axiom: ImportedParallelStem(2) ImportedParallelStem(3) ImportedParallelStem(4) ImportedParallelStem(5) GetPos(0,0,0)
derivation length: 2
production:
ImportedParallelStem(length):
    nproduce ImportedParallelTag(length)
    nproduce ImportedParallelProbe(std::this_thread::get_id() != importing_thread)
    produce ImportedParallelStem(length + 1)
GetPos(x,y,z):
    nproduce ImportedParallelHeight(z)
    produce GetPos(x,y,z)
""")
    for index in range(source.nbProductionRules()):
        source.setProductionRuleParallelizable(index)
    axiom = source.axiom

    host = lpy.Lsystem()
    host.setCode("""\
from threading import get_ident
from openalea.plantgl.all import Scene
events = []
python_active = False

def Start():
    events.append(("Start", getIterationNb(), get_ident()))

def StartEach():
    events.append(("StartEach", getIterationNb(), get_ident()))
    useGroup(2 if python_active else 0)

def EndEach():
    events.append(("EndEach", getIterationNb(), get_ident()))
    return Scene()

def End():
    events.append(("End", getIterationNb(), get_ident()))

module ImportedParallelStem(length), ImportedParallelTag(value)
module ImportedParallelProbe(worker), ImportedParallelHeight(z), NeverMatches
Axiom: A
derivation length: 2
production:
group 2:
NeverMatches:
    raise AssertionError("This rule should be selected but never match")
endgroup
interpretation:
ImportedParallelStem(length) --> F(length)
""")
    host.addRulesFrom(source)
    source.clear()
    del source

    context = host.context()
    caller = threading.get_ident()
    expected_events = [(phase, step, caller) for phase, step in [
        ("Start", 1), ("StartEach", 1), ("EndEach", 1),
        ("StartEach", 2), ("EndEach", 2), ("End", 2),
    ]]

    def derive_with(threads, python_active, *, from_axiom=False):
        host.productionThreadCount = threads
        context["python_active"] = python_active
        context["events"].clear()
        result = host.derive() if from_axiom else host.derive(axiom, 0, 2)
        assert context["events"] == expected_events
        assert host.getLastComputedScene() is not None
        assert len(host.getLastComputedScene()) == 0
        assert not context.get_nproduction()
        assert axiom[-1].args == [0, 0, 0]
        workers = [module[0] for module in result if module.name == "ImportedParallelProbe"]
        assert len(workers) == 8
        modules = [(module.name, module.args) for module in result if module.name != "ImportedParallelProbe"]
        return modules, workers

    expected, serial_workers = derive_with(1, False)
    assert not any(serial_workers)
    assert [args[0] for name, args in expected if name == "ImportedParallelHeight"] == pytest.approx([14, 18])
    assert [args[0] for name, args in expected if name == "ImportedParallelTag"] == [2, 3, 3, 4, 4, 5, 5, 6]

    threaded, native_workers = derive_with(4, False)
    assert threaded == expected
    assert any(native_workers)

    mixed, mixed_workers = derive_with(4, True)
    assert mixed == expected
    assert not any(mixed_workers)


    host.axiom = axiom
    threaded_from_axiom, axiom_workers = derive_with(4, False, from_axiom=True)
    assert threaded_from_axiom == expected
    assert any(axiom_workers)


def test_python_host_keeps_imported_native_rules_serial_with_python_arguments():
    source = LsystemCpp()
    source.setCode("""\
#include <thread>

static const auto importing_thread = std::this_thread::get_id();

module ImportedStorageSeed(int x), ImportedStorageProbe(int x, bool worker)
Axiom: ImportedStorageSeed(1) ImportedStorageSeed(2) ImportedStorageSeed(3) ImportedStorageSeed(4)
production:
ImportedStorageSeed(x):
    produce ImportedStorageProbe(x, std::this_thread::get_id() != importing_thread)
""")
    source.setProductionRuleParallelizable(0)

    host = lpy.Lsystem()
    host.setCode("Axiom: A\n")
    host.addRulesFrom(source)
    host.productionThreadCount = 4

    payload = object()
    workstring = source.axiom
    workstring.append(host.makeModule("ImportedStoragePythonObject", payload))
    result = host.derive(workstring, 0, 1)
    assert [(module.name, module.args) for module in result[:-1]] == [
        ("ImportedStorageProbe", [value, False]) for value in (1, 2, 3, 4)
    ]
    assert result[-1].name == "ImportedStoragePythonObject"
    assert result[-1].args[0] is payload


@pytest.mark.parametrize("multicore", [False, True])
def test_python_multicore_option_preserves_production_on_the_calling_thread(multicore):
    import threading

    system = lpy.Lsystem()
    system.setCode('''\
from threading import get_ident
from openalea.plantgl.all import Scene

trace = []

def Start():
    trace.append(("Start", getIterationNb(), get_ident()))

def StartEach():
    trace.append(("StartEach", getIterationNb(), get_ident()))

def EndEach(tree, scene):
    trace.append(("EndEach", getIterationNb(), get_ident()))
    return Scene()

def End():
    trace.append(("End", getIterationNb(), get_ident()))

module ParallelCarrier(x), ParallelPosition(z), ParallelMarker(z)
Axiom: ParallelCarrier(2) GetPos(0, 0, 0)
derivation length: 2
production:
ParallelCarrier(x) --> ParallelCarrier(x+1)
GetPos(x,y,z):
    trace.append(("GetPos", getIterationNb(), get_ident()))
    nproduce ParallelPosition(z)
    nproduce ParallelMarker(z + 10)
    produce GetPos(x,y,z)
interpretation:
ParallelCarrier(x) --> F(x)
''')
    context = system.context()
    assert context.options.setSelection("Multicore parallel rewriting", int(multicore))
    caller = threading.get_ident()
    result = system.derive()

    assert result[-1].name == system.axiom[-1].name
    assert [(module.name, module.args[0]) for module in result[:-1]] == [
        ("ParallelCarrier", 4), ("ParallelPosition", 2), ("ParallelMarker", 12),
        ("ParallelPosition", 3), ("ParallelMarker", 13),
    ]
    assert context["trace"] == [(phase, step, caller) for phase, step in [
        ("Start", 1), ("StartEach", 1), ("GetPos", 1), ("EndEach", 1),
        ("StartEach", 2), ("GetPos", 2), ("EndEach", 2), ("End", 2),
    ]]
    assert system.getLastComputedScene() is not None
    assert len(system.getLastComputedScene()) == 0
    assert not context.get_nproduction()


def test_typed_records_survive_makestring_and_module_reinsertion():
    system = LsystemCpp()
    system.setCode("""\
module Recorded(std::int64_t value)
Axiom: A
production:
A:
    const auto sample = makestring(Recorded(7));
    nsproduce(sample);
    nsproduce(sample);
$Recorded(m):
    produce $m
endlsystem
""")
    tree = system.derive(2)
    assert [m.args for m in tree] == [[7], [7]]
    first = tree[0]
    first[0] = 3.5
    assert first.args == [3]   # the int64 field is still typed after reinsertion
    assert tree[1].args == [7]
    first.prepend("extra")
    assert first.getParameter("value") == 3
    assert first.getNamedParameters() == {"value": 3}
    del system
    assert tree[0].args == ["extra", 3]


def test_move_only_field_is_borrowed_by_the_next_rule():
    system = LsystemCpp()
    system.setCode("""\
using Owner = std::unique_ptr<int>;
module Owned(Owner p), Answer(int value)
Axiom: Owned(std::make_unique<int>(42))
production:
Owned(p):
    const int value = *p.as<Owner>();
    produce Answer(value)
endlsystem
""")
    source = system.axiom
    assert system.derive(source, 1)[0].args == [42]
    assert system.derive(source, 1)[0].args == [42]


def test_dynamic_module_owns_arbitrary_native_fields_without_a_signature():
    system = LsystemCpp()
    system.setCode("""\
struct Point { int x; };
module Loose, Answer(int value)
Axiom: Loose(Point{9}, "leaf")
production:
Loose(p, text):
    produce Answer(p.as<Point>().x + text.text().size())
endlsystem
""")
    source = system.axiom
    assert source[0][1] == "leaf"
    assert system.derive(source, 1)[0].args == [13]
    module = source[0]
    module.prepend(False)
    del module[0]
    assert system.derive(AxialTree([module]), 1)[0].args == [13]


def test_module_aliases_share_classes_across_backends_and_follow_contexts(tmp_path):
    source = """\
module SharedAliasStem(length, weight), StemTip = SharedAliasStem, StemEnd = StemTip
module SharedAliasYield(total), YieldTip = SharedAliasYield
module SharedDraw = F
Axiom: StemEnd(2, 5)
derivation length: 1
production:
StemTip(length, weight):
    produce YieldTip(length + weight)
endlsystem
"""
    lpy_model = tmp_path / "aliases.lpy"
    lcpp_model = tmp_path / "aliases.lcpp"
    lpy_model.write_text(source)
    lcpp_model.write_text(source)
    python_system = lpy.Lsystem(str(lpy_model))
    python_context = python_system.context()
    table = ModuleClassTable.get()
    assert table.find("StemTip") is None

    python_context.makeCurrent()
    try:
        stem = table.find("SharedAliasStem")
        cpp_system = LsystemCpp(str(lcpp_model))
        cpp_context = cpp_system.context()
        cpp_context.makeCurrent()
        try:
            assert table.find("StemTip").id == table.find("StemEnd").id == stem.id
            assert table.find("SharedDraw").id == table.find("F").id
            assert stem.parameterNames == ["length", "weight"]
            axiom = cpp_system.axiom
            assert axiom[0].name == "SharedAliasStem"
            assert axiom[0].getParameter("weight") == 5
            cpp_result = cpp_system.derive()
            assert cpp_result[0].mclass.id == table.find("YieldTip").id
            assert cpp_result[0].getParameter("total") == 7
        finally:
            cpp_context.done()
        assert table.find("StemTip").id == stem.id
        python_result = python_system.derive()
        assert python_result[0].mclass.id == cpp_result[0].mclass.id
        assert python_result[0].getParameter("total") == 7
    finally:
        python_context.done()
    assert table.find("StemTip") is None
    assert table.find("StemEnd") is None
    assert table.find("YieldTip") is None
    assert table.find("SharedDraw") is None


def test_cpp_lsystem_reloads_aliases_in_its_active_context(tmp_path):
    def write_model(filename, module, target, alias="ReloadTip"):
        path = tmp_path / filename
        path.write_text(f"""\
module {module}(value), {alias} = {target}
Axiom: {alias}(1)
production:
{alias}(value):
    produce {alias}(value + 1)
endlsystem
""")
        return str(path)

    first = write_model("first.lcpp", "FirstAliasTarget", "FirstAliasTarget")
    second = write_model("second.lcpp", "SecondAliasTarget", "SecondAliasTarget")
    missing = write_model("missing.lcpp", "ThirdAliasTarget", "MissingAliasTarget")
    conflict = write_model("conflict.lcpp", "ThirdAliasTarget", "ThirdAliasTarget", alias="F")
    system = LsystemCpp(first)
    context = system.context()
    table = ModuleClassTable.get()

    with context:
        assert table.find("ReloadTip").name == "FirstAliasTarget"
        system.read(second)
        assert table.find("ReloadTip").name == "SecondAliasTarget"
        with pytest.raises(RuntimeError, match="Undefined module 'MissingAliasTarget'"):
            system.read(missing)
        with pytest.raises(RuntimeError, match="Redeclaration of alias 'F'"):
            system.read(conflict)
        assert system.filename == second
        assert table.find("ReloadTip").name == "SecondAliasTarget"
        result = system.derive()
        assert result[0].name == "SecondAliasTarget" and result[0].getParameter("value") == 2
    assert table.find("ReloadTip") is None


def test_module_metadata_shares_classes_and_scopes_attributes(tmp_path):
    source = """\
module SharedMetadataBase(weight): scale = 2 + 1
module SharedMetadataOther(age): scale = 9
module SharedMetadataChild(length): base = (SharedMetadataBase, SharedMetadataOther)
module SharedMetadataTip(tip): base = [SharedMetadataChild], scale = 6
module SharedMetadataResult(total)
Axiom: SharedMetadataChild(2, 5, 7)
derivation length: 1
production:
SharedMetadataBase(length, weight, age):
    produce SharedMetadataResult(length + weight + age)
endlsystem
"""
    lpy_model = tmp_path / "metadata.lpy"
    lcpp_model = tmp_path / "metadata.lcpp"
    lpy_model.write_text(source)
    cpp_source = "constexpr int plant_scale() { return 12; }\n" + source.replace(
        "2 + 1", "plant_scale() // computed in C++"
    )
    lcpp_model.write_text(cpp_source)

    python_system = lpy.Lsystem(str(lpy_model))
    python_context = python_system.context()
    python_context.options.setSelection("Module inheritance", 1)
    cpp_system = LsystemCpp(str(lcpp_model))
    cpp_context = cpp_system.context()
    table = ModuleClassTable.get()

    def check(system, scale):
        child = table.find("SharedMetadataChild")
        base = table.find("SharedMetadataBase")
        tip = table.find("SharedMetadataTip")
        assert child.scale == base.scale == scale
        assert tip.scale == 6 and tip.issubclass(base)
        assert [module.name for module in child.bases] == ["SharedMetadataBase", "SharedMetadataOther"]
        assert child.parameterNames == ["length", "weight", "age"]
        result = system.derive()
        assert result[0].name == "SharedMetadataResult"
        assert result[0].getParameter("total") == 14
        return child.id

    previous = MatchingEngineCpp.isInheritanceModuleMatchingActivated()
    MatchingEngineCpp.setInheritanceModuleMatchingActivated(True)
    python_context.makeCurrent()
    try:
        identity = check(python_system, 3)
        with cpp_context:
            assert check(cpp_system, 12) == identity
            invalid = tmp_path / "cyclic_metadata.lcpp"
            invalid.write_text(cpp_source.replace(
                "Axiom:", "module SharedMetadataBase(weight): base = SharedMetadataTip\nAxiom:"
            ))
            with pytest.raises(RuntimeError, match="Cyclic inheritance"):
                cpp_system.read(str(invalid))
            assert check(cpp_system, 12) == identity
        assert check(python_system, 3) == identity
    finally:
        python_context.done()
        MatchingEngineCpp.setInheritanceModuleMatchingActivated(previous)


@pytest.mark.parametrize(
    "loader, suffix, host",
    [
        (lpy.Lsystem, ".lpy", "increment = 2\n"),
        (LsystemCpp, ".lcpp", "constexpr double increment = 2;\n"),
    ],
)
def test_module_aliases_and_bases_are_lowered_in_source_order(tmp_path, loader, suffix, host):
    base = "module OrderedNode(weight): scale = 2\n"
    alias = "module OrderedAlias = OrderedNode\n"
    child = "module OrderedChild(result): base = OrderedAlias\n"
    rules = """\
ignore: OrderedAlias
Axiom: A OrderedAlias(4) OrderedChild(0, 4)
derivation length: 1
production:
A < OrderedChild(result, weight):
    produce OrderedChild(weight + increment, weight)
endlsystem
"""
    model = tmp_path / ("ordered" + suffix)
    model.write_text(base + host + alias + child + rules)
    system = loader(str(model))
    result = system.derive()
    assert result[2].name == "OrderedChild"
    assert result[2].getParameter("result") == 6
    assert result[2].getParameter("weight") == 4

    invalid_model = tmp_path / ("base-before-alias" + suffix)
    invalid_model.write_text(base + host + child + alias + rules)
    with pytest.raises((ValueError, RuntimeError), match="Undefined base class 'OrderedAlias'"):
        loader(str(invalid_model))


@pytest.mark.parametrize(
    "loader, suffix, body",
    [
        (lpy.Lsystem, ".lpy", """\
    decoy = "produce G"
    captured = {}
    if InLeftContext(A(left), captured) and InRightContext(C(right), captured):
        sample = makestring(D(x))
        nproduce E(captured["left"])
        nsproduce(sample)
        produce F(captured["right"])
"""),
        (LsystemCpp, ".lcpp", """\
    const auto decoy = "produce G";
    LpyCaptures captured;
    if (InLeftContext(A(left), captured) && InRightContext(C(right), captured)) {
        const auto sample = makestring(D(x));
        nproduce E(captured.at("left"));
        nsproduce(sample);
        produce F(captured.at("right"));
    }
"""),
    ],
)
def test_rule_body_preserves_host_code_and_lpy_operation_order(tmp_path, loader, suffix, body):
    model = tmp_path / ("mixed-rule-body" + suffix)
    model.write_text("Axiom: A(2)B(3)C(7)\nderivation length: 1\nproduction:\nB(x):\n" + body + "endlsystem\n")
    system = loader(str(model))
    result = system.derive()
    assert [(module.name, module.args) for module in result] == [
        ("A", [2]), ("E", [2]), ("D", [3]), ("F", [7]), ("C", [7]),
    ]


@pytest.mark.parametrize(
    "loader, suffix, host, axiom, arguments",
    [
        (lpy.Lsystem, ".lpy", "", "2, (0, 7)[1]",
         '(x, x + 1)[1], {"v": y, ",)": 0}["v"]'),
        (LsystemCpp, ".lcpp", "#include <algorithm>\n#include <array>\n", "2, 7",
         "std::array<double, 2>{x, x + 1}[1], std::max<double>(y, 0.0)"),
    ],
)
def test_lstring_nodes_preserve_module_order_and_host_arguments(tmp_path, loader, suffix, host, axiom, arguments):
    model = tmp_path / ("shared-lstring" + suffix)
    model.write_text(host + f"""\
module SharedStringNode(first, second)
module SharedStringAlias = SharedStringNode
Axiom: A SharedStringAlias({axiom}) B
derivation length: 1
production:
SharedStringAlias(x, y):
    produce SharedStringNode({arguments}) C(x + y)
endlsystem
""")
    result = loader(str(model)).derive()
    assert [(module.name, module.args) for module in result] == [
        ("A", []), ("SharedStringNode", [3, 7]), ("C", [9]), ("B", []),
    ]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
@pytest.mark.parametrize(
    "axiom, header, extra_rule, backward, expected",
    [
        ("A(2)B(3)C(5)D(7)", "A(a) < B(b)C(c) > D(d)", "", False,
         [("A", [2]), ("E", [2735]), ("D", [7])]),
        ("A(2)B(3)C(5)", "A(a) < D(d) << B(b) > C(c)", "A(a):\n    produce D(a + 5)\n", False,
         [("D", [7]), ("E", [2735]), ("C", [5])]),
        ("A(2)B(3)C(5)", "A(a) < B(b) >> D(d) > C(c)", "C(c):\n    produce D(c + 5)\n", True,
         [("A", [2]), ("E", [3035]), ("D", [10])]),
    ],
)
def test_rule_header_contexts(tmp_path, loader, suffix, axiom, header, extra_rule, backward, expected):
    model = tmp_path / ("rule-contexts" + suffix)
    model.write_text(
        f"Axiom: {axiom}\nderivation length: 1\nproduction:\n"
        f"{header}:\n    produce E(1000 * a + 100 * d + 10 * b + c)\n"
        f"{extra_rule}endlsystem\n"
    )
    system = loader(str(model))
    if backward:
        system.context().backward()
    result = system.derive()
    assert [(module.name, module.args) for module in result] == expected


@pytest.mark.parametrize(
    "loader, suffix, error", [(lpy.Lsystem, ".lpy", SyntaxError), (LsystemCpp, ".lcpp", RuntimeError)]
)
def test_rule_header_rejects_both_new_contexts(tmp_path, loader, suffix, error):
    model = tmp_path / ("bad-rule-contexts" + suffix)
    model.write_text("Axiom: B\nproduction:\nA << B >> C:\n    produce D\nendlsystem\n")
    with pytest.raises(error, match="New left and right contexts found"):
        loader(str(model))


@pytest.mark.parametrize(
    "loader, suffix, expression",
    [
        (lpy.Lsystem, ".lpy", "10 * (left[0] or 0) + (right[1] or 0)"),
        (LsystemCpp, ".lcpp", "10 * left[0].value_or(0) + right[1].value_or(0)"),
    ],
)
def test_nested_alternatives_and_repetitions(tmp_path, loader, suffix, expression):
    model = tmp_path / ("nested-pattern" + suffix)
    model.write_text(f"""\
module SharedChoice = or
module SharedRepeat = x
Axiom: A(2)B(3)C
derivation length: 1
production:
SharedRepeat(SharedChoice(A(left),B(right)), 2, 3) < C:
    produce D({expression})
endlsystem
""")
    result = loader(str(model)).derive()
    assert [(module.name, module.args) for module in result] == [
        ("A", [2]), ("B", [3]), ("D", [23]),
    ]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
@pytest.mark.parametrize(
    "pattern, message",
    [("or(A)", "Not enough parameters in Or module"),
     ("x()", "No Matching Pattern in RepExp module"),
     ("x(A, 1, 2, 3)", "Too much parameters in RepExp module")],
)
def test_pattern_operator_arity(tmp_path, loader, suffix, pattern, message):
    model = tmp_path / ("invalid-pattern" + suffix)
    model.write_text(f"Axiom: A\nproduction:\n{pattern}:\n    produce B\nendlsystem\n")
    with pytest.raises((ValueError, SyntaxError, RuntimeError), match=message):
        loader(str(model))


@pytest.mark.parametrize(
    "loader, suffix, body",
    [
        (lpy.Lsystem, ".lpy", "    if InLeftContext(all(or(A, B), 2), {}):\n        produce D\n"),
        (LsystemCpp, ".lcpp", "    if (InLeftContext(all(or(A, B), 2))) {\n        produce D;\n    }\n"),
    ],
)
def test_context_query_reads_nested_patterns(tmp_path, loader, suffix, body):
    model = tmp_path / ("nested-context-query" + suffix)
    model.write_text("Axiom: ABC\nproduction:\nC:\n" + body + "endlsystem\n")
    result = loader(str(model)).derive()
    assert [module.name for module in result] == ["A", "B", "D"]


@pytest.mark.parametrize(
    "loader, suffix, body",
    [
        (lpy.Lsystem, ".lpy", """\
    captures = {}
    if not InLeftContext(G(nearest), captures) and not InRightContext(G(next), captures):
        if InLeftContext(A(first)B(second), captures) and InRightContext(D(third)E(fourth), captures):
            produce F(captures["first"], captures["second"], captures["third"], captures["fourth"])
"""),
        (LsystemCpp, ".lcpp", """\
    LpyCaptures captures;
    if (!InLeftContext(G(nearest), captures) && !InRightContext(G(next), captures)) {
        if (InLeftContext(A(first)B(second), captures) && InRightContext(D(third)E(fourth), captures)) {
            produce F(captures.at("first"), captures.at("second"), captures.at("third"), captures.at("fourth"));
        }
    }
"""),
    ],
)
def test_context_query_captures_follow_pattern_order_after_failed_probes(tmp_path, loader, suffix, body):
    model = tmp_path / ("ordered-context-captures" + suffix)
    model.write_text("Axiom: A(1)B(2)CD(3)E(4)\nproduction:\nC:\n" + body + "endlsystem\n")
    result = loader(str(model)).derive()
    assert result[2].name == "F"
    assert result[2].args == [1, 2, 3, 4]


@pytest.mark.parametrize(
    "loader, suffix, host",
    [
        (lpy.Lsystem, ".lpy", "def accepts(n):\n    return 3 < n < 7\n"),
        (LsystemCpp, ".lcpp", "bool accepts(double n) { return n > 3 && n < 7; }\n"),
    ],
)
def test_pattern_arguments_capture_match_fixed_values_and_check_constraints(tmp_path, loader, suffix, host):
    model = tmp_path / ("typed-pattern-arguments" + suffix)
    model.write_text(host + """
Axiom: A(1,8,7)A(2,8,5)A(1,8,2)A(1,8,4)
production:
A(1, -, n if accepts(n)):
    produce B(n)
endlsystem
""")
    result = loader(str(model)).derive()
    assert [(module.name, module.args) for module in result] == [
        ("A", [1, 8, 7]), ("A", [2, 8, 5]), ("A", [1, 8, 2]), ("B", [4]),
    ]


@pytest.mark.parametrize(
    "loader, suffix, host, error, message",
    [
        (lpy.Lsystem, ".lpy", "def check(n): raise ValueError('bad capture')", ValueError, "bad capture"),
        (LsystemCpp, ".lcpp", "bool check(double) { throw 42; }", RuntimeError, "exception in C\\+\\+ pattern constraint"),
    ],
)
def test_pattern_constraint_propagates_exception(tmp_path, loader, suffix, host, error, message):
    model = tmp_path / ("throwing-constraint" + suffix)
    model.write_text(host + """
Axiom: A(1,2)
production:
A(first, n if check(n)):
    produce B
A(first, n):
    produce C
endlsystem
""")
    system = loader(str(model))
    with pytest.raises(error, match=message):
        system.derive()


def test_python_literal_comparison_propagates_exception():
    system = lpy.Lsystem()
    system.set("""
class Value:
    def __eq__(self, other):
        raise ValueError("comparison failed")

Axiom: A(Value())
production:
A(1):
    produce B
endlsystem
""")
    with pytest.raises(ValueError, match="comparison failed"):
        system.derive()


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_pattern_argument_reports_missing_constraint_expression(tmp_path, loader, suffix):
    model = tmp_path / ("empty-pattern-condition" + suffix)
    model.write_text("Axiom: A(1)\nproduction:\nA(n if):\n    produce B(n)\nendlsystem\n")
    with pytest.raises((ValueError, SyntaxError, RuntimeError), match="Missing expression after 'if' in pattern"):
        loader(str(model))


@pytest.mark.parametrize(
    "loader, suffix, size, keyword",
    [
        (lpy.Lsystem, ".lpy", "len({})", "{}['{}']"),
        (LsystemCpp, ".lcpp", "double({}.size())", '{}.at("{}")'),
    ],
)
def test_variadic_pattern_arguments(tmp_path, loader, suffix, size, keyword):
    model = tmp_path / ("variadic-pattern" + suffix)
    model.write_text(f"""\
module VariadicMixed(tag)
module VariadicNamed(low, high)
module VariadicTail(low, high)
Axiom: P(2,3)P VariadicMixed(4,5,6) VariadicNamed(7,8) VariadicTail(9,10) Q
production:
P(*args):
    produce A({size.format("args")})
VariadicMixed(first, *rest if {size.format("rest")} == 1, **kw):
    produce B(first, rest[0], {keyword.format("kw", "tag")})
VariadicNamed(**kw):
    produce C({keyword.format("kw", "low")}, {keyword.format("kw", "high")})
VariadicTail(first, **kw):
    produce D(first, {size.format("kw")}, {keyword.format("kw", "high")})
Q(*args, **kw):
    produce E({size.format("args")}, {size.format("kw")})
endlsystem
""")
    result = loader(str(model)).derive()
    assert [(module.name, module.args) for module in result] == [
        ("A", [2]), ("A", [0]), ("B", [4, 5, 6]), ("C", [7, 8]), ("D", [9, 1, 10]), ("E", [0, 0]),
    ]


@pytest.mark.parametrize(
    "loader, suffix, body",
    [
        (lpy.Lsystem, ".lpy", """\
    captures = {}
    if InLeftContext(VariadicQuery(*rest, **kw), captures):
        produce D(captures["rest"][0], captures["kw"]["tag"])
"""),
        (LsystemCpp, ".lcpp", """\
    LpyPatternCaptures captures;
    if (InLeftContext(VariadicQuery(*rest, **kw), captures)) {
        produce D(captures.at("rest")[0], captures.at("kw").at("tag"));
    }
"""),
    ],
)
def test_variadic_context_query(tmp_path, loader, suffix, body):
    model = tmp_path / ("variadic-query" + suffix)
    model.write_text("module VariadicQuery(tag)\nAxiom: VariadicQuery(4,5)C\nproduction:\nC:\n" + body + "endlsystem\n")
    result = loader(str(model)).derive()
    assert [(module.name, module.args) for module in result] == [
        ("VariadicQuery", [4, 5]), ("D", [4, 5]),
    ]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
@pytest.mark.parametrize("pattern", ["A(*args, 1)", "A(**kw, *args)"])
def test_variadic_pattern_rejects_misplaced_capture(tmp_path, loader, suffix, pattern):
    model = tmp_path / ("invalid-variadic-pattern" + suffix)
    model.write_text(f"Axiom: A(1)\nproduction:\n{pattern}:\n    produce B\nendlsystem\n")
    with pytest.raises((ValueError, RuntimeError), match="invalid variable name"):
        loader(str(model))


def test_cpp_wildcard_variadic_captures_preserve_module_names(tmp_path):
    model = tmp_path / "wildcard-variadic.lcpp"
    model.write_text("""\
module VariadicWildcard(tag)
Axiom: VariadicWildcard(6,7)
production:
*(name, *rest, **kw):
    if (name.text() == "VariadicWildcard") {
        produce B(rest[0], kw.at("tag"));
    }
endlsystem
""")
    result = LsystemCpp(str(model)).derive()
    assert [(module.name, module.args) for module in result] == [("B", [6, 7])]


@pytest.mark.parametrize(
    "loader, suffix, body",
    [
        (lpy.Lsystem, ".lpy", """\
    sample = makestring(UnpackOutput(*args, **kw))
    empty = {}
    nproduce P(1, *args, 2)
    nproduce Q(**empty)
    nproduce R(sample[0].args[2])
    nsproduce(sample)
    produce UnpackOutput(*args, **kw)
"""),
        (LsystemCpp, ".lcpp", """\
    const auto sample = makestring(UnpackOutput(*args, **kw));
    const LpyCaptures empty;
    nproduce P(1, *args, 2);
    nproduce Q(**empty);
    nproduce R(sample[0].args[2]);
    nsproduce(sample);
    produce UnpackOutput(*args, **kw);
"""),
    ],
)
def test_variadic_successor_unpacks_both_kinds_in_all_three_commands(tmp_path, loader, suffix, body):
    model = tmp_path / ("variadic-successor" + suffix)
    model.write_text(
        "module UnpackInput(beta, alpha)\nmodule UnpackOutput(start, beta, alpha)\n"
        "Axiom: UnpackInput(4,5,6)\nproduction:\nUnpackInput(*args, **kw):\n"
        + body + "endlsystem\n"
    )
    result = loader(str(model)).derive()
    assert [(module.name, module.args) for module in result] == [
        ("P", [1, 4, 2]), ("Q", []), ("R", [6]),
        ("UnpackOutput", [4, 5, 6]), ("UnpackOutput", [4, 5, 6]),
    ]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
@pytest.mark.parametrize(
    "successor, diagnostic",
    [
        ("UnpackTarget(9, **kw)", "multiple values"),
        ("UnpackTarget(**kw, **kw)", "multiple values"),
        ("UnpackUnknown(**kw)", "Invalid parameter name"),
        ("UnpackMissing(**kw)", "takes exactly 2"),
    ],
)
def test_keyword_unpacking_validates_module_parameters(tmp_path, loader, suffix, successor, diagnostic):
    model = tmp_path / ("invalid-unpacking" + suffix)
    model.write_text(
        "module UnpackTarget(value), UnpackUnknown(other), UnpackMissing(value, other)\n"
        f"Axiom: UnpackTarget(2)\nproduction:\nUnpackTarget(**kw):\n    produce {successor}\nendlsystem\n"
    )
    system = loader(str(model))
    with pytest.raises((ValueError, RuntimeError, TypeError), match=diagnostic):
        system.derive()


@pytest.mark.parametrize(
    "loader, suffix, condition, body",
    [
        (lpy.Lsystem, ".lpy", "m[0] > 0", """\
    temp = makestring($(m))
    nproduce $m
    nsproduce(temp)
    produce $(m)
"""),
        (LsystemCpp, ".lcpp", "m.module().args[0] > 0", """\
    const auto temp = makestring($(m));
    nproduce $m;
    nsproduce(temp);
    produce $(m);
"""),
    ],
)
def test_module_capture_and_insertion_use_the_shared_ast(tmp_path, loader, suffix, condition, body):
    model = tmp_path / ("module-capture" + suffix)
    model.write_text(
        "module CaptureOriginal(value)\nmodule CaptureAlias = CaptureOriginal\n"
        "Axiom: CaptureOriginal(4) CaptureOriginal(-1) B(5) C\nproduction:\n"
        f"$CaptureAlias(m if {condition}):\n{body}"
        "$(other, B):\n    produce $(other) [ $other ]\nendlsystem\n"
    )
    result = loader(str(model)).derive()
    assert [(module.name, module.args) for module in result] == [
        ("CaptureOriginal", [4]), ("CaptureOriginal", [4]), ("CaptureOriginal", [4]),
        ("CaptureOriginal", [-1]), ("B", [5]), ("[", []), ("B", [5]), ("]", []), ("C", []),
    ]


def test_cpp_saved_module_capture_retains_class_and_typed_arguments(tmp_path):
    model = tmp_path / "saved-module.lcpp"
    model.write_text("""\
LpyString saved;
module SavedModule
Axiom: SavedModule B
production:
$SavedModule(m):
    saved = makestring($m);
    produce;
B:
    nsproduce(saved);
endlsystem
""")
    system = LsystemCpp(str(model))
    source = AxialTree([system.makeModule("SavedModule", True, "value", 2**64 - 1, 0.5), system.makeModule("B")])
    result = system.derive(source, 1)
    assert len(result) == 1
    assert result[0].mclass.id == source[0].mclass.id
    assert result[0].args == [True, "value", 2**64 - 1, 0.5]
    assert [type(value) for value in result[0].args] == [bool, str, int, float]


@pytest.mark.parametrize(
    "loader, suffix, body",
    [
        (lpy.Lsystem, ".lpy", """\
    captures = {}
    if InLeftContext($A(m), captures):
        produce $(captures["m"])
"""),
        (LsystemCpp, ".lcpp", """\
    LpyPatternCaptures captures;
    if (InLeftContext($A(m), captures)) {
        produce $(captures.at("m"));
    }
"""),
    ],
)
def test_module_capture_query_can_reinsert_the_matched_module(tmp_path, loader, suffix, body):
    model = tmp_path / ("module-capture-query" + suffix)
    model.write_text("Axiom: A(7)B\nproduction:\nB:\n" + body + "endlsystem\n")
    result = loader(str(model)).derive()
    assert [(module.name, module.args) for module in result] == [("A", [7]), ("A", [7])]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_malformed_module_capture_requires_a_named_variable(tmp_path, loader, suffix):
    model = tmp_path / ("invalid-module-capture" + suffix)
    model.write_text("Axiom: A\nproduction:\n$A(42):\n    produce B\nendlsystem\n")
    with pytest.raises((ValueError, RuntimeError, SyntaxError), match="Expected a named module capture"):
        loader(str(model))


@pytest.mark.parametrize(
    "loader, suffix, body",
    [
        (lpy.Lsystem, ".lpy", """\
    before = cursor.current()[0]
    first = next(cursor)[0]
    second = next(cursor)[0]
    produce D(before, first, second, n)
"""),
        (LsystemCpp, ".lcpp", """\
    if (cursor.position() != 1) return;
    const double before = cursor.current().args[0];
    const double first = cursor.next().args[0];
    const double second = cursor.next().args[0];
    if (cursor.position() != 2) return;
    produce D(before, first, second, n);
"""),
    ],
)
def test_iterator_capture_in_right_context_does_not_consume_a_module(tmp_path, loader, suffix, body):
    model = tmp_path / ("iterator-right" + suffix)
    model.write_text("Axiom: A(1)B(2)C(3)\nproduction:\nA(value) > ?I(cursor) B(n):\n" + body + "endlsystem\n")
    result = loader(str(model)).derive()
    assert [(module.name, module.args) for module in result] == [
        ("D", [2, 2, 3, 2]), ("B", [2]), ("C", [3]),
    ]


@pytest.mark.parametrize("backward", [False, True])
@pytest.mark.parametrize(
    "loader, suffix, expression",
    [
        (lpy.Lsystem, ".lpy", "first.current()[0] + last.current()[0]"),
        (LsystemCpp, ".lcpp", "first.current().args[0] + last.current().args[0]"),
    ],
)
def test_iterator_capture_at_predecessor_boundaries(tmp_path, loader, suffix, expression, backward):
    model = tmp_path / ("iterator-predecessor" + suffix)
    model.write_text(
        f"Axiom: C(3)A(1)B(2)\nproduction:\n?I(first) A(value) ?I(last):\n"
        f"    produce D({expression})\nendlsystem\n"
    )
    system = loader(str(model))
    if backward:
        system.context().backward()
    result = system.derive()
    assert [(module.name, module.args) for module in result] == [
        ("C", [3]), ("D", [4 if backward else 3]), ("B", [2]),
    ]


@pytest.mark.parametrize(
    "loader, suffix, body",
    [
        (lpy.Lsystem, ".lpy", "    if list(cursor) == []:\n        produce B\n"),
        (LsystemCpp, ".lcpp", "    if (cursor.at_end() && cursor.position() == 1) {\n        produce B;\n    }\n"),
    ],
)
def test_iterator_capture_at_end(tmp_path, loader, suffix, body):
    model = tmp_path / ("iterator-end" + suffix)
    model.write_text("Axiom: A\nproduction:\nA > ?I(cursor):\n" + body + "endlsystem\n")
    result = loader(str(model)).derive()
    assert [module.name for module in result] == ["B"]


@pytest.mark.parametrize(
    "loader, suffix, expression",
    [
        (lpy.Lsystem, ".lpy", "cursor.current()[0]"),
        (LsystemCpp, ".lcpp", "cursor.current().args[0]"),
    ],
)
def test_iterator_capture_in_left_context_does_not_consume_a_module(tmp_path, loader, suffix, expression):
    model = tmp_path / ("iterator-left" + suffix)
    model.write_text(
        f"Axiom: A(2)B(3)\nproduction:\nA(n) ?I(cursor) < B(value):\n"
        f"    produce C(n, {expression}, value)\nendlsystem\n"
    )
    result = loader(str(model)).derive()
    assert [(module.name, module.args) for module in result] == [("A", [2]), ("C", [2, 2, 3])]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_iterator_capture_requires_one_named_variable(tmp_path, loader, suffix):
    model = tmp_path / ("invalid-iterator" + suffix)
    model.write_text("Axiom: AB\nproduction:\nA > ?I(first, second):\n    produce C\nendlsystem\n")
    with pytest.raises((ValueError, RuntimeError, SyntaxError), match=r"Expected '\?I\(variable\)'"):
        loader(str(model))


def test_python_iterator_capture_survives_its_source_tree():
    system = lpy.Lsystem()
    system.setCode("""\
Axiom: A
production:
A > ?I(cursor) B(n):
    global saved
    saved = cursor
    produce C(n)
""")
    source = lpy.AxialTree("AB(2)D(3)")
    derived = system.derive(source, 0, 1)
    assert derived[0].name == "C"
    source.clear()
    del source
    cursor = system.context().get("saved", None)
    cursor.current()[0] = 4
    assert [(module.name, module.args) for module in cursor] == [("B", [4]), ("D", [3])]


@pytest.mark.parametrize(
    "tree_type, module_type, pattern_type, context_type",
    [
        (lpy.AxialTree, lpy.ParamModule, lpy.PatternModule, lpy.LsysContext),
        (AxialTree, lambda name: LsystemCpp().makeModule(name), PatternModuleCpp, LsysContextCpp),
    ],
)
def test_shared_tree_search_and_empty_production(tree_type, module_type, pattern_type, context_type):
    first = module_type("A")
    second = module_type("A")
    second.append(7)
    tree = tree_type([first, second])
    assert tree.count("A") == 2
    assert tree.count("A", 1) == tree.count(second) == 1
    assert tree.find("A", 1) == 1
    assert tree.find(pattern_type("A"), 1) is None
    assert tree.find("A", 2, 0) is None
    context = context_type()
    assert type(context.get_nproduction()) is tree_type


def test_replace_multiple_module_predecessor_and_zero_width():
    tree = lpy.AxialTree("ABCAB")
    assert str(tree.replace("AB", "D")) == "DCD"
    assert tree.replace(lpy.PatternString(""), "D") == tree


def test_tree_module_access_is_writable_for_both_backends():
    payload = object()
    tree = lpy.AxialTree([lpy.ParamModule("A", payload)])
    indexed = tree[0]
    iterated = next(iter(tree))
    assert type(indexed) is type(iterated) is lpy.ParamModule
    assert iterated[0] is payload
    indexed.append(2)
    assert iterated.args == [payload, 2]
    iterated[1] = 3
    assert tree[0][1] == 3

    native = AxialTree([LsystemCpp().makeModule("A", 1, "leaf")])
    indexed = native[0]
    iterated = next(iter(native))
    indexed[0] = 2
    assert iterated.args == [2, "leaf"]
    iterated[-1] = "bud"
    assert native[0].args == [2, "bud"]


def test_axial_tree_backend_names_and_copy_on_write():
    system = LsystemCpp()
    assert not hasattr(lpy, "AxialTreePython")
    assert not hasattr(lpy, "AxialTreeCpp")
    assert lpy.AxialTree.__name__ == "AxialTree"
    assert not hasattr(lpy, "ModuleStringCpp")
    original = AxialTree([system.makeModule("["), system.makeModule("F", 2), system.makeModule("]")])
    modified = AxialTree(original)
    del modified[-1]
    assert not modified.wellBracketed()
    assert original.wellBracketed()
    assert [module.name for module in original] == ["[", "F", "]"]


@pytest.mark.parametrize(
    "loader, suffix, comment",
    [(lpy.Lsystem, ".lpy", "#"), (LsystemCpp, ".lcpp", "//")],
)
def test_filters_follow_source_order_and_can_be_cleared(tmp_path, loader, suffix, comment):
    model = tmp_path / ("ordered-filters" + suffix)
    model.write_text(f"""\
module SharedFilterGap, SharedFilterMarker
module SharedFilterAlias = SharedFilterGap
ignore: SharedFilterAlias +- {comment} top-level filter
Axiom: A SharedFilterGap +- B X SharedFilterMarker C Y SharedFilterMarker D Z SharedFilterMarker E
production:
A < B:
    produce P
consider: X C Y D
X < C:
    produce Q
ignore: {comment} reset
Y < D:
    produce R
ignore: SharedFilterMarker
Z < E:
    produce S
endlsystem
""")
    result = loader(str(model)).derive()
    assert [module.name for module in result] == [
        "A", "SharedFilterGap", "+", "-", "P",
        "X", "SharedFilterMarker", "Q", "Y", "SharedFilterMarker", "D", "Z", "SharedFilterMarker", "S",
    ]


def test_python_filter_arguments_are_evaluated_once_in_source_order():
    calls = []

    def record(value):
        calls.append(value)
        return value

    system = lpy.Lsystem()
    system.setCode("""\
module FilterArgumentGap
ignore: FilterArgumentGap(record(1)) FilterArgumentGap(record(2))
Axiom: A FilterArgumentGap B
production:
A < B --> C
""", parameters={"record": record})
    assert calls == [1, 2]
    assert [module.name for module in system.derive()] == ["A", "FilterArgumentGap", "C"]
    assert calls == [1, 2]


@pytest.mark.parametrize(
    "loader, suffix, body",
    [
        (lpy.Lsystem, ".lpy", "    if InRightContext(B):\n        produce C\n"),
        (LsystemCpp, ".lcpp", "    if (InRightContext(B)) {\n        produce C;\n    }\n"),
    ],
)
def test_context_query_uses_the_rule_filter(tmp_path, loader, suffix, body):
    model = tmp_path / ("query-filter" + suffix)
    model.write_text(
        "Axiom: A+B X+B\nproduction:\nignore: +\nA:\n" + body
        + "consider:\nX:\n" + body + "endlsystem\n"
    )
    result = loader(str(model)).derive()
    assert [module.name for module in result] == ["C", "+", "B", "X", "+", "B"]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_filter_requires_colon(tmp_path, loader, suffix):
    model = tmp_path / ("malformed-filter" + suffix)
    model.write_text("Axiom: AB\nproduction:\nignore B\nA:\n    produce C\nendlsystem\n")
    with pytest.raises((ValueError, RuntimeError, SyntaxError), match="Cannot find ':' after ignore"):
        loader(str(model))


@pytest.mark.parametrize(
    "loader, suffix, host, first, second",
    [
        (lpy.Lsystem, ".lpy", "", "1 + 0", "1 + 1"),
        (LsystemCpp, ".lcpp", "namespace rule_groups { constexpr int first = 1; }\n",
         "rule_groups::first", "rule_groups::first == 1 ? 2 : 3"),
    ],
)
def test_rule_groups_use_host_expressions_and_keep_default_fallback(tmp_path, loader, suffix, host, first, second):
    model = tmp_path / ("grouped-rules" + suffix)
    model.write_text(host + f"""\
Axiom: A(1)B(2)C(3)
production:
group {first}:
A(x):
    produce A(x + 10)
group {second}:
A(x):
    produce A(x + 20)
endgroup
A(x):
    produce A(x + 1)
B(x):
    produce B(x + 100)
group 0:
C(x):
    produce C(x + 1000)
endlsystem
""")
    system = loader(str(model))
    assert system.nbGroups() == 3
    assert [system.nbProductionRules(group) for group in range(3)] == [3, 1, 1]
    assert [system.productionRule(0, group).groupId for group in range(3)] == [0, 1, 2]

    def values():
        result = system.derive()
        return [module.args[0] for module in result]

    # Declaring a group does not select it for derivation.
    assert system.context().getGroup() == 0
    assert values() == [2, 102, 1003]
    system.context().useGroup(1)
    assert values() == [11, 102, 1003]
    system.context().useGroup(2)
    assert values() == [21, 102, 1003]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
@pytest.mark.parametrize(
    "group, diagnostic",
    [("group -1:", "Invalid value for group"), ("group 2", "Cannot find value and ':' after group"),
     ("group :", "Cannot find value and ':' after group")],
)
def test_group_directive_diagnostics(tmp_path, loader, suffix, group, diagnostic):
    model = tmp_path / ("invalid-group" + suffix)
    model.write_text(f"Axiom: A\nproduction:\n{group}\nA:\n    produce B\nendlsystem\n")
    with pytest.raises((ValueError, RuntimeError, SyntaxError), match=diagnostic):
        loader(str(model))


@pytest.mark.parametrize(
    "loader, suffix, host, depth",
    [
        (lpy.Lsystem, ".lpy", "DEPTH = 1\n", "DEPTH + 1"),
        (LsystemCpp, ".lcpp", "constexpr int DEPTH = 1;\n", "DEPTH + 1"),
    ],
)
def test_decomposition_uses_its_own_rule_groups_and_maximum_depth(tmp_path, loader, suffix, host, depth):
    model = tmp_path / ("decomposition" + suffix)
    model.write_text(host + f"""\
Axiom: A(1)
derivation length: 1 + 0
production:
A(x):
    produce B(x)
decomposition:
maximum depth: {depth}
group 1:
B(x):
    produce C(x + 10)
endgroup
B(x):
    produce C(x + 1)
C(x):
    produce D(x + 1)
D(x):
    produce E(x + 1)
endlsystem
""")
    system = loader(str(model))
    assert system.derivationLength == 1
    assert system.decompositionMaxDepth == 2
    assert system.nbProductionRules(0) == 1
    assert system.nbDecompositionRules(0) == 3
    assert system.nbDecompositionRules(1) == 1

    default = system.derive()
    assert [(module.name, module.args) for module in default] == [("D", [3])]
    system.context().useGroup(1)
    grouped = system.derive()
    assert [(module.name, module.args) for module in grouped] == [("D", [12])]
    system.decompositionMaxDepth = 1
    shallower = system.derive()
    assert [(module.name, module.args) for module in shallower] == [("C", [11])]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_decomposition_depth_requires_a_value(tmp_path, loader, suffix):
    model = tmp_path / ("missing-decomposition-depth" + suffix)
    model.write_text("Axiom: A\ndecomposition:\nmaximum depth:\nA:\n    produce B\nendlsystem\n")
    with pytest.raises((ValueError, RuntimeError, SyntaxError), match="Cannot find value for maximum depth"):
        loader(str(model))


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_model_can_have_only_decomposition_rules(tmp_path, loader, suffix):
    model = tmp_path / ("decomposition-only" + suffix)
    model.write_text("Axiom: A(1)\ndecomposition:\nmaximum depth: 1\nA(x):\n    produce B(x + 1)\nendlsystem\n")
    system = loader(str(model))
    assert system.nbProductionRules(0) == 0
    result = system.derive()
    assert [(module.name, module.args) for module in result] == [("B", [2])]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_builder_keeps_rule_ids_and_filters_local_to_each_section_and_group(tmp_path, loader, suffix):
    model = tmp_path / ("builder" + suffix)
    model.write_text("""\
Axiom: A+B
production:
group 1:
ignore: +
A < B:
    produce X
endgroup
ignore:
B:
    produce Y
decomposition:
maximum depth: 1
group 1:
ignore: +
A < X:
    produce Z
endgroup
ignore:
Y:
    produce W
endlsystem
""")
    system = loader(str(model))
    for group in (0, 1):
        assert system.nbProductionRules(group) == system.nbDecompositionRules(group) == 1
        assert system.productionRule(0, group).id == system.decompositionRule(0, group).id == 0
        assert system.productionRule(0, group).groupId == system.decompositionRule(0, group).groupId == group
    default = system.derive()
    assert [module.name for module in default] == ["A", "+", "W"]
    system.context().useGroup(1)
    grouped = system.derive()
    assert [module.name for module in grouped] == ["A", "+", "Z"]


@pytest.mark.parametrize(
    "loader, suffix, host",
    [
        (lpy.Lsystem, ".lpy", "calls = 0\ndef next_value():\n    global calls\n    calls += 1\n    return calls\n"),
        (LsystemCpp, ".lcpp", "int calls = 0;\nint next_value() { return ++calls; }\n"),
    ],
)
def test_builder_applies_numeric_directives_after_backend_evaluation(tmp_path, loader, suffix, host):
    model = tmp_path / ("numeric-directives" + suffix)
    model.write_text(host + """\
Axiom: A
derivation length: next_value()
production:
A:
    produce B
decomposition:
maximum depth: next_value()
maximum depth: next_value()
B:
    produce C
C:
    produce D
D:
    produce E
endlsystem
""")
    system = loader(str(model))
    assert system.derivationLength == 1
    assert system.decompositionMaxDepth == 3
    result = system.derive()
    assert [module.name for module in result] == ["E"]


def test_python_builder_keeps_distinct_depths_and_loads_namespace_values():
    system = lpy.Lsystem()
    system.setCode("""\
__derivation_length__ = 2
Axiom: A
decomposition:
maximum depth: __derivation_length__ + 1
A:
    produce B
interpretation:
maximum depth: 4.5
B:
    produce F
endlsystem
""")
    assert system.derivationLength == 2
    assert system.decompositionMaxDepth == 3
    assert system.interpretationMaxDepth == 4


def test_cpp_builder_evaluates_bindings_and_settings_before_rule_groups(tmp_path):
    model = tmp_path / "build-phases.lcpp"
    model.write_text("""\
int phase = 0;
module BuilderPhase(x): scale = ++phase
Axiom: BuilderPhase(1)
production:
group ++phase:
BuilderPhase(x):
    produce B(static_cast<double>(phase))
endgroup
derivation length: ++phase
endlsystem
""")
    system = LsystemCpp(str(model))
    assert system.derivationLength == 2
    assert system.nbProductionRules(3) == 1
    context = system.context()
    with context:
        assert system.axiom[0].mclass.scale == 1
        context.useGroup(3)
        assert [module.args for module in system.derive()] == [[3]]


@pytest.mark.parametrize(
    "loader, suffix, host",
    [(lpy.Lsystem, ".lpy", "DEPTH = 1\n"), (LsystemCpp, ".lcpp", "constexpr int DEPTH = 1;\n")],
)
@pytest.mark.parametrize("section", ["interpretation", "homomorphism"])
def test_file_interpretation_uses_its_own_rule_groups_and_maximum_depth(tmp_path, loader, suffix, host, section):
    model = tmp_path / ("interpretation" + suffix)
    model.write_text(host + f"""\
Axiom: A(1)
production:
A(x):
    produce B(x)
decomposition:
maximum depth: 1
B(x):
    produce C(x + 1)
C(x):
    produce X
{section}:
maximum depth: DEPTH + 1
group 1:
C(x):
    produce D(x + 10)
endgroup
C(x):
    produce D(x + 1)
D(x):
    produce F(x + 1)
F(x):
    produce G(x + 1)
endlsystem
""")
    system = loader(str(model))
    assert system.decompositionMaxDepth == 1
    assert system.interpretationMaxDepth == 2
    assert system.nbProductionRules(0) == 1
    assert system.nbDecompositionRules(0) == 2
    assert system.nbInterpretationRules(0) == 3
    assert system.nbInterpretationRules(1) == 1

    derived = system.derive()
    assert [(module.name, module.args) for module in derived] == [("C", [2])]
    assert [(module.name, module.args) for module in system.interpret(derived)] == [("F", [4])]
    system.context().useGroup(1)
    derived = system.derive()
    assert [(module.name, module.args) for module in system.interpret(derived)] == [("F", [13])]
    system.interpretationMaxDepth = 1
    assert [(module.name, module.args) for module in system.interpret(derived)] == [("D", [12])]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_file_with_only_interpretation_rules_uses_default_depth(tmp_path, loader, suffix):
    model = tmp_path / ("interpretation-only" + suffix)
    model.write_text("""\
Axiom: A(1)
interpretation:
A(x):
    produce F(x + 1)
F(x):
    produce G(x + 1)
endlsystem
""")
    system = loader(str(model))
    assert system.nbProductionRules(0) == 0
    assert system.interpretationMaxDepth == 1
    assert [(module.name, module.args) for module in system.interpret(system.axiom)] == [("F", [2])]


@pytest.mark.parametrize("loader, suffix", [(lpy.Lsystem, ".lpy"), (LsystemCpp, ".lcpp")])
def test_interpretation_depth_requires_a_value(tmp_path, loader, suffix):
    model = tmp_path / ("missing-interpretation-depth" + suffix)
    model.write_text("Axiom: A\ninterpretation:\nmaximum depth:\nA:\n    produce F\nendlsystem\n")
    with pytest.raises((ValueError, RuntimeError, SyntaxError), match="Cannot find value for maximum depth"):
        loader(str(model))


def test_python_can_simulate_and_render_a_native_file(tmp_path):
    model = tmp_path / "croissance native.lcpp"
    model.write_text("""\
module NativeShoot(length)
Axiom: NativeShoot(2)
derivation length: 3
production:
NativeShoot(length):
    produce NativeShoot(length + 1)
interpretation:
NativeShoot(length):
    produce F(length)
endlsystem
""")
    system = LsystemCpp(model)
    derived = system.iterate()
    assert derived[0].getParameter("length") == 5
    result = system.simulate()
    assert isinstance(result, AxialTree)
    assert [(module.name, module.args) for module in result] == [("F", [5])]

    system.read(model)
    drawable = system.simulate(iterations=1)
    assert isinstance(drawable, lpy.AxialTree)
    assert drawable[0].mclass.id == result[0].mclass.id
    assert drawable[0].args == [3]
    assert len(lpy.Lsystem().sceneInterpretation(drawable)) == 1


def test_turtle_reads_and_writes_user_coordinates_in_typed_fields():
    from openalea.plantgl.all import BoundingBox

    system = LsystemCpp()
    system.setCode("""\
struct Position { double x, y, z; };
std::array<double, 3> lpy_turtle_coordinates(const Position& p) { return {p.x, p.y, p.z}; }
double last_z = -1;
void lpy_set_turtle_coordinates(Position& p, const std::array<double, 3>& coords) {
    p = Position{coords[0], coords[1], coords[2]};
    last_z = p.z;
}
module MoveTo(Position point), GetPos(Position point), F(double length)
module RecordedCoordinates(double original, double observed)
Axiom: MoveTo(Position{2, 3, 4}) F(2) GetPos(Position{0, 0, 0})
production:
GetPos(p):
    produce RecordedCoordinates(p.as<Position>().z, last_z)
endlsystem
""")
    tree = system.axiom
    assert tree[1].getParameter("length") == 2
    assert tree[2].getParameterNames() == ["point"]
    scene = system.sceneInterpretation(tree)
    assert len(scene) == 1
    bounds = BoundingBox(scene[0].geometry)
    assert bounds.lowerLeftCorner.z == pytest.approx(4)
    assert bounds.upperRightCorner.z == pytest.approx(6)
    # Scene interpretation leaves the source untouched. Skip query evaluation to read its original field.
    assert system.derive(tree, 0, 1, previouslyinterpreted=True)[-1].args == [0, 6]
    assert system.derive(tree, 1)[-1].args == [6, 6]


def test_turtle_reads_captured_position_in_an_undeclared_graphic_module():
    from openalea.plantgl.all import BoundingBox

    system = LsystemCpp()
    system.setCode("""\
struct Point { double z; };
std::array<double, 3> lpy_turtle_coordinates(const Point& p) { return {0, 0, p.z}; }
module Mark(Point point)
Axiom: Mark(Point{5})
interpretation:
Mark(p):
    produce MoveTo(p) F(2)
endlsystem
""")
    scene = system.sceneInterpretation(system.axiom)
    bounds = BoundingBox(scene[0].geometry)
    assert bounds.lowerLeftCorner.z == pytest.approx(5)
    assert bounds.upperRightCorner.z == pytest.approx(7)


def test_native_scene_matches_python_turtle_on_branching_model():
    from pathlib import Path

    from openalea.plantgl.all import BoundingBox

    model = Path(__file__).resolve().parents[1] / "share" / "examples" / "lcpp" / "branching.lcpp"
    system = LsystemCpp(model)
    derived = system.derive()
    native_scene = system.sceneInterpretation(derived)
    commands = system.interpret(derived)
    python_scene = lpy.Lsystem().sceneInterpretation(commands)
    assert len(native_scene) == len(python_scene) == 63

    for native, python in zip(native_scene, python_scene):
        native_bounds = BoundingBox(native.geometry)
        python_bounds = BoundingBox(python.geometry)
        assert tuple(native_bounds.lowerLeftCorner) == pytest.approx(tuple(python_bounds.lowerLeftCorner))
        assert tuple(native_bounds.upperRightCorner) == pytest.approx(tuple(python_bounds.upperRightCorner))


def test_native_rule_successors_cache_constants_and_keep_dynamic_captures():
    system = LsystemCpp()
    system.setCode(
        """int next_value() {
    static int calls = 0;
    return ++calls;
}
module ArrowLiteral, ArrowDynamic, ArrowExplicit, ArrowRemove
Axiom: ArrowLiteral(9) ArrowDynamic(1,2,3,4,5) ArrowExplicit ArrowRemove
derivation length: 1
production:
ArrowLiteral(x) --> ArrowLiteral(0)
ArrowDynamic(a,b,c,d,e) --> ArrowDynamic(e,d,c,b,a)
ArrowExplicit -static-> ArrowExplicit(next_value())
ArrowRemove -->
"""
    )
    assert system.productionRule(0).parameterNames() == []
    assert system.productionRule(1).parameterNames() == ["a", "b", "c", "d", "e"]
    expected = [("ArrowLiteral", [0]), ("ArrowDynamic", [5, 4, 3, 2, 1]), ("ArrowExplicit", [1])]
    for _ in range(2):
        assert [(module.name, module.args) for module in system.derive()] == expected


def test_native_apply_to_commits_only_completed_dynamic_productions():
    system = LsystemCpp()
    system.setCode(
        """module Input, Output, Tail
Axiom: Input(1)
production:
Input(x):
    if (x == 0) return;
    if (x == 1) {
        produce Output(x)
    }
    nproduce Output(x)
    if (x == 2) throw 2;
    produce Tail
"""
    )
    rule = system.productionRule(0)
    target = AxialTree()
    assert not rule.applyTo(target, [0])
    assert rule.applyTo(target, [1])
    with pytest.raises(RuntimeError, match=r"exception in C\+\+ rule body"):
        rule.applyTo(target, [2])
    assert [(module.name, module.args) for module in target] == [("Output", [1])]
    assert rule.applyTo(target, [3], eBackward)
    assert [(module.name, module.args) for module in target] == [
        ("Output", [3]), ("Tail", []), ("Output", [1]),
    ]


def test_lcpp_scalar_types_survive_axiom_captures_and_production_commands(tmp_path):
    model = tmp_path / "typed-values.lcpp"
    model.write_text(r"""
constexpr std::int64_t exact = 9007199254740993LL;
constexpr std::uint64_t largest = 18446744073709551615ULL;
const std::string label("é\0x", 4);

module TypedInput, TypedOutput
Axiom: TypedInput(true, exact, largest, std::numeric_limits<std::int64_t>::min(), 1.25, label)
production:
TypedInput(flag, signedValue if signedValue.as<std::int64_t>() == exact, unsignedValue, smallest, real, text):
    if (!flag.as<bool>() || unsignedValue.as<std::uint64_t>() != largest || text.text() != label) return;
    const auto sample = makestring(TypedOutput(flag, signedValue, unsignedValue, smallest, real, text));
    nproduce N(sample[0].args[2], sample[0].args[5])
    nsproduce(sample);
    produce TypedOutput(flag, signedValue, unsignedValue, smallest, real, text)
endlsystem
""", encoding="utf-8")
    system = LsystemCpp(model)
    values = [True, 2**53 + 1, 2**64 - 1, -(2**63), 1.25, "é\0x"]
    assert system.axiom[0].args == values
    result = system.derive()
    assert [module.name for module in result] == ["N", "TypedOutput", "TypedOutput"]
    assert result[0].args == [2**64 - 1, "é\0x"]
    for module in list(result)[1:]:
        assert module.args == values
        assert [type(value) for value in module.args] == [bool, int, int, int, float, str]


def test_lcpp_typed_iterators_context_queries_and_unpacking(tmp_path):
    model = tmp_path / "typed-packs.lcpp"
    model.write_text("""\
module TypedPacked(value, label), TypedResult(start, value, label)
Axiom: T TypedPacked(true, 18446744073709551615ULL, "leaf")
production:
T ?I(cursor):
    LpyCaptures captures;
    if (!InRightContext(TypedPacked(*pos, **kw), captures)) return;
    const auto& pos = captures.at("pos");
    const auto& kw = captures.at("kw");
    const auto lookahead = cursor.current();
    const auto sample = makestring(TypedResult(*pos, **kw));
    nproduce Q(lookahead.args[1], kw.at("label"))
    nsproduce(sample);
    produce U(pos[0], kw.at("value"))
endlsystem
""")
    system = LsystemCpp(model)
    assert [(module.name, module.args) for module in system.derive()] == [
        ("Q", [2**64 - 1, "leaf"]),
        ("TypedResult", [True, 2**64 - 1, "leaf"]),
        ("U", [True, 2**64 - 1]),
        ("TypedPacked", [True, 2**64 - 1, "leaf"]),
    ]


def test_lcpp_fixed_pattern_values_keep_their_types(tmp_path):
    model = tmp_path / "typed-fixed-values.lcpp"
    model.write_text("""
Axiom: A(true, 9007199254740993LL, "leaf") A(false, 9007199254740993LL, "leaf") A(true, 9007199254740992LL, "leaf")
production:
A(true, 9007199254740993LL, "leaf"):
    produce B("matched")
endlsystem
""")
    system = LsystemCpp(model)
    assert [(module.name, module.args) for module in system.derive()] == [
        ("B", ["matched"]),
        ("A", [False, 2**53 + 1, "leaf"]),
        ("A", [True, 2**53, "leaf"]),
    ]


def test_module_factory_uses_the_owning_model_signature():
    python = lpy.Lsystem()
    native = LsystemCpp()
    python.setCode("module FactoryValue(x), FactoryAlias = FactoryValue\nAxiom: FactoryValue(None)\n")
    rule = "production:\nFactoryValue(x) --> FactoryValue(x)\n"
    native.setCode("module FactoryValue(int x), FactoryAlias = FactoryValue\nAxiom: FactoryValue(1)\n" + rule)

    token = object()
    py_value = python.makeModule("FactoryAlias", token)
    cpp_value = native.makeModule("FactoryAlias", 3.75)
    for system, module in ((python, py_value), (native, cpp_value)):
        assert type(module) is type(system.axiom[0]) is type(next(iter(system.axiom))) is ParamModule
        assert module.name == "FactoryValue"
    assert py_value.getParameter("x") is token
    assert cpp_value.getParameter("x") == 3
    with pytest.raises(ValueError):
        native.makeModule("FactoryValue")
    with pytest.raises((ValueError, TypeError)):
        native.makeModule("FactoryValue", object())

    native.setCode('module FactoryValue(std::string x)\nAxiom: FactoryValue("new")\n' + rule)
    assert native.makeModule("FactoryValue", "text").args == ["text"]
    cpp_value.setParameter("x", 4.5)
    assert cpp_value.args == [4]
    assert python.makeModule("FactoryValue", token)[0] is token

    for system in (python, native):
        system.clear()
        assert len(system.axiom) == 0
        assert system.nbProductionRules() == 0
        assert not system.context().isDeclared("FactoryAlias")
        assert system.getLastComputedScene() is None

    assert native.makeModule("FactoryValue", 3.75).args == [3.75]
    assert cpp_value.args == [4]
    assert python.makeModule("FactoryValue", token)[0] is token
    assert len(python.context()["__lsystem__"].axiom) == 0


def test_empty_module_retains_its_backend_after_leaving_the_system():
    token = object()
    py_module = lpy.Lsystem().makeModule("EmptyFactoryModule")
    native_module = LsystemCpp().makeModule("EmptyFactoryModule")
    py_module.append(token)
    assert py_module[0] is token
    with pytest.raises(TypeError):
        native_module.append(token)
    native_module.append(7)
    assert native_module.args == [7]


def test_shared_module_crosses_tree_bindings_with_convertible_arguments():
    native_module = LsystemCpp().makeModule("A", 2)
    python_tree = lpy.AxialTree([native_module])
    assert str(python_tree) == "A(2)"
    replaced = lpy.AxialTree("A").replace("A", native_module)
    assert str(replaced) == "A(2)"
    token = object()
    with pytest.raises(TypeError):
        replaced[0].append(token)
    python_copy = replaced.toAxialTree()
    python_copy[0].append(token)
    assert python_copy[0][-1] is token
    assert replaced[0].args == [2]


@pytest.mark.parametrize("loader", [lpy.Lsystem, LsystemCpp])
def test_axial_tree_borrowed_modules_survive_structural_edits(loader):
    system = loader()
    tree = AxialTree([system.makeModule("A", 1), system.makeModule("B", 2)])
    before = AxialTree(tree)
    cursor = iter(tree)
    assert iter(cursor) is cursor
    first = next(cursor)
    after = AxialTree(tree)
    first[0] = 3
    assert tree[0][0] == 3 and before[0][0] == after[0][0] == 1
    last = tree[-1]
    tree.clear()
    assert next(cursor)[0] == last[0] == 2
    del tree, cursor
    last[0] = 4
    assert last[0] == 4 and first[0] == 3


def test_axial_tree_passes_between_derivation_backends():
    python, cpp = lpy.Lsystem(), LsystemCpp()
    python.setCode("Axiom: F(1)\nproduction:\nF(x) --> F(x+1)\n")
    cpp.setCode("Axiom: F(2)\nproduction:\nF(x) --> F(x+1)\n")
    assert cpp.derive(python.axiom, 1)[0].args == [2]
    assert python.derive(cpp.axiom, 1)[0].args == [3]
    cpp.axiom = python.axiom
    assert cpp.derive(1)[0].args == [2]
    with pytest.raises(TypeError):
        cpp.derive(AxialTree([ParamModule("F", object())]), 1)


def test_mixed_tree_display_uses_each_modules_fields():
    class Label:
        def __str__(self):
            return "visible"

        def __repr__(self):
            return "<label>"

    native = LsystemCpp()
    python = lpy.Lsystem()
    tree = AxialTree([python.makeModule("A", Label()), native.makeModule("B", "a'b", True, 2**64 - 1)])
    assert str(tree) == "A(visible)B(a'b,True,18446744073709551615)"
    assert repr(tree) == """AxialTree(A(<label>)B("a'b",True,18446744073709551615))"""
    assert tree.str_slice(0, 1) == str(tree[0])


def test_render_mixed_tree_with_backend_specific_fields():
    from openalea.plantgl.all import BoundingBox, PglTurtle, Vector3

    native = LsystemCpp()
    native.setCode("""\
struct Point { double z; };
std::array<double, 3> lpy_turtle_coordinates(const Point& p) { return {0, 0, p.z}; }
module MoveTo(Point p)
Axiom: MoveTo(Point{5})
production:
MoveTo(p) --> MoveTo(p)
""")
    python = lpy.Lsystem()
    tree = AxialTree([native.axiom[0], python.makeModule("F", 2),
                      python.makeModule("MoveTo", Vector3(0, 0, 11)), native.makeModule("F", 3)])
    assert str(tree[0]) == f"{tree[0].name}(<C++ object>)"
    turtle = PglTurtle()
    lpy.turtle_interpretation(tree, turtle)
    for scene in (native.sceneInterpretation(tree), python.sceneInterpretation(tree),
                  lpy.generateScene(tree, PglTurtle()), turtle.getScene()):
        assert [shape.id for shape in scene] == [1, 3]
        bounds = [BoundingBox(shape.geometry) for shape in scene]
        assert [box.lowerLeftCorner.z for box in bounds] == pytest.approx([5, 11])
        assert [box.upperRightCorner.z for box in bounds] == pytest.approx([7, 14])
    assert len(python.sceneInterpretation(AxialTree())) == len(native.sceneInterpretation(AxialTree())) == 0

    rendered = []

    class Plotter:
        def plot(self, scene):
            rendered.append([shape.id for shape in scene])

    python.context().setPostDraw(lambda: rendered.append("PostDraw"))
    lpy.registerPlotter(Plotter())
    try:
        native.plot(tree)
        python.plot(tree)
        lpy.plot(tree)
        lpy.plot(tree, PglTurtle())
    finally:
        lpy.cleanPlotter()
    assert rendered == [[1, 3], [1, 3], "PostDraw", [1, 3], [1, 3]]


@pytest.mark.parametrize(
    ("system_type", "hook"),
    [
        (lpy.Lsystem, 'def StartInterpretation():\n    raise RuntimeError("StartInterpretation")\n'),
        (LsystemCpp, "void StartInterpretation() { throw 1; }\n"),
    ],
)
def test_interpretation_steps_are_independent(system_type, hook):
    from openalea.plantgl.all import BoundingBox

    system = system_type()
    system.setCode(hook + """\
module PhaseInput(x)
Axiom: PhaseInput(2)
interpretation:
PhaseInput(x):
    produce F(x + 1) GetPos(0, 0, 0)
F(x):
    produce F(x + 100)
group 1:
PhaseInput(x):
    produce F(x) GetPos(0, 0, 0)
endgroup
""")
    source = system.axiom
    assert system.applyInterpretationRules(source)[0].args == [3]
    system.context().useGroup(1)
    commands = system.applyInterpretationRules(source)
    assert [(module.name, module.args) for module in commands] == [("F", [2]), ("?P", [0, 0, 0])]
    assert str(source) == "PhaseInput(2)"

    query = commands[1]
    scene = system.renderScene(commands)
    assert len(scene) == 1
    assert BoundingBox(scene[0].geometry).upperRightCorner.z == pytest.approx(2)
    assert query.args == commands[1].args == [0, 0, 0]
    system.applyTurtleQueries(commands)
    assert query.args == commands[1].args == pytest.approx([0, 0, 2])
    assert commands[0].args == [2]
    with pytest.raises(RuntimeError, match="StartInterpretation"):
        system.sceneInterpretation(source)


@pytest.mark.parametrize("host_type", [lpy.Lsystem, LsystemCpp])
@pytest.mark.parametrize("operation", ["renderScene", "applyTurtleQueries"])
def test_turtle_interpreter_keeps_backend_error_handler(host_type, operation):
    system = host_type()
    tree = AxialTree([system.makeModule("["), system.makeModule("F", 1)])
    with pytest.raises(ValueError, match="Ill-formed string in interpretation: unmatched brackets"):
        getattr(system, operation)(tree)


def test_interpretation_steps_work_with_mixed_tree_storage():
    python, native = lpy.Lsystem(), LsystemCpp()
    for system in (python, native):
        tree = AxialTree([python.makeModule("F", 2), native.makeModule("GetPos", 0, 0, 0),
                          native.makeModule("F", 3), python.makeModule("GetPos", 0, 0, 0)])
        native_position, python_position = tree[1], tree[3]
        assert len(system.renderScene(tree)) == 2
        assert native_position.args == python_position.args == [0, 0, 0]
        system.applyTurtleQueries(tree)
        assert native_position.args == pytest.approx([0, 0, 2])
        assert python_position.args == pytest.approx([0, 0, 5])


def test_direct_turtle_queries_update_borrowed_fields():
    from openalea.plantgl.all import PglTurtle

    native = LsystemCpp()
    python = lpy.Lsystem()
    tree = AxialTree([python.makeModule("F", 2), native.makeModule("GetPos", 0, 0, 0),
                      python.makeModule("F", 3), python.makeModule("GetPos", 0, 0, 0)])
    native_position, python_position = tree[1], tree[3]
    lpy.turtle_interpretation(tree, PglTurtle())
    assert native_position.args == pytest.approx([0, 0, 2])
    assert python_position.args == pytest.approx([0, 0, 5])


@pytest.mark.parametrize("host_type", [lpy.Lsystem, LsystemCpp])
def test_getpos_preserves_argument_representations(host_type):
    from openalea.plantgl.all import Vector3

    python, native = lpy.Lsystem(), LsystemCpp()
    coordinates = [0, 0, 0]
    tree = AxialTree([native.makeModule("F", 2),
                      python.makeModule("GetPos"),
                      native.makeModule("GetPos"),
                      python.makeModule("GetPos", coordinates),
                      ParamModule("GetPos")])
    python_query, native_query, list_query, fallback_query = (tree[i] for i in range(1, 5))

    host_type().applyTurtleQueries(tree)

    assert python_query.args == [Vector3(0, 0, 2)]
    assert native_query.args == [Vector3(0, 0, 2)]
    assert list_query.args[0] is coordinates
    assert coordinates == [0, 0, 2]
    assert fallback_query.args == [Vector3(0, 0, 2)]


@pytest.mark.parametrize("host_type", [lpy.Lsystem, LsystemCpp])
def test_turtle_query_writes_existing_fields(host_type):
    from openalea.plantgl.all import Vector3

    system = host_type()
    tree = AxialTree([system.makeModule("MoveTo", Vector3(1, 2, 3)),
                      system.makeModule("GetPos", 0),
                      system.makeModule("GetPos", 0, 0),
                      system.makeModule("GetPos", 0, 0, 0, "kept"),
                      system.makeModule("GetPos", Vector3(0, 0, 0)),
                      system.makeModule("GetHead")])
    system.applyTurtleQueries(tree)
    assert [module.args for module in tree[1:]] == [
        [1], [1, 2], [1, 2, 3, "kept"], [Vector3(1, 2, 3)], [Vector3(0, 0, 1)]
    ]


def test_packs_follow_the_named_prefix_of_a_partial_native_frame():
    native = LsystemCpp()
    native.setCode("""\
using Coordinates = std::array<double, 3>;
module GetFrame(Coordinates position)
module NativeFramePacks(int count, double headingZ, double positionZ)
Axiom: MoveTo(1, 2, 3) GetFrame(Coordinates{0, 0, 0})
production:
GetFrame(*args, **kw):
    const int count = args.size();
    const double headingZ = args[0].as<Coordinates>()[2];
    const double positionZ = kw.at("position").as<Coordinates>()[2];
    produce NativeFramePacks(count, headingZ, positionZ)
""")
    source = native.axiom
    native.applyTurtleQueries(source)
    assert native.derive(source, 0, 1, previouslyinterpreted=True)[-1].args == [3, 1, 3]

    python = lpy.Lsystem()
    python.setCode("""\
module PythonFramePacks(count, namedCount, headingZ)
Axiom: A
production:
GetFrame(-, *args, **kw):
    produce PythonFramePacks(len(args), len(kw), args[0].z)
""")
    # The first field is opaque to Python and is consumed by the ignored slot.
    assert python.derive(source, 0, 1, previouslyinterpreted=True)[-1].args == [3, 0, 1]


@pytest.mark.parametrize(("mode", "pattern", "expected_type", "expected_values"), [
    (1, "A(*values)", "list", [1, 2]),
    (2, "A(*values)", "ArgList", [1, 2]),
    (1, "*(*values)", "ArgList", ["A", 1, 2]),
    (2, "*(*values)", "ArgList", ["A", 1, 2]),
])
def test_python_positional_pack_keeps_its_legacy_container(mode, pattern, expected_type, expected_values):
    system = lpy.Lsystem()
    system.context().options.setSelection("Module matching", mode)
    system.setCode(f"""\
module PackResult(values, container)
Axiom: A(1, 2)
production:
{pattern}:
    produce PackResult(list(values), type(values).__name__)
""")
    assert system.derive()[0].args == [expected_values, expected_type]


@pytest.mark.parametrize(("axiom", "pattern", "observation", "foreign", "expected"), [
    ("Z", "x(A(a,b),0) < Z", "(a, b, a is b)", False, ([], [], True)),
    ("A(1) B(9) A(2) Z", "x(or(A(a),B(b)),3) < Z", "(a, b)", False, ([1, None, 2], [None, 9, None])),
    ('A("first","second") A("third") Z', "x(A(*items),2) < Z",
     "(type(items).__name__, [type(part).__name__ for part in items], [list(part) for part in items])",
     True, ("list", ["ArgList", "ArgList"], [["first", "second"], ["third"]])),
])
def test_python_repetition_captures_keep_order_and_container_types(axiom, pattern, observation, foreign, expected):
    system = lpy.Lsystem()
    system.setCode(f"""\
observed = []
Axiom: {axiom}
production:
{pattern}:
    observed.append({observation})
""")
    if foreign:
        native = LsystemCpp()
        native.setCode(f"Axiom: {axiom}")
        system.derive(native.axiom, 0, 1)
    else:
        system.derive()
    assert system.context()["observed"] == [expected]


def test_native_rule_captures_and_emits_default_getpos_vector():
    from openalea.plantgl.all import Vector3

    system = LsystemCpp()
    system.setCode("""\
using Position = std::array<double, 3>;
module CapturedHeight(double height)
Axiom: F(2) GetPos
production:
GetPos(p):
    const auto height = p.as<Position>()[2];
    produce MoveTo(p) CapturedHeight(height)
""")
    derived = system.derive()
    assert [module.args for module in derived] == [[2], [Vector3(0, 0, 2)], [2]]
    commands = derived + AxialTree([system.makeModule("GetPos")])
    system.applyTurtleQueries(commands)
    assert commands[-1].args == [Vector3(0, 0, 2)]


@pytest.mark.parametrize("host_type", [lpy.Lsystem, LsystemCpp])
def test_turtle_reports_invalid_scalar_and_vector_arguments(host_type):
    from openalea.plantgl.all import Vector3

    system = host_type()
    cases = [
        ("F", ("long",), "Invalid parameter 1 in turtle module 'F': expected a number"),
        ("Label", (3,), "Invalid parameter 1 in turtle module '@L': expected a string"),
        ("SetHead", (Vector3(0, 0, 1), 2), "Invalid parameter 2 in turtle module '@R': expected a three-dimensional vector"),
    ]
    for name, args, expected in cases:
        tree = AxialTree([system.makeModule(name, *args)])
        with pytest.raises(ValueError) as error:
            system.applyTurtleQueries(tree)
        assert str(error.value) == expected


def test_turtle_keeps_backend_numeric_conversions():
    python, native = lpy.Lsystem(), LsystemCpp()
    with pytest.raises(ValueError, match="expected an integer"):
        python.applyTurtleQueries(AxialTree([python.makeModule("SetColor", 1.0)]))
    native.applyTurtleQueries(AxialTree([native.makeModule("SetColor", 1.0)]))
    with pytest.raises(OverflowError):
        python.applyTurtleQueries(AxialTree([python.makeModule("SetColor", 0, 256, 1)]))
    with pytest.raises(ValueError, match="expected a color channel"):
        native.applyTurtleQueries(AxialTree([native.makeModule("SetColor", 0, 256, 1)]))


@pytest.mark.parametrize("host_type", [lpy.Lsystem, LsystemCpp], ids=["python", "cpp"])
@pytest.mark.parametrize("form", ["mixed", "scalar"])
def test_texture_transformation_applies_all_components(host_type, form):
    from math import pi

    from openalea.plantgl.all import ImageTexture, PglTurtle, Texture2D
    from testresources import get_filename

    system = host_type()
    if form == "scalar":
        system.setCode("Axiom: TextureTransformation(2, 3, 0.25, 0.75, 45, 0.125, 0.625) F(1)")
    elif host_type is lpy.Lsystem:
        system.setCode("""\
from openalea.plantgl.all import Vector2
Axiom: TextureTransformation(Vector2(2, 3), Vector2(0.25, 0.75), 45, Vector2(0.125, 0.625)) F(1)
""")
    else:
        system.setCode("""\
using UV = std::array<double, 2>;
module TextureTransformation(UV scaling, UV translation, double angle, UV center)
Axiom: TextureTransformation(UV{2, 3}, UV{0.25, 0.75}, 45, UV{0.125, 0.625}) F(1)
""")
    turtle = PglTurtle()
    turtle.setMaterial(turtle.getColor(), Texture2D(ImageTexture(get_filename("image/bjunipc.png"))))
    lpy.turtle_interpretation(system.axiom, turtle)

    scene = turtle.getScene()
    assert len(scene) == 1
    transformation = scene[0].appearance.transformation
    assert transformation is not None
    assert tuple(transformation.scale) == pytest.approx((2, 3))
    assert tuple(transformation.translation) == pytest.approx((0.25, 0.75))
    assert transformation.rotationAngle == pytest.approx(pi / 4)
    assert tuple(transformation.rotationCenter) == pytest.approx((0.125, 0.625))


@pytest.mark.parametrize("host_type", [lpy.Lsystem, LsystemCpp])
def test_getframe_fills_missing_fields_and_preserves_trailing_arguments(host_type):
    from openalea.plantgl.all import Vector3

    system = host_type()
    tree = AxialTree([system.makeModule("MoveTo", Vector3(1, 2, 3)),
                      system.makeModule("GetFrame"),
                      system.makeModule("GetFrame", "placeholder", 17),
                      system.makeModule("GetFrame", 0, 0, 0, 0, "kept")])
    system.applyTurtleQueries(tree)

    frame = [Vector3(1, 2, 3), Vector3(0, 0, 1), Vector3(1, 0, 0), Vector3(0, -1, 0)]
    assert [query.args for query in tree[1:]] == [frame, frame, frame + ["kept"]]


@pytest.mark.parametrize("typed_count", [1, 4])
def test_native_getframe_preserves_typed_fields(typed_count):
    names = ["position", "heading", "up", "left"][:typed_count]
    fields = [f"FramePoint {name}" for name in names]
    values = [f"FramePoint{{{{0, 0, 0}}, {tag}}}" for tag in range(10, 10 + typed_count)]
    if typed_count == 4:
        fields.append("int marker")
        values.append("91")
    pattern = "p,h,u,l" + (",marker" if typed_count == 4 else "")
    heading_component = "h.as<FramePoint>().coords[2]" if typed_count == 4 else "h.as<FrameVector>()[2]"
    marker = "marker.as<std::int64_t>()" if typed_count == 4 else "0"
    system = LsystemCpp()
    system.setCode(f"""\
using FrameVector = std::array<double, 3>;
struct FramePoint {{ FrameVector coords; int tag; }};
FrameVector lpy_turtle_coordinates(const FramePoint& point) {{ return point.coords; }}
void lpy_set_turtle_coordinates(FramePoint& point, const FrameVector& coords) {{
    point.coords = coords;
}}
module GetFrame({", ".join(fields)})
module CapturedFrame(double z, int tag, double headingZ, int marker)
Axiom: MoveTo(1, 2, 3) GetFrame({", ".join(values)})
production:
GetFrame({pattern}):
    const auto& position = p.as<FramePoint>();
    const auto direction = {heading_component};
    const auto trailing = {marker};
    produce CapturedFrame(position.coords[2], position.tag, direction, trailing)
""")
    commands = system.axiom
    query = commands[1]
    system.applyTurtleQueries(commands)
    assert len(query) == (5 if typed_count == 4 else 4)
    with pytest.raises(TypeError, match="model-defined C\\+\\+ object"):
        query.getParameter("position")
    if typed_count == 4:
        assert query.getParameter("marker") == 91
    result = system.derive(commands, 0, 1, previouslyinterpreted=True)
    assert result[-1].args == [3, 10, 1, 91 if typed_count == 4 else 0]


def test_interpretation_rules_read_mixed_fields_on_demand():
    from openalea.plantgl.all import BoundingBox, Vector3

    python, native = lpy.Lsystem(), LsystemCpp()
    python.setCode("Axiom: F(1)\ninterpretation:\n$MoveTo(m) --> $m\nF(x) --> F(x+1)\n")
    native.setCode("""\
struct Point { double z; };
std::array<double,3> lpy_turtle_coordinates(const Point& p) { return {0, 0, p.z}; }
module MoveTo(Point p)
Axiom: MoveTo(Point{5})
interpretation:
$MoveTo(m) --> $m
F(x) --> F(x+1)
""")
    tree = AxialTree([native.axiom[0], python.makeModule("F", 2),
                      python.makeModule("MoveTo", Vector3(0, 0, 11)), native.makeModule("F", 3)])
    for system in (python, native):
        scene = system.sceneInterpretation(tree)
        assert [shape.id for shape in scene] == [1, 3]
        assert [BoundingBox(shape.geometry).upperRightCorner.z for shape in scene] == pytest.approx([8, 15])
        result = system.interpret(tree)
        assert [result[i][0] for i in (1, 3)] == [3, 4]
    assert [tree[i][0] for i in (1, 3)] == [2, 3]


def test_python_interpretation_passes_the_live_turtle_to_hooks_and_rules():
    from openalea.plantgl.all import PglTurtle

    system = lpy.Lsystem()
    system.setCode('''\
visits = []

def StartInterpretation(turtle):
    visits.append(("start", turtle, turtle.getPosition().z))
    nproduce F(1)

def EndInterpretation(turtle):
    visits.append(("end", turtle, turtle.getPosition().z))

module AdaptedProbe(length)
Axiom: AdaptedProbe(2) GetPos(0, 0, 0)
interpretation:
AdaptedProbe(length):
    visits.append(("rule", turtle, turtle.getPosition().z))
    produce F(length)
''')
    context = system.context()
    expected = [("start", 0), ("rule", 1), ("end", 3)]

    tree = AxialTree(system.axiom)
    custom = PglTurtle()
    system.turtle_interpretation(tree, custom)
    assert [(phase, z) for phase, _, z in context["visits"]] == expected
    assert tree[-1].args == pytest.approx([0, 0, 3])
    assert len(custom.getScene()) == 2

    context["visits"].clear()
    tree = AxialTree(system.axiom)
    commands = system.interpret(tree)
    assert [(phase, z) for phase, _, z in context["visits"]] == expected
    assert all(turtle is context.turtle for _, turtle, _ in context["visits"])
    assert [module.args[0] for module in commands if module.name == "F"] == [1, 2]
    assert tree[-1].args == pytest.approx([0, 0, 3])


@pytest.mark.parametrize("with_status", [False, True], ids=["plot-only", "with-status"])
def test_python_step_interpretation_stops_before_the_next_rule(with_status):
    from openalea.plantgl.gui import QApplication

    app = QApplication.instance()
    system = lpy.Lsystem()
    system.setCode('''\
visits = []
stop_after_first = True

def StartInterpretation(turtle):
    visits.append(("start", turtle.getPosition().z))

def EndInterpretation(turtle):
    visits.append(("end", turtle.getPosition().z))

module AdaptedStep(length)
Axiom: AdaptedStep(1) AdaptedStep(2)
interpretation:
AdaptedStep(length):
    visits.append(("rule", length))
    turtle.F(length)
    if stop_after_first:
        context().stop()
    produce
''')
    context = system.context()
    context.animation_timestep = 0
    frames = []
    messages = []

    class Plotter:
        def plot(self, scene):
            frames.append(len(scene))

    plotter = Plotter()
    if with_status:
        plotter.showMessage = messages.append
    lpy.registerPlotter(plotter)
    try:
        with context:
            context.stop()
            system.stepInterpretation(system.axiom)
        assert frames == []
        assert messages == []
        assert context["visits"] == [("start", 0), ("rule", 1), ("end", 1)]
        assert len(context.turtle.getScene()) == 0

        context["stop_after_first"] = False
        context["visits"].clear()
        with context:
            system.stepInterpretation(system.axiom)
        assert context["visits"] == [("start", 0), ("rule", 1), ("rule", 2), ("end", 3)]
        assert frames == [2]
        assert messages == ([""] if with_status else [])
        assert QApplication.instance() is app
    finally:
        lpy.cleanPlotter()


def test_mixed_interpretation_context_and_variadic_captures():
    python, native = lpy.Lsystem(), LsystemCpp()
    python.setCode("Axiom: A\ninterpretation:\nA(*args) > B(x) --> F(sum(args)+x)\n")
    native.setCode("""\
Axiom: A
interpretation:
A(*args) > ?I(cursor) B(x):
    produce F(double(args[0])+double(args[1])+double(cursor.current().args[0]))
""")
    for system, other in ((python, native), (native, python)):
        tree = AxialTree([other.makeModule("A", 3, 5), other.makeModule("B", 7)])
        assert system.interpret(tree)[0].args == [15]
    with pytest.raises(TypeError):
        native.interpret(AxialTree([python.makeModule("A", object(), 5), python.makeModule("B", 7)]))


def test_cpp_subsystem_rules_survive_source_and_self_import():
    target = LsystemCpp()
    target.setCode("Axiom: AB(2)\nproduction:\nA --> F\n")
    source = LsystemCpp()
    source.setCode("""\
Axiom: A
production:
A --> X
group 2:
A --> K
endgroup
B(x):
    produce C(x + 1)
decomposition:
C(x) --> D(x)
interpretation:
D(x) --> F(x)
""")
    target.addSubLsystem(source)
    source.clear()
    target.addSubLsystem(target)

    assert target.nbProductionRules(0) == 6
    assert target.nbDecompositionRules(0) == target.nbInterpretationRules(0) == 2
    derived = target.derive(1)
    assert [(m.name, m.args) for m in derived] == [("F", []), ("D", [3])]
    assert [(m.name, m.args) for m in target.interpret(derived)] == [("F", []), ("F", [3])]
    target.context().useGroup(2)
    assert target.nbProductionRules(2) == 2
    assert [m.name for m in target.derive(1)] == ["K", "D"]


def test_python_can_import_native_production_groups_and_keep_local_priority():
    host = lpy.Lsystem()
    host.setCode("""\
module ImportedInput(x), LocalImportResult(x), NativeImportResult(x)
Axiom: ImportedInput(2)
production:
ImportedInput(x) --> LocalImportResult(x)
""")
    source = LsystemCpp()
    source.setCode("""\
module ImportedInput(int x), NativeImportResult(int x)
Axiom: ImportedInput(3)
production:
ImportedInput(x) --> NativeImportResult(x + 10)
group 2:
ImportedInput(x) --> NativeImportResult(x + 20)
endgroup
""")
    host.addRulesFrom(source)
    source.clear()
    del source

    assert host.nbProductionRules(0) == 2
    assert host.nbProductionRules(2) == 1
    assert isinstance(host.productionRule(0), lpy.LsysRule)
    assert isinstance(host.productionRule(1), LsysRuleCpp)
    assert isinstance(host.productionRule(0, 2), LsysRuleCpp)
    assert [(module.name, module.args) for module in host.derive(1)] == [("LocalImportResult", [2])]

    host.context().useGroup(2)
    assert [(module.name, module.args) for module in host.derive(1)] == [("NativeImportResult", [22])]


@pytest.mark.parametrize("section", ["decomposition", "interpretation"])
def test_python_rejects_mixed_native_recursive_rule_import_atomically(section):
    host = lpy.Lsystem()
    host.setCode("Axiom: A\nproduction:\nA --> B\n")
    source = LsystemCpp()
    source.setCode(f"""\
Axiom: A
production:
A --> C
group 2:
A --> D
{section}:
D --> E
endgroup
""")
    with pytest.raises((ValueError, RuntimeError), match=section):
        host.addRulesFrom(source)

    assert host.nbGroups() == 1
    assert host.nbTotalRules() == 1
    assert str(host.derive(1)) == "B"


def test_native_system_rejects_python_rule_import_without_changing_the_model():
    host = LsystemCpp()
    host.setCode("Axiom: A\nproduction:\nA --> B\n")
    source = lpy.Lsystem()
    source.setCode("""\
Axiom: A
production:
A --> C
group 2:
A --> D
endgroup
""")
    with pytest.raises((ValueError, RuntimeError), match="production"):
        host.addRulesFrom(source)

    assert host.nbGroups() == 1
    assert host.nbTotalRules() == 1
    assert str(host.derive(1)) == "B"


def test_native_rule_can_be_copied_back_from_a_python_host():
    original = LsystemCpp()
    original.setCode("Axiom: A(1)\nproduction:\nA(x):\n    produce B(x + 2)\n")
    carrier = lpy.Lsystem()
    carrier.addProductionRule(original.productionRule())

    destination = LsystemCpp()
    destination.setCode("Axiom: A(4)\n")
    destination.addRulesFrom(carrier)
    carrier.clear()
    original.clear()

    assert isinstance(destination.productionRule(), LsysRuleCpp)
    assert [(module.name, module.args) for module in destination.derive(1)] == [("B", [6])]


def test_mixed_production_rules_share_matching_and_priority():
    host = lpy.Lsystem()
    host.setCode("""module MixedA(x), MixedB(x), MixedC(x)
Axiom: MixedA(2)
production:
MixedA(x):
    produce MixedB(x + 1)
MixedC(x):
    produce MixedA(x * 2)
""")
    native = LsystemCpp()
    native.setCode("""module MixedB(double x), MixedC(double x)
Axiom: MixedB(0)
production:
MixedB(x):
    nproduce MixedC(x + 4)
""")
    host.addProductionRule(native.productionRule())
    del native
    host.addProductionRule("MixedB(x):\n    produce MixedA(0)", 0)
    assert isinstance(host.productionRule(2), LsysRuleCpp)
    for count, name, value in [(1, "MixedB", 3), (2, "MixedC", 7), (3, "MixedA", 14)]:
        result = host.derive(count)
        assert [(module.name, module.args) for module in result] == [(name, [value])]


@pytest.mark.parametrize(
    ("system_type", "hooks"),
    [
        (lpy.Lsystem, """\
def Start(tree):
    tree[0][0] += 100
def StartEach():
    useGroup(1 if getIterationNb() == 2 else 0)
def End(tree):
    tree[0][0] += 1000
"""),
        (LsystemCpp, """\
void Start(DerivationEvent& event) {
    auto module = event.tree[0];
    module.args[0] = static_cast<double>(module.args[0]) + 100;
    event.tree.replace(0, module);
}
void StartEach(DerivationEvent& event) {
    event.useGroup(event.iteration == 2 ? 1 : 0);
}
void End(DerivationEvent& event) {
    auto module = event.tree[0];
    module.args[0] = static_cast<double>(module.args[0]) + 1000;
    event.tree.replace(0, module);
}
"""),
    ],
)
def test_derivations_resume_at_the_requested_iteration(system_type, hooks):
    system = system_type()
    system.setCode(hooks + """\
module StepCount(value)
Axiom: StepCount(0)
derivation length: 4
production:
StepCount(x) --> StepCount(x + 1)
group 1:
StepCount(x) --> StepCount(x + 10)
endgroup
""")
    first = system.derive(1)
    second = system.derive(workstring=first, starting_iter=1, nb_iter=1)
    final = system.derive(second, 2, 2)

    assert first[0][0] == 101
    assert second[0][0] == 111
    assert final[0][0] == system.derive()[0][0] == 1113
    assert [tree[0][0] for tree in system] == [0, 101, 111, 112, 1113]
    assert [tree[0][0] for tree in system.derivations()] == [0, 101, 111, 112, 1113]
    assert [tree[0][0] for tree in system.derivations(2)] == [0, 101, 111]
    assert [tree[0][0] for tree in system.derivations(1, 4)] == [101, 111, 112, 1113]
    assert [tree[0][0] for tree in system.derivations(1, 4, 2)] == [101, 112]
    assert [tree[0][0] for tree in system.derivations(2, 4, 2)] == [111, 1113]


@pytest.mark.parametrize(
    ("system_type", "hooks"),
    [
        (lpy.Lsystem, """\
def StartEach():
    Stop()
    raise RuntimeError("step failed")
"""),
        (LsystemCpp, """\
void StartEach(DerivationEvent& event) {
    event.stop();
    throw 1;
}
"""),
    ],
)
def test_standalone_derivation_clears_stop_request_on_exception(system_type, hooks):
    system = system_type()
    system.setCode(hooks + "Axiom: A\nproduction:\nA --> AA\n")
    with pytest.raises(RuntimeError):
        system.derive(1)
    assert not system.context().isEarlyReturnEnabled()
    assert not system.context().isCurrent()


@pytest.mark.parametrize(
    ("system_type", "hooks"),
    [
        (lpy.Lsystem, """\
def EndEach():
    if getIterationNb() % 8 == 2:
        frameDisplay(False)
    if getIterationNb() % 8 == 3:
        Stop()
"""),
        (LsystemCpp, """\
void EndEach(DerivationEvent& event) {
    if (event.iteration % 8 == 2) event.frameDisplay(false);
    if (event.iteration % 8 == 3) event.stop();
}
"""),
    ],
)
def test_animation_and_recording_preserve_stop_and_hidden_frames(system_type, hooks):
    system = system_type()
    # Each step adds one drawing command without rewriting the existing ones.
    system.setCode(hooks + """\
Axiom: X F
derivation length: 12
production:
X --> X F
""")
    displayed = []
    saved = []

    class Plotter:
        def plot(self, scene):
            displayed.append(len(scene))

        def save(self, filename, image_format):
            saved.append((filename, image_format, displayed[-1]))

    lpy.registerPlotter(Plotter())
    try:
        assert str(system.animate(0, 4)) == "XFFFF"
        assert displayed == [1, 2, 4]
        assert not system.context().isEarlyReturnEnabled()

        displayed.clear()
        system.record("frame-", system.axiom, begin=8, nbiteration=4)
        assert displayed == [1, 2, 4]
        assert saved == [
            ("frame-08.png", "png", 1),
            ("frame-09.png", "png", 2),
            ("frame-10.png", "png", 2),
            ("frame-11.png", "png", 4),
        ]
        assert not system.context().isEarlyReturnEnabled()
    finally:
        lpy.cleanPlotter()


@pytest.mark.parametrize("system_type", [lpy.Lsystem, LsystemCpp])
def test_context_selection_runs_before_the_next_step(system_type):
    system = system_type()
    if system_type is lpy.Lsystem:
        hook = '''def StartEach():
    if context().getIterationNb() == 1:
        requestSelection("Select a module")
'''
    else:
        hook = '''void StartEach(DerivationEvent& event) {
    if (event.iteration == 1) event.requestSelection("Select a module");
}
'''
    system.setCode(hook + '''module Selected
Axiom: A F
production:
A --> A
X --> Selected
''')
    events = []

    class Plotter:
        def plot(self, scene):
            events.append(("plot", len(scene)))

        def waitSelection(self, message):
            events.append(("wait", message))
            return 1

        def selection(self):
            events.append(("selection",))
            return [1, 0, 100]

    lpy.registerPlotter(Plotter())
    try:
        assert [module.name for module in system.derive(2)] == ["A", "Selected", "F"]
        assert events == [("plot", 1), ("wait", "Select a module")]
        assert not system.context().isSelectionRequested()
        system.context().setSelectionAlwaysRequired(True)
        events.clear()
        assert [module.name for module in system.derive(1)] == ["Selected", "A", "Selected", "F"]
        assert events == [("selection",)]
    finally:
        lpy.cleanPlotter()


@pytest.mark.parametrize("system_type", [lpy.Lsystem, LsystemCpp])
@pytest.mark.parametrize("parallel_requested", [False, True])
def test_derivation_evaluates_turtle_queries_before_production(system_type, parallel_requested):
    system = system_type()
    system.setCode("""\
module QueryCarrier(x), QueryPosition(z)
Axiom: QueryCarrier(2) GetPos(0, 0, 0)
derivation length: 2
production:
QueryCarrier(x) --> QueryCarrier(x+1)
GetPos(x,y,z) --> QueryPosition(z) GetPos(x,y,z)
interpretation:
QueryCarrier(x) --> F(x)
""")
    if system_type is LsystemCpp:
        for index in range(system.nbProductionRules()):
            system.setProductionRuleParallelizable(index)
        system.productionThreadCount = 4 if parallel_requested else 1
    else:
        assert system.context().options.setSelection("Multicore parallel rewriting", int(parallel_requested))

    def positions(tree):
        return [module[0] for module in tree if module.name == "QueryPosition"]

    assert positions(system.derive()) == pytest.approx([2, 3])
    first = system.derive(1)
    assert positions(system.derive(first, 1, 1)) == pytest.approx([2, 3])
    assert positions(system.derive(first, 1, 1, previouslyinterpreted=True)) == pytest.approx([2, 2])
    assert system.axiom[-1].args == [0, 0, 0]


@pytest.mark.parametrize(("system_type", "hooks"), [
    (lpy.Lsystem, """\
from openalea.plantgl.all import Scene
def EndEach():
    if getIterationNb() == 1:
        {action}
"""),
    (LsystemCpp, """\
void EndEach(DerivationEvent& event) {{
    if (event.iteration == 1) {{
        {action}
    }}
}}
"""),
])
@pytest.mark.parametrize("refresh", ["visible", "hidden", "cached"])
def test_animation_carries_query_values_from_the_last_interpretation(system_type, hooks, refresh):
    actions = (
        {"visible": "pass", "hidden": "frameDisplay(False)", "cached": "return Scene()"}
        if system_type is lpy.Lsystem else
        {"visible": "", "hidden": "event.frameDisplay(false);", "cached": "event.replaceScene(event.makeScene());"}
    )
    system = system_type()
    system.setCode(hooks.format(action=actions[refresh]) + """\
module QueryPosition(z)
Axiom: X F(2) GetPos(0, 0, 0)
derivation length: 2
production:
X --> X F(1)
GetPos(x,y,z) --> QueryPosition(z) GetPos(x,y,z)
""")

    class Plotter:
        def plot(self, scene):
            pass

    lpy.registerPlotter(Plotter())
    try:
        tree = system.animate(0)
        positions = [module[0] for module in tree if module.name == "QueryPosition"]
        assert positions == pytest.approx([2, 3 if refresh == "visible" else 2])
        assert system.axiom[-1].args == [0, 0, 0]
    finally:
        lpy.cleanPlotter()


@pytest.mark.parametrize(
    ("system_type", "hooks"),
    [
        (lpy.Lsystem, """\
def Start(tree):
    tree += 'B'
def StartEach(tree):
    tree += 'C'
def End(tree):
    tree += 'D'
"""),
        (LsystemCpp, """\
void Start(DerivationEvent& event) { event.tree.append("B"); }
void StartEach(DerivationEvent& event) { event.tree.append("C"); }
void End(DerivationEvent& event) { event.tree.append("D"); }
"""),
    ],
)
def test_axiom_only_models_share_the_derivation_lifecycle(system_type, hooks):
    system = system_type()
    system.setCode(hooks + "Axiom: A\nderivation length: 2\n")
    assert str(system.derive()) == "ABCCD"
    system.context().returnIfNoMatching = True
    assert str(system.derive()) == "ABD"


@pytest.mark.parametrize(
    ("system_type", "hooks"),
    [
        (lpy.Lsystem, """\
def EndEach():
    Stop()
def End(tree):
    tree += 'D'
"""),
        (LsystemCpp, """\
void EndEach(DerivationEvent& event) { event.stop(); }
void End(DerivationEvent& event) { event.tree.append("D"); }
"""),
    ],
)
def test_stop_counts_the_current_step_and_end_only_runs_at_the_configured_length(system_type, hooks):
    system = system_type()
    system.setCode(hooks + "Axiom: A\nderivation length: 2\nproduction:\nA --> AB\n")
    first = system.derive()
    assert str(first) == "AB"
    assert str(system.derive(first, 1, 1)) == "ABBD"


def test_native_model_lifecycle_hooks_use_the_active_context():
    system = LsystemCpp()
    system.setCode("""\
int phase = 0;
void Start() {
    if (phase != 0 && phase != 7) throw 1;
    phase = 1;
}
void StartEach(DerivationEvent& event) {
    if (phase != 1 || event.iteration != 1 || event.size != 1) throw 1;
    event.useGroup(1);
    phase = 2;
}
void EndEach(DerivationEvent& event) {
    if (phase != 2 || event.size != 2) throw 1;
    phase = 3;
}
void End() {
    if (phase != 3) throw 1;
    phase = 4;
}
void StartInterpretation() {
    if (phase != 4) throw 1;
    phase = 5;
}
void EndInterpretation() {
    if (phase != 5) throw 1;
    phase = 6;
}
void PostDraw() {
    if (phase != 6) throw 1;
    phase = 7;
}
Axiom: A
derivation length: 1
production:
A --> f
group 1:
A --> FF
endgroup
endlsystem
""")
    derived = system.derive()
    assert str(derived) == "FF"
    sizes = []

    class Plotter:
        def plot(self, scene):
            sizes.append(len(scene))

    lpy.registerPlotter(Plotter())
    try:
        system.plot(derived)
        assert sizes == [2]
        with pytest.raises(RuntimeError, match="StartInterpretation"):
            system.plot(derived)
        assert sizes == [2]
        assert str(system.derive()) == "FF"
        system.setCode("Axiom: F\nproduction:\nF --> F\n")
        system.plot(system.derive())
        assert sizes == [2, 1]
    finally:
        lpy.cleanPlotter()


def test_native_callbacks_edit_the_tree_and_read_end_scenes():
    system = LsystemCpp()
    system.setCode("""\
void Start(DerivationEvent& event) {
    auto module = event.tree[0];
    if (module.name != "LifecycleA" || module.args[0].as<std::int64_t>() != 2) throw 1;
    module.args[0] = 3;
    event.tree.replace(0, module);
}
void StartEach(DerivationEvent& event) {
    if (event.iteration == 1) event.tree.insert(0, event.tree[0]);
    if (event.iteration == 1) event.tree.erase(1);
}
void EndEach(DerivationEvent& event, const HookScene& scene) {
    if (event.iteration == 1) {
        if (scene) throw 1;
        return;
    }
    if (!scene || scene.size() != 2 || scene.shapeId(0) != 0 || scene.shapeId(1) != 1) throw 1;
    event.tree.erase(event.tree.size() - 1);
    event.tree.append("F", {7});
}
void End(DerivationEvent& event) {
    event.tree.append("F", {8});
    const auto scene = event.scene();
    if (!scene || scene.size() != 3 || scene.nativeHandle() != event.scene().nativeHandle()) throw 1;
}
module LifecycleA(std::int64_t x)
Axiom: LifecycleA(2)
derivation length: 2
production:
LifecycleA(x):
    produce F(x) LifecycleA(x + 1)
endlsystem
""")
    derived = system.derive()
    assert [module.args for module in derived] == [[3], [4], [7], [8]]
    assert system.axiom[0].args == [2]
    assert len(system.sceneInterpretation(derived)) == 4


@pytest.mark.parametrize(
    ("system_type", "hooks"),
    [
        (lpy.Lsystem, """\
from openalea.plantgl.all import Scene
def EndEach():
    return Scene()
def End():
    pass
"""),
        (LsystemCpp, """\
void EndEach(DerivationEvent& event) {
    event.replaceScene(event.makeScene());
}
void End() {}
"""),
    ],
)
def test_last_computed_scene_preserves_hook_and_plot_behavior(system_type, hooks):
    system = system_type()
    system.setCode(hooks + "Axiom: F\nderivation length: 2\nproduction:\nF --> F\n")
    assert system.getLastComputedScene() is None

    displayed = []

    class Plotter:
        def plot(self, scene):
            displayed.append(len(scene))

    lpy.registerPlotter(Plotter())
    try:
        first = system.derive(1)
        cached = system.getLastComputedScene()
        assert cached is not None and len(cached) == 0
        system.plot(first, True)
        system.plot(first, False)
        assert displayed == [0, 1]
        assert len(system.getLastComputedScene()) == 0

        final = system.derive(first, 1, 1)
        cached = system.getLastComputedScene()
        assert cached is not None and len(cached) == 0
        system.plot(final, True)
        assert displayed[-1] == 0

        system.setCode("Axiom: F\n")
        assert system.getLastComputedScene() is None
    finally:
        lpy.cleanPlotter()


@pytest.mark.parametrize("returned", ["tree", "(tree, None)"])
def test_python_end_returning_tree_invalidates_endeach_scene(returned):
    system = lpy.Lsystem()
    system.setCode(f"""\
from openalea.plantgl.all import Scene
def EndEach():
    return Scene()
def End(tree):
    tree += 'F'
    return {returned}
Axiom: F
production:
F --> F
""")
    final = system.derive()
    assert str(final) == "FF"
    assert system.getLastComputedScene() is None


def test_native_end_can_explicitly_invalidate_an_existing_scene():
    system = LsystemCpp()
    system.setCode("""\
void EndEach(DerivationEvent& event) {
    event.replaceScene(event.makeScene());
}
void End(DerivationEvent& event) {
    event.scene();
    event.tree.append("F");
    event.clearScene();
}
Axiom: F
production:
F --> F
""")
    final = system.derive()
    assert str(final) == "FF"
    assert system.getLastComputedScene() is None


def test_native_end_hooks_can_edit_or_replace_the_displayed_scene():
    system = LsystemCpp()
    sizes = []

    class Plotter:
        def plot(self, scene):
            sizes.append(len(scene))

    lpy.registerPlotter(Plotter())
    try:
        system.setCode("""\
void EndEach(DerivationEvent&, const HookScene& scene) {
    scene.erase(0);
}
Axiom: FFF
production:
F --> F
""")
        tree = system.derive()
        system.plot(tree, checkLastComputedScene=True)
        system.plot(tree, checkLastComputedScene=False)
        assert sizes == [2, 3]

        system.setCode("""\
void EndEach(DerivationEvent&, const HookScene& scene) {
    scene.clear();
}
HookScene End(DerivationEvent& event, const HookScene& scene) {
    auto output = event.makeScene();
    output.append(scene, 0);
    event.tree.append("F");
    auto rendered = event.renderScene();
    output.append(rendered, 3);
    return output;
}
Axiom: FFF
production:
F --> F
""")
        tree = system.derive()
        assert len(tree) == 4
        system.plot(tree, True)
        system.plot(tree)
        assert sizes == [2, 3, 2, 4]

        system.setCode("""\
void End(DerivationEvent& event) {
    event.replaceScene(event.makeScene());
}
Axiom: FF
production:
F --> F
""")
        system.plot(system.derive(), True)
        assert sizes == [2, 3, 2, 4, 0]

        system.setCode("Axiom: F\nproduction:\nF --> F\n")
        system.plot(system.axiom, True)
        assert sizes == [2, 3, 2, 4, 0, 1]
    finally:
        lpy.cleanPlotter()


@pytest.mark.parametrize(("system_type", "hooks"), [
    (lpy.Lsystem, """\
def StartInterpretation(turtle, tree):
    assert tree[-1][2] == 0

def EndInterpretation(turtle, tree):
    assert tree[-1][2] == 2
"""),
    (LsystemCpp, """\
void StartInterpretation(DerivationEvent& event) {
    if (double(event.tree[1].args[2]) != 0) throw 1;
}

void EndInterpretation(DerivationEvent& event) {
    if (double(event.tree[1].args[2]) != 2) throw 2;
}

void PostDraw(DerivationEvent& event) {
    if (double(event.tree[1].args[2]) != 0) throw 3;
}
"""),
])
def test_integrated_interpretation_separates_render_and_query_updates(system_type, hooks):
    system = system_type()
    system.setCode(hooks + "Axiom: F\n")
    tree = AxialTree([system.makeModule("F", 2), system.makeModule("GetPos", 0, 0, 0)])
    query = tree[1]

    assert len(system.sceneInterpretation(tree)) == 1
    assert query.args == [0, 0, 0]

    displayed = []

    class Plotter:
        def plot(self, scene):
            displayed.append(len(scene))

    lpy.registerPlotter(Plotter())
    try:
        system.plot(tree)
        assert displayed == [1]
        assert query.args == [0, 0, 0]
    finally:
        lpy.cleanPlotter()

    commands = system.interpret(tree)
    assert query.args == pytest.approx([0, 0, 2])
    assert commands[1].args == pytest.approx([0, 0, 2])


@pytest.mark.parametrize("system_type", [lpy.Lsystem, LsystemCpp])
@pytest.mark.parametrize("method", ["addRulesFrom", "addSubLsystem"])
def test_subsystem_composition_copies_rules_only(system_type, method):
    source, target = system_type(), system_type()
    source.setCode("Axiom: B\nderivation length: 4\nproduction:\nA --> F\n")
    target.setCode("Axiom: A\nderivation length: 2\n")
    getattr(target, method)(source)
    assert str(target.axiom) == "A"
    assert target.derivationLength == 2
    assert str(target.derive()) == "F"


def test_python_subsystem_context_import_is_explicit():
    source, target = lpy.Lsystem(), lpy.Lsystem()
    source.setCode("subsystem_value = 3\nAxiom: B\nproduction:\nA --> F(subsystem_value)\n")
    target.setCode("Axiom: A\n")
    target.addRulesFrom(source)
    assert str(target.derive()) == "F(3)"
    assert target.context().get("subsystem_value", None) is None
    target.importSubLsystem(source)
    assert target.context().get("subsystem_value", None) == 3
    target.derivationLength = 8
    assert target.context()["__lsystem__"].derivationLength == 8


@pytest.mark.parametrize(("system_type", "end_each", "end"), [
    (lpy.Lsystem, """\
from openalea.plantgl.all import Scene
def EndEach():
    return Scene()
""", """\
def End(tree, scene):
    assert scene is not None and len(scene) == 1
"""),
    (LsystemCpp, """\
void EndEach(DerivationEvent& event) {
    event.replaceScene(event.makeScene());
}
""", """\
void End(DerivationEvent&, const HookScene& scene) {
    if (!scene || scene.size() != 1) throw 1;
}
"""),
])
@pytest.mark.parametrize("publish_endeach", [False, True])
def test_end_entry_snapshot_is_published_only_without_an_endeach_scene(system_type, end_each, end, publish_endeach):
    system = system_type()
    hooks = (end_each if publish_endeach else "") + end
    system.setCode(hooks + "Axiom: F\nproduction:\nF --> F\n")
    system.derive()
    scene = system.getLastComputedScene()
    assert scene is not None and len(scene) == (0 if publish_endeach else 1)


def test_python_host_boundaries_inside_and_after_rules():
    system = lpy.Lsystem()
    source = '''\
text = """
production:
Axiom: Bad
"""
values = (
    [1, 2]  # )}
)
Axiom: A(
    values[1])
production:
A(x):
    produce B(x + helper())
def helper():
    return 3
'''
    with pytest.warns(Warning, match="function is declared inside production section"):
        system.setCode(source)
    assert [(m.name, m.args) for m in system.derive(1)] == [("B", [5])]


def test_cpp_host_boundaries_in_helpers_and_rules():
    system = LsystemCpp()
    system.setCode(r'''
int helper(int x) {
    if (x) { return x + 3; } // } production:
    return 0;
}
constexpr auto text = R"tag(
production:
Axiom: Bad
)tag";
Axiom: A(2)
production:
A(x):
    const char* s = "produce Bad\\\"("; /* produce C; */
    produce B(helper(x));
''')
    assert [(m.name, m.args) for m in system.derive(1)] == [("B", [5])]


@pytest.mark.parametrize("quote", ['"', '"""'])
def test_unterminated_python_module_attribute_reports_declaration_line(quote):
    system = lpy.Lsystem()
    with pytest.raises(SyntaxError, match=":2:Unterminated module attribute string"):
        system.setCode(f"\nmodule AttrMod: scale = {quote}bad\nAxiom: AttrMod\n")


@pytest.mark.parametrize("release_source", ["clear", "reload", "destroy"])
def test_copied_python_rules_keep_successor_templates(release_source):
    source, target = lpy.Lsystem(), lpy.Lsystem()
    source.setCode("""\
Axiom: B(2)
production:
B(x):
    nproduce C(x)
    produce D(x + 1)
""")
    target.setCode("Axiom: B(4)\n")
    target.addRulesFrom(source)
    if release_source == "clear":
        source.clear()
    elif release_source == "reload":
        source.setCode("Axiom: B(9)\nproduction:\nB(x) --> E(x)\n")
        assert str(source.derive(1)) == "E(9)"
    del source
    assert str(target.derive(1)) == "C(4)D(5)"


def test_copied_python_rule_keeps_its_globals_after_source_destruction():
    target = lpy.Lsystem()
    target.setCode("Axiom: A(4)\n")
    source = lpy.Lsystem()
    source.setCode("""\
delta = 3
def emit(x):
    assert "__lsystem__" not in globals()
    nproduce B(x + delta)
Axiom: A(1)
production:
A(x):
    emit(x)
""")
    target.addRulesFrom(source)
    del source
    assert str(target.derive(1)) == "B(7)"


@pytest.mark.parametrize(("code", "error", "message"), [
    ("module Broken(x): value = 'unterminated\nAxiom: Broken\n",
     SyntaxError, "<string>:1:Unterminated module attribute string"),
    ("raise RuntimeError('host code failed')\n", RuntimeError, "host code failed"),
])
def test_python_temporary_lsystem_preserves_exception(code, error, message):
    with pytest.raises(error, match=message):
        lpy.Lsystem().setCode(code)


def test_python_axial_tree_owns_objects_across_copy_slice_and_replacement():
    import weakref

    class Value:
        pass

    system = lpy.Lsystem()
    value = Value()
    reference = weakref.ref(value)
    module = system.makeModule("OwnedValue", value)
    tree = AxialTree(["A[", AxialTree([module, "[B]"]), "]"])
    sliced = tree[2:3]
    assert sliced[0][0] is value
    replaced = AxialTree("C").replace("C", sliced)
    held = replaced[0]
    sliced[0][0] = Value()
    assert tree[2][0] is held[0] is value

    native = LsystemCpp()
    native.setCode("Axiom: OwnedValue(1)\nproduction:\nOwnedValue(x) --> B(x)\n")
    with pytest.raises(TypeError):
        native.derive(replaced, 1)
    assert held[0] is value and str(native.derive(1)) == "B(1)"
    del value, module, tree, sliced, replaced, system
    assert reference() is held[0]
    del held
    assert reference() is None


@pytest.mark.parametrize("release", ["destroy", "clear", "reload", "rebind"])
def test_python_helper_keeps_its_production_template(release):
    source = lpy.Lsystem()
    source.setCode("def emit(x):\n    nproduce F(x)\nAxiom: A(1)\n")
    emit = source.context()["emit"]
    if release == "clear":
        source.clear()
    elif release == "reload":
        source.setCode("Axiom: A(2)\n")
    elif release == "rebind":
        source.setCode("Axiom: A(2)\nproduction:\nA(x) --> H(x)\n", {"emit": emit})
    del source
    # A new compilation can reuse a released production ID.
    other = lpy.Lsystem()
    other.setCode("Axiom: A(1)\nproduction:\nA(x) --> G(x)\n")
    target = lpy.Lsystem()
    target.setCode("Axiom: A(4)\nproduction:\nA(x):\n    emit(x)\n", {"emit": emit})
    assert str(target.derive(1)) == "F(4)"
