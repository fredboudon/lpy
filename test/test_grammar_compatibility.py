"""Exercise the same LPy constructs through Lark and the C++ parser."""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from textwrap import dedent

import pytest
from openalea.lpy import Lsystem

from testresources import active_context, assert_axial_tree


GRAMMARS = Path(__file__).resolve().parents[1] / "doc" / "user"

@dataclass(frozen=True)
class Case:
    grammar: str
    start: str
    fragments: str | tuple[str, ...]
    source: str
    result: str | None
    structure: str | tuple[str, ...] | None
    tokens: tuple[tuple[str, ...], ...] = ()
    warning: str | None = None


CASES = [
    pytest.param(Case(
        "lsystem_directives", "start",
        r'derivation length: len({"key:\")#": [1, 2]}["key:\")#"])',
        "Axiom: A(0)\n{fragment}\nproduction:\nA(x) --> A(x+1)\n",
        "A(2)", "derivation_length"), id="directive-python-value",
    ),
    pytest.param(Case(
        "lsystem_directives", "start", "derivation length:",
        "{fragment}\nAxiom: A\n",
        None, None), id="directive-missing-value",
    ),
    pytest.param(Case(
        "lsystem_directives", "start", "group 2: # eqresistance",
        "def Start():\n    useGroup(2)\n\nAxiom: A\nproduction:\n"
        "{fragment}\nA --> B\nendgroup\n",
        "B", "group"), id="directive-group-trailing-comment",
    ),
    # The C++ scanner checks the keyword boundary before applying the table.
    pytest.param(Case(
        "lsystem_directives", "start", "moduleBoundary = 7",
        "{fragment}\nAxiom: A(moduleBoundary)\n",
        "A(7)", None), id="directive-prefix-in-python-identifier",
    ),
    pytest.param(Case(
        "lsystem_directives", "start", "module Boundary(value)",
        "{fragment}\nAxiom: Boundary(7)\n",
        "Boundary(7)", "module"), id="directive-module-keyword",
    ),
    pytest.param(Case(
        "module_declaration", "start",
        r'''Boundary(value) : scale = {"k,\")#": (2, 3)}["k,\")#"][1] # comment''',
        "module {fragment}\nAxiom: Boundary(7)\n",
        "Boundary(7)", "declaration_payload"), id="declaration-nested-attribute",
    ),
    pytest.param(Case(
        "module_declaration", "start", "Boundary(value) : scale = ([1)]",
        "module {fragment}\nAxiom: Boundary(7)\n",
        None, None), id="declaration-crossed-delimiters",
    ),
    pytest.param(Case(
        "rule_header", "start",
        r'''A < B(({"k\">#": [(2, 3)]}["k\">#"][0][0])) > C --> Hit''',
        "Axiom: A B(2) C A B(4) C\nproduction:\n{fragment}\n",
        "A Hit C A B(4) C", "ordinary"), id="header-context-and-python-value",
    ),
    pytest.param(Case(
        "rule_header", "start", "A << B >> C --> D",
        "Axiom: A B C\nproduction:\n{fragment}\n",
        None, None), id="header-incompatible-new-contexts",
    ),
    pytest.param(Case(
        "module_string", "production_string",
        r'''Boundary({"k": ["x\",)#", (1, 2)]}["k"][1][0]) B''',
        "module Boundary(value)\nAxiom: {fragment}\n",
        "Boundary(1) B", ("with_arguments", "bare"),
        tokens=(("MODULE", "ARGUMENTS", "MODULE"),),
    ), id="axiom-resolved-name-and-arguments",
    ),
    pytest.param(Case(
        "module_string", "pattern_string", "Boundary(x) B",
        "module Boundary(value)\nAxiom: Boundary(3) B\nproduction:\n{fragment} --> Hit(x)\n",
        "Hit(3)", ("with_arguments", "bare"),
        tokens=(("MODULE", "ARGUMENTS", "MODULE"),),
    ), id="pattern-resolved-name-and-binding",
    ),
    pytest.param(Case(
        "rule_body", "start",
        ('InLeftContext(A(a), {"key,)": [1, 2]})',
         'makestring (B([1,  # ) ]\n                   2], """text ), ]"""))',
         "nproduce (C(fragment[0][0][1]))", "produce D(value)"),
        dedent('''\
            Axiom: A(2) X(3)
            production:
            X(value):
                produce_suffix = "produce Z"
                assert produce_suffix == "produce Z"
                if {0}:
                    fragment = {1}
                    assert fragment[0][1] == "text ), ]"
                    {2}
                    {3}
            '''),
        "A(2) C(2) D(3)", ("left_context", "makestring", "nproduce", "produce"),
        tokens=(
            ("InLeftContext", "(", "PATTERN", ",", "PYTHON_EXPRESSION", ")"),
            ("makestring", "(", "MODULE_STRING", ")"),
            ("nproduce", "(", "MODULE_STRING", ")"),
            ("produce", "MODULE_STRING"),
        ),
    ), id="body-context-query-and-multiline-production",
    ),
    # The C++ context-query reader warns and accepts an empty pattern.
    pytest.param(Case(
        "rule_body", "start", ("InRightContext()",),
        "Axiom: A B\nproduction:\nA:\n    if {0}:\n        produce C\n",
        "C B", ("right_context",),
        tokens=(("InRightContext", "(", ")"),),
        warning="No parameter dictionary",
    ), id="body-missing-context-pattern",
    ),
    pytest.param(Case(
        "rule_body", "start", ("InLeftContext()",),
        "Axiom: A B\nproduction:\nB:\n    if {0}:\n        produce C\n",
        "A C", ("left_context",),
        tokens=(("InLeftContext", "(", ")"),),
        warning="No parameter dictionary",
    ), id="body-empty-left-context-query",
    ),
]

@pytest.mark.parametrize("case", CASES)
def test_cpp_parser(case):
    lsystem = Lsystem()
    if case.grammar == "rule_header":
        lsystem.context().options.setSelection("Module matching", 2)
    fragments = case.fragments if isinstance(case.fragments, tuple) else (case.fragments,)
    code = case.source.format(*fragments, fragment=case.fragments)
    if case.result is None:
        with pytest.raises((SyntaxError, ValueError)):
            lsystem.setCode(code)
        return
    if case.warning:
        with pytest.warns(Warning, match=case.warning):
            lsystem.setCode(code)
    else:
        lsystem.setCode(code)
    result = lsystem.iterate()
    assert_axial_tree(lsystem, result, case.result)
    if case.grammar == "module_declaration":
        with active_context(lsystem.context()):
            assert lsystem.context()["Boundary"].scale == 3


def parse_tokens(lark, grammar, tokens):
    literal_types = {
        terminal.pattern.value: terminal.name
        for terminal in grammar.terminals
        if terminal.pattern.type == "str"
    }
    parser = grammar.parse_interactive()
    for token in tokens:
        parser.feed_token(lark.Token(literal_types.get(token, token), token))
    return parser.feed_eof()


def test_cpp_parser_trace(tmp_path, monkeypatch):
    trace = tmp_path / "parser.tokens"
    monkeypatch.setenv("LPY_PARSER_TRACE", str(trace))
    lsystem = Lsystem()
    lsystem.setCode("""
module Boundary(value)
Axiom: Boundary(3) A
production:
Boundary(x) A:
    label = "produce"
    if InRightContext(B, {}):
        nproduce (C(x))
    produce D
""")

    records = [
        (start, tokens.split(), actions.split())
        for start, _, tokens, actions in
        (line.split("\t") for line in trace.read_text().splitlines())
    ]
    assert ("production_string", ["MODULE", "ARGUMENTS", "MODULE"],
            ["with_arguments", "bare"]) in records
    assert ("pattern_string", ["MODULE", "ARGUMENTS", "MODULE"],
            ["with_arguments", "bare"]) in records
    assert [record[1:] for record in records if record[0] == "construct"] == [
        (["InRightContext", "(", "PATTERN", ",", "PYTHON_EXPRESSION", ")"], ["right_context"]),
        (["nproduce", "(", "MODULE_STRING", ")"], ["nproduce"]),
        (["produce", "MODULE_STRING"], ["produce"]),
    ]


@pytest.mark.parametrize("case", CASES)
def test_lark_grammar(case):
    lark = pytest.importorskip("lark")
    grammar = lark.Lark.open(
        GRAMMARS / f"{case.grammar}.lark", start=case.start, keep_all_tokens=True,
        parser="lalr" if case.tokens else "earley",
    )

    def parse():
        # These token streams specify the expected scanner boundaries for the
        # same source fragments exercised through setCode().
        if case.tokens:
            return [parse_tokens(lark, grammar, tokens) for tokens in case.tokens]
        return [grammar.parse(case.fragments)]

    if case.structure is None:
        with pytest.raises(lark.exceptions.UnexpectedInput):
            parse()
        return

    trees = parse()
    if case.grammar == "module_string":
        assert tuple(str(node.data) for node in trees[0].children) == case.structure
    elif case.grammar == "rule_body":
        assert tuple(str(tree.children[0].data) for tree in trees) == case.structure
    else:
        assert list(trees[0].find_data(case.structure))
