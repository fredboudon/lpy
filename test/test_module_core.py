from openalea.lpy import Lsystem, Module, ParamModule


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
