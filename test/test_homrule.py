from openalea.lpy import AxialTree, Lsystem


def test_addHomRule():
    """Interpret a branched string using a rule added from Python."""
    system = Lsystem()
    context = system.context()
    modules = "HomRuleRoot,HomRuleAxis,HomRuleDraw"
    context.makeCurrent()
    try:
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
    finally:
        context.done()


if __name__ == '__main__':
    test_addHomRule()

