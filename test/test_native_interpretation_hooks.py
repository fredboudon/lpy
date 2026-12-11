import pytest

from openalea import lpy
from openalea.plantgl.all import BoundingBox


@pytest.mark.parametrize("with_rules", [False, True])
def test_native_interpretation_hooks_return_commands(with_rules):
    system = lpy.LsystemCpp()
    system.setCode(
        """\
lpy::model::String StartInterpretation() {
    return {{"F", {1}}, {"F", {2}}};
}

lpy::model::String EndInterpretation(DerivationEvent& event) {
    if (event.tree.size() != 1 || double(event.tree[0].args[0]) != 3) throw 1;
    return {{"F", {4}}};
}

Axiom: F(3)
"""
        + ("interpretation:\nF(length) --> F(length + 5)\n" if with_rules else "")
    )

    commands = system.interpret(system.axiom)
    assert [module.name for module in commands] == ["F", "F", "F", "F"]
    assert [module.args[0] for module in commands] == [1, 2, 8 if with_rules else 3, 4]

    scene = system.sceneInterpretation(system.axiom)
    heights = [BoundingBox(shape.geometry).upperRightCorner.z for shape in scene]
    assert heights == pytest.approx([1, 3, 11, 15] if with_rules else [1, 3, 6, 10])
