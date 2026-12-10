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


def test_interpret_runs_python_callbacks_with_and_without_rules():
    for rule, expected in (("", ["F", "A", "F"]), ("A --> B", ["F", "B", "F"])):
        system = Lsystem()
        system.setCode("""
events = []
def StartInterpretation(turtle):
    events.append(("start", turtle))
    produce F(1)
def EndInterpretation(turtle):
    events.append(("end", turtle))
    produce F(2)
Axiom: A
interpretation:
""" + rule + "\n")
        result = system.interpret(system.axiom)
        assert [module.name for module in result] == expected
        events = system.context()["events"]
        assert [name for name, turtle in events] == ["start", "end"]
        assert events[0][1] is events[1][1]
