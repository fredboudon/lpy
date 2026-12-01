import pytest

from openalea.lpy import Lsystem

from testresources import assert_axial_tree


@pytest.mark.parametrize("in_production", [False, True])
@pytest.mark.parametrize("axiom_keyword", ["Axiom", "axiom"])
def test_derivation_length_directive_evaluates_python(in_production, axiom_keyword):
    lsystem = Lsystem()
    directive = "derivation length: steps + 1"
    before = "" if in_production else directive
    after = directive if in_production else ""
    lsystem.setCode(f"""
steps = 2
{axiom_keyword}: A(0)
{before}
production:
{after}
A(x) --> A(x + 1)
""")

    assert lsystem.derivationLength == 3
    assert_axial_tree(lsystem, lsystem.iterate(), "A(3)")


@pytest.mark.parametrize("section", ["interpretation", "homomorphism"])
def test_section_directives_with_function_axiom_and_depths(section):
    lsystem = Lsystem()
    lsystem.setCode(f"""
Axiom:
    nproduce A
derivation length: 1
production:
A --> B
decomposition:
maximum depth: 1 + 1
B --> C
C --> D
D --> E
{section}:
maximum depth: 1
D --> F
F --> G
endlsystem
after_rules = 42
""")

    result = lsystem.iterate()
    assert_axial_tree(lsystem, result, "D")
    assert_axial_tree(lsystem, lsystem.interpret(result), "F")
    assert lsystem.context()["after_rules"] == 42


def test_group_and_endgroup_select_rules():
    lsystem = Lsystem()
    lsystem.setCode("""
def Start():
    useGroup(2)
Axiom: A B
production:
group 1:
A --> C
group 1 + 1:
A --> D
endgroup
B --> E
""")

    assert_axial_tree(lsystem, lsystem.iterate(), "D E")


@pytest.mark.parametrize("directive", ["ignore: X", "consider: A B"])
def test_context_directives_apply_and_reset_per_rule(directive):
    lsystem = Lsystem()
    lsystem.setCode(f"""
Axiom: A X B A X C
production:
{directive}
A < B --> D
{directive.split(':')[0]}:
A < C --> E
""")

    assert_axial_tree(lsystem, lsystem.iterate(), "A X D A X C")


@pytest.mark.parametrize("directive", ["ignore: X", "consider: A B"])
def test_context_directives_before_production_apply_to_rules(directive):
    lsystem = Lsystem()
    lsystem.setCode(f"""
Axiom: A X B
{directive}
production:
A < B --> C
""")

    assert_axial_tree(lsystem, lsystem.iterate(), "A X C")


def test_lpyimport_loads_rules_and_python_namespace(tmp_path):
    imported = tmp_path / "imported.lpy"
    imported.write_text("""
imported_value = 7
production:
A --> B(2)
""")
    lsystem = Lsystem()
    lsystem.setCode(f"""
lpyimport {imported.with_suffix("")}
Axiom: A
derivation length: 2
production:
B(value) --> C(value + imported_value)
""")

    assert lsystem.context()["imported_value"] == 7
    assert_axial_tree(lsystem, lsystem.iterate(), "C(9)")


def test_pastefile_expands_directives_before_parsing(tmp_path):
    source = tmp_path / "directives.lpy"
    source.write_text("Axiom: A(4)\nderivation length: 2\n")
    lsystem = Lsystem()
    lsystem.setCode(f"""
%pastefile {source}
production:
A(value) --> A(value + 1)
""")

    assert lsystem.derivationLength == 2
    assert_axial_tree(lsystem, lsystem.iterate(), "A(6)")


@pytest.mark.parametrize("source, expected", [("Axiom: A(2)", "A(2)"), ("Axiom:", "")])
def test_axiom_at_end_of_file_without_newline(source, expected):
    lsystem = Lsystem()
    lsystem.setCode(source)

    assert_axial_tree(lsystem, lsystem.axiom, expected)


def test_undeclare_stops_at_newline():
    lsystem = Lsystem()
    lsystem.setCode("""
module RemovedFirst, RemovedSecond
undeclare RemovedFirst, RemovedSecond
Axiom: A
""")

    assert_axial_tree(lsystem, lsystem.axiom, "A")
    assert {"RemovedFirst", "RemovedSecond"}.isdisjoint(
        module.name for module in lsystem.context().declaredModules()
    )


def test_initialization_declarations_and_import_are_applied_in_order(tmp_path):
    imported = tmp_path / "file_order_import.lpy"
    imported.write_text("""
module FileOrderImported(value)
imported_scale = 6
production:
FileOrderImported(value) --> FileOrderImported(value + 1)
""")

    lsystem = Lsystem()
    lsystem.setCode(f"""
module FileOrderFirst : scale = record_scale('before import', initial_scale)
lpyimport {imported.with_suffix("")}
module FileOrderChild(value) : base = FileOrderImported, scale = record_scale('after import', imported_scale)
events.append('top-level Python')
Axiom:
    events.append('axiom')
    nproduce FileOrderImported(1) FileOrderChild(2)
production:
FileOrderChild(value) --> FileOrderChild(value + imported_scale)
###### INITIALISATION ######
events = []
initial_scale = 2

def record_scale(phase, value):
    events.append((phase, value))
    return value

def __initialiseContext__(context):
    events.append('initialization')
    context.options.setSelection('Module declaration', 'Mandatory')
""", parameters={"initial_scale": 4})

    assert lsystem.context()["events"] == [
        "initialization",
        ("before import", 4),
        ("after import", 6),
        "top-level Python",
        "axiom",
    ]
    assert_axial_tree(lsystem, lsystem.axiom, "FileOrderImported(1) FileOrderChild(2)")
    assert_axial_tree(lsystem, lsystem.iterate(), "FileOrderImported(2) FileOrderChild(8)")


def test_pasted_initialization_runs_before_file_directives(tmp_path):
    axiom = tmp_path / "file_order_axiom.lpy"
    axiom.write_text("Axiom: FileOrderInitialModule(3)\n")
    initialisation = tmp_path / "file_order_initialization.lpy"
    initialisation.write_text("""
###### INITIALISATION ######
def __initialiseContext__(context):
    context.declare("FileOrderInitialModule(value)")
    context.options.setSelection('Module declaration', 'Mandatory')
""")

    lsystem = Lsystem()
    lsystem.setCode(f"%pastefile {axiom}\n%pastefile {initialisation}\n")

    assert_axial_tree(lsystem, lsystem.axiom, "FileOrderInitialModule(3)")


def test_file_items_keep_python_rule_and_declaration_order():
    lsystem = Lsystem()
    generated = lsystem.setCode("""
events = ['first Python block']
module OrderedHead, Tail, BeforeSplit(value)
Axiom: OrderedHeadTail(2)
production:
OrderedHeadTail(value) --> BeforeSplit(value)
endlsystem
events.append('between sections')
module OrderedHeadTail(value)
production:
BeforeSplit(value) --> OrderedHeadTail(value + 1)
endlsystem
events.append('last Python block')
""", debug=True)

    assert lsystem.context()["events"] == [
        "first Python block", "between sections", "last Python block",
    ]
    assert generated.index("first Python block") < generated.index("def ")
    assert generated.index("between sections") < generated.index("OrderedHeadTail = ")
    assert generated.index("OrderedHeadTail = ") < generated.index("last Python block")
    assert_axial_tree(lsystem, lsystem.axiom, "OrderedHead Tail(2)")
    assert_axial_tree(lsystem, lsystem.iterate(1), "BeforeSplit(2)")
    assert_axial_tree(lsystem, lsystem.iterate(2), "OrderedHeadTail(3)")
