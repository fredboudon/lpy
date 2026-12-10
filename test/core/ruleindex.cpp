// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/rulemap.h"
#include "core/rulegroup.h"
#include "cpp/lsysrule.h"
#include "python/lpyrun.h"
#include "python/lsystem.h"
#include <cassert>

namespace {
void index_mixed_rules()
{
    using namespace lpy;
    python::LsysRule pythonRule;
    pythonRule.set("Ff --> F");
    const auto body = [](const cpp::MatchArguments&) { return core::AxialTree{}; };
    cpp::LsysRule native({cpp::PatternModule("F")}, body);
    cpp::LsysRule wildcard({cpp::PatternModule("*")}, body);
    const std::vector<const core::LsysRule*> rules{&native, &wildcard, &pythonRule};
    auto& classes = core::ModuleClassTable::get();
    const auto draw = classes.find("F");
    const auto f = draw->getId();
    const auto move = classes.find("f")->getId();
    const auto child = classes.declare("IndexDrawChild");
    child->setBases({draw});
    const core::RuleIndex forward(rules, core::eForward, false);
    const core::RuleIndex backward(rules, core::eBackward, false);
    using Candidates = core::RuleIndex::Candidates;
    assert((forward[f] == Candidates{&native, &wildcard, &pythonRule}));
    assert((forward[move] == Candidates{&wildcard}));
    assert((backward[f] == Candidates{&native, &wildcard}));
    assert((backward[move] == Candidates{&wildcard, &pythonRule}));
    assert((forward[core::ModuleClass::getMaxId()] == Candidates{&wildcard}));
    assert((forward[child->getId()] == Candidates{&wildcard}));
    const core::RuleIndex inherited(rules, core::eForward, true);
    assert((inherited[child->getId()] == Candidates{&native, &wildcard, &pythonRule}));

    core::RuleGroup group;
    group.add(core::RuleGroup::eProduction, native.clone());
    group.add(core::RuleGroup::eProduction, pythonRule.clone());
    const core::RuleGroup copy = group;
    const auto& copied = copy.getGroup(core::RuleGroup::eProduction);
    assert(dynamic_cast<const cpp::LsysRule*>(copied[0].get()));
    assert(dynamic_cast<const python::LsysRule*>(copied[1].get()));
    group.getGroup(core::RuleGroup::eProduction)[1]->setId(71);
    assert(copied[1]->getId() == pythonRule.getId());
}

void copy_python_subsystem()
{
    using namespace lpy;
    python::Lsystem target;
    target.set("Axiom: AB\nproduction:\nA --> F\n");
    const auto* original = &target.productionRule(0, 0);
    {
        python::Lsystem source;
        source.set("Axiom: A\nproduction:\nA --> C\nB: produce D\n");
        target.addSubLsystem(source);
        assert(&target.productionRule(1, 0) != &source.productionRule(0, 0));
    }
    target.addSubLsystem(target);
    assert(target.nbProductionRules(0) == 6);
    assert(&target.productionRule(0, 0) == original);
    assert(&target.productionRule(3, 0) != original);
    const auto result = target.derive(1);
    assert(result.size() == 2 && result.front().name() == "F" && result.back().name() == "D");
}
} // namespace

int main()
{
    lpy::python::Lpy_Initialize();
    index_mixed_rules();
    copy_python_subsystem();
    lpy::python::Lpy_Finalize();
}
