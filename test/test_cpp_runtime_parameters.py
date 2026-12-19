"""Runtime parameter values belong to each loaded C++ L-system."""

import os
import shlex

import pytest

from openalea import lpy


SOURCE = r"""
LPY_PARAMETER(bool, enabled, true);
LPY_PARAMETER(std::int8_t, increment, 2);
LPY_PARAMETER(std::uint64_t, limit, 18446744073709551615ULL);
LPY_PARAMETER(float, ratio, 1.25f);
LPY_PARAMETER(double, scale, 2.5);
LPY_PARAMETER(std::string, label, std::string("é\0seed", 7));

module RuntimeInput(value), RuntimeOutput, RuntimeStatic, RuntimeFrozen
Axiom: RuntimeInput(increment) RuntimeStatic
derivation length: increment
production:
RuntimeInput(value):
    produce RuntimeOutput(value.as<std::int64_t>() + increment, enabled, limit, ratio, scale, label)
RuntimeStatic -static-> RuntimeFrozen(increment, label)
"""

DEFAULTS = {
    "enabled": True,
    "increment": 2,
    "limit": 2**64 - 1,
    "ratio": 1.25,
    "scale": 2.5,
    "label": "é\0seed",
}


@pytest.fixture(scope="module")
def compiled():
    job = lpy.CppCompilation(SOURCE, "runtime_parameters.lcpp")
    job.compile()
    return job


def test_prepared_loads_apply_overrides_before_building_and_remain_independent():
    # pytest changes PYTEST_CURRENT_TEST between fixture setup and the call.
    # Compile in the call phase so the cache comparison sees the same environment.
    compiled = lpy.CppCompilation(SOURCE, "runtime_parameters.lcpp")
    compiled.compile()
    older = compiled.load({"increment": 3, "label": "first"})
    newer = compiled.load({"increment": 4, "label": "second"})
    default = compiled.load(None)
    assert default.runtimeParameterValues() == DEFAULTS
    assert default.runtimeParameters() == {
        name: {"type": kind, "default": DEFAULTS[name], "value": DEFAULTS[name]}
        for name, kind in [
            ("enabled", "boolean"), ("increment", "signed"), ("limit", "unsigned"),
            ("ratio", "real"), ("scale", "real"), ("label", "text"),
        ]
    }
    assert older.runtimeParameters()["increment"] == {"type": "signed", "default": 2, "value": 3}
    assert [system.axiom[0].args for system in (older, newer, default)] == [[3], [4], [2]]
    assert [system.derivationLength for system in (older, newer, default)] == [3, 4, 2]

    older.setRuntimeParameters({"increment": 7, "enabled": False, "limit": 0, "ratio": 0.5,
                                "scale": 4.0, "label": "été\0grown"})
    newer.setRuntimeParameter("increment", 6)

    assert older.axiom[0].args == [3]
    assert older.derivationLength == 3
    dynamic, frozen = older.derive(1)
    assert dynamic.args == [10, False, 0, 0.5, 4.0, "été\0grown"]
    assert [type(arg) for arg in dynamic.args] == [int, bool, int, float, float, str]
    assert frozen.args == [3, "first"]
    assert newer.derive(1)[0].args == [10, True, 2**64 - 1, 1.25, 2.5, "second"]
    assert default.derive(1)[0].args == [4, True, 2**64 - 1, 1.25, 2.5, "é\0seed"]
    if compiled.canTrackDependencies():
        assert compiled.isCurrent()


@pytest.mark.skipif(os.name == "nt", reason="Uses a POSIX compiler wrapper")
def test_parameter_updates_do_not_invoke_the_compiler(tmp_path, monkeypatch):
    compiler = tmp_path / "compiler"
    marker = tmp_path / "invoked"
    command = shlex.quote(os.environ.get("CXX") or "c++")
    compiler.write_text(
        f'#!/bin/sh\ntouch {shlex.quote(str(marker))}\nexec {command} "$@"\n'
    )
    compiler.chmod(0o700)
    monkeypatch.setenv("CXX", str(compiler))
    job = lpy.CppCompilation(SOURCE, "runtime_parameters.lcpp")
    job.compile()
    marker.unlink()

    system = job.load({"increment": 3})
    system.setRuntimeParameter("increment", 5)
    assert system.derive(1)[0].args[0] == 8
    assert not marker.exists()
    if job.canTrackDependencies():
        assert job.isCurrent()


@pytest.mark.parametrize(("name", "invalid"), [
    ("enabled", 1), ("increment", True), ("increment", 128), ("increment", -129),
    ("limit", -1), ("limit", 2**64), ("ratio", 1), ("ratio", 1e100),
    ("scale", float("inf")), ("scale", float("nan")), ("label", b"bytes"),
    ("label", "\ud800"), ("unknown", 1),
])
def test_invalid_updates_are_atomic(compiled, name, invalid):
    system = compiled.load()
    # enabled sorts before every other candidate except itself, so a failed
    # native conversion must also discard a previously prepared update.
    valid = {"enabled": False} if name != "enabled" else {"increment": 7}
    with pytest.raises((TypeError, ValueError, OverflowError, KeyError, RuntimeError)):
        system.setRuntimeParameters({**valid, name: invalid})
    assert system.runtimeParameterValues() == DEFAULTS


def test_prepared_load_can_retry_after_invalid_or_failing_overrides(compiled):
    for overrides in ({"increment": 128}, {"increment": -1}):
        with pytest.raises((ValueError, OverflowError, RuntimeError)):
            compiled.load(overrides)
    loaded = compiled.load({"increment": 5})
    assert loaded.derive(1)[0].args[0] == 10


def test_direct_reload_replaces_parameters_only_after_success(compiled):
    system = compiled.load()
    system.setRuntimeParameter("label", "live")
    broken = SOURCE.replace("derivation length: increment", "derivation length: -1")
    with pytest.raises((ValueError, RuntimeError), match="[Dd]erivation [Ll]ength"):
        system.setCode(broken)
    assert system.runtimeParameter("label") == "live"
    assert system.derive(1)[0].args[-1] == "live"

    system.setCode(SOURCE)
    assert system.runtimeParameterValues() == DEFAULTS
    assert system.derive(1)[0].args[-1] == DEFAULTS["label"]

    system.setCode("Axiom: F(1)\n")
    assert system.runtimeParameters() == {}
    assert system.runtimeParameterValues() == {}


def test_exported_rules_pin_parameter_values_until_released(compiled):
    system = compiled.load({"increment": 3})
    rule = system.productionRule()
    with pytest.raises(RuntimeError):
        system.setRuntimeParameter("increment", 4)

    other = lpy.LsystemCpp()
    other.axiom = system.axiom
    other.addProductionRule(rule)
    del rule
    with pytest.raises(RuntimeError):
        system.setRuntimeParameter("increment", 4)
    assert other.derive(1)[0].args[0] == 6

    other.clear()
    system.setRuntimeParameter("increment", 4)
    assert system.derive(1)[0].args[0] == 7

    # Import the rule again, then replace/destroy its original model.
    other.axiom = system.axiom
    other.addProductionRule(system.productionRule())
    system.clear()
    del system
    assert other.derive(1)[0].args[0] == 7


def test_hot_parameters_update_dynamic_interpretation():
    system = lpy.LsystemCpp()
    system.setCode(
        "LPY_PARAMETER(double, length, 2.0);\n"
        "module HotGeometry\nAxiom: HotGeometry\n"
        "interpretation:\nHotGeometry --> F(length)\n"
    )
    tree = system.axiom
    assert system.interpret(tree)[0].args == [2.0]
    system.setRuntimeParameter("length", 5.0)
    assert system.interpret(tree)[0].args == [5.0]


def test_defaults_copy_temporary_expressions_before_their_lifetime_ends():
    system = lpy.LsystemCpp()
    system.setCode(
        'LPY_PARAMETER(int, n, std::min(5, 6));\n'
        'LPY_PARAMETER(std::string, label, std::string("temporary text").c_str());\n'
        'Axiom: F(n)\n'
    )
    assert system.runtimeParameterValues() == {"n": 5, "label": "temporary text"}


@pytest.mark.parametrize("declarations", [
    "LPY_PARAMETER(std::string, label, nullptr);",
    "LPY_PARAMETER(std::int8_t, n, 128);",
    "LPY_PARAMETER(bool, flag, 1);",
    "LPY_PARAMETER(double, value, std::numeric_limits<double>::infinity());",
    "namespace x { LPY_PARAMETER(int, repeated, 1); }\n"
    "namespace y { LPY_PARAMETER(int, repeated, 2); }",
])
def test_invalid_defaults_and_duplicate_names_rejected_without_replacing_model(declarations):
    system = lpy.LsystemCpp()
    system.setCode("LPY_PARAMETER(int, n, 2);\nAxiom: F(n)\n")
    system.setRuntimeParameter("n", 4)
    with pytest.raises(RuntimeError, match="[Rr]untime parameter"):
        system.setCode(declarations + "\nAxiom: F(1)\n")
    assert system.runtimeParameterValues() == {"n": 4}
    assert system.axiom[0].args == [2]
