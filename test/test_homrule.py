from openalea.lpy import AxialTree, Lsystem

from testresources import active_context

def test_addHomRule():
    """Interpret a branched string using a rule added from Python."""
    system = Lsystem()
    context = system.context()
    modules = "HomRuleRoot,HomRuleAxis,HomRuleDraw"
    with active_context(context):
        context.declare(modules)
        tree = AxialTree(
            "HomRuleRoot HomRuleAxis HomRuleDraw HomRuleDraw HomRuleDraw "
            "[+ HomRuleAxis HomRuleDraw HomRuleDraw HomRuleDraw] "
            "[- HomRuleAxis HomRuleDraw HomRuleDraw HomRuleDraw] "
            "HomRuleAxis HomRuleDraw"
        )
        system.addInterpretationRule("HomRuleDraw --> F", 0)
        scene = system.sceneInterpretation(system.interpret(tree))
        assert len(scene) == 10

        context.undeclare(modules)
        assert not context.declaredModules()


if __name__ == '__main__':
    test_addHomRule()
