import re

import pytest

from openalea.lpy import Lsystem

from testresources import active_context, assert_axial_tree


@pytest.mark.parametrize(("rule", "expected"), [
    ("B(value) --> D(value + 1)", "A(2) D(4) C(4)"),
    ("B(value) -static-> D", "A(2) D C(4)"),
    ("""B(value):
    if InLeftContext(A(a), {'unused': [1, 2], 'other': None}):
        fragment = makestring (D(value)
                               E(value + 1))
        nproduce F(fragment[0][0])
        produce G(fragment[1][0])
""", "A(2) F(3) G(4) C(4)"),
])
def test_file_and_dynamic_rule_use_the_same_translation(rule, expected):
    preamble = "Axiom: A(2) B(3) C(4)\n"
    file_rule = Lsystem()
    file_rule.setCode(f"{preamble}production:\n{rule}\n")
    dynamic_rule = Lsystem()
    dynamic_rule.setCode(preamble)
    dynamic_rule.addRule(rule)

    def normalized_python(lsystem):
        with active_context(lsystem.context()):
            generated = lsystem.productionRule(0).code()
        return re.sub(r"(pproduce|pInLeftContext)\(\d+", r"\1(<id>", generated).rstrip()

    assert normalized_python(file_rule) == normalized_python(dynamic_rule)
    assert_axial_tree(file_rule, file_rule.iterate(), expected)
    assert_axial_tree(dynamic_rule, dynamic_rule.iterate(), expected)
