import traceback

import pytest

from openalea.lpy import Lsystem

from testresources import active_context, assert_axial_tree


ORIGINAL = """marker = 'valid'
module TransactionModule(value) : scale = 2
Axiom: TransactionModule(3)
production:
TransactionModule(value) --> TransactionModule(value + 1)
"""


@pytest.mark.parametrize(("source", "error_type", "failing_line"), [
    ("""module TransactionModule(other) : scale = 8
Axiom: TransactionModule(9)
production:
TransactionModule(other):
    tree = makestring (A
                       B)
    if True print('invalid')
""", SyntaxError, 7),
    ("# header\nAxiom: TransactionModule(9)\nderivation length:\n", SyntaxError, 3),
    ("""marker = 'replacement'
module TransactionModule(other) : scale = 8
Axiom:
    raise RuntimeError('failed axiom')
""", RuntimeError, 4),
    ("""Axiom: TransactionModule(9)
###### INITIALISATION ######
def __initialiseContext__(context):
    raise RuntimeError('failed initialization')
""", RuntimeError, 4),
])
def test_failed_setcode_preserves_model_and_reports_source_line(source, error_type, failing_line):
    lsystem = Lsystem()
    lsystem.filename = "transaction.lpy"
    lsystem.setCode(ORIGINAL)
    context = lsystem.context()

    with pytest.raises(error_type) as error:
        lsystem.setCode(source)

    if error_type is SyntaxError:
        assert (error.value.filename, error.value.lineno) == ("transaction.lpy", failing_line)
    else:
        frame = traceback.extract_tb(error.value.__traceback__)[-1]
        assert (frame.filename, frame.lineno) == ("transaction.lpy", failing_line)

    assert context["marker"] == "valid"
    assert lsystem.context()["marker"] == "valid"
    with active_context(context):
        module = context["TransactionModule"]
        assert list(module.parameterNames) == ["value"]
        assert module.scale == 2
    assert_axial_tree(lsystem, lsystem.axiom, "TransactionModule(3)")
    assert_axial_tree(lsystem, lsystem.iterate(), "TransactionModule(4)")

    lsystem.setCode("Axiom: F(2)\n")
    assert_axial_tree(lsystem, lsystem.axiom, "F(2)")
    assert context["marker"] == "valid"
