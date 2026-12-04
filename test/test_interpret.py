from openalea.lpy import *

code = """
Axiom: A(0)
production:
interpretation:
A(x): produce F(x)@0(2*x)
"""
def test_interpret():
    l = Lsystem()
    l.setCode(code)
    modules = list(l.interpret(l.axiom))
    assert [(module.name, module.args) for module in modules] == [("F", [0]), ("@", []), ("0", [0])]


def test_interpret_iterator_copy_keeps_temporary_tree_alive():
    l = Lsystem()
    l.setCode(code)
    iterator = iter(iter(l.interpret(l.axiom)))
    assert [(module.name, module.args) for module in iterator] == [("F", [0]), ("@", []), ("0", [0])]
