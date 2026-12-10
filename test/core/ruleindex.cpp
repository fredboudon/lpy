// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/rulemap.h"
#include "cpp/lsysrule.h"
#include "python/lpyrun.h"
#include "python/lsysrule.h"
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
}
}

int main()
{
    lpy::python::Lpy_Initialize();
    index_mixed_rules();
    lpy::python::Lpy_Finalize();
}
