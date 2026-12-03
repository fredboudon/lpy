// SPDX-License-Identifier: GPL-2.0-or-later
#include "cpp/module.h"

#include <cassert>
#include <type_traits>

int main()
{
    using LPY(core::ModuleKind);
    using LPY(cpp::ModuleClassTable);
    using LPY(cpp::ParamModule);
    static_assert(std::is_same_v<ModuleClassTable, LPY(core::ModuleClassTable)>);
    static_assert(std::is_same_v<LPY(cpp::ModuleClass), LPY(core::ModuleClass)>);

    ModuleClassTable table;
    const auto base = table.declare("Base");
    base->setParameterNames({"weight"});
    base->setScale(3);
    const auto child = table.declare("Branch");
    child->setParameterNames({"length"});
    child->setBases({base});
    assert(child->issubclass(base) && child->getScale() == 3);
    assert(child->getParameterPosition("weight") == 1);
    assert((child->getParameterNames() == std::vector<std::string>{"length", "weight"}));

    assert(table.alias("BranchTip", "Branch") == child);
    const std::string source = "BranchTipBase";
    std::size_t length = 0;
    assert(table.findPrefix(source.begin(), source.end(), length) == child && length == 9);
    ParamModule fromName(table.find("Branch"));
    ParamModule fromAlias(table.find("BranchTip"));
    assert(fromName == fromAlias && fromName.scale() == 3);
    assert(table.remove("Branch"));
    assert(!table.find("Branch") && table.find(child->getId()) == child);
    assert(fromName.name() == "BranchTip");

    child->activate(false);
    length = 10;
    assert(!table.findPrefix(source.begin(), source.end(), length) && length == 0);
    assert(table.declare("BranchTip") == child && child->isActive());

    ModuleClassTable otherTable;
    const auto unrelated = otherTable.declare("Other");
    assert(unrelated->getId() == base->getId() && !child->issubclass(unrelated));
    bool rejected = false;
    try {
        base->setBases({child});
    }
    catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected && !base->hasBaseClasses() && child->issubclass(base));

    auto& commonTable = ModuleClassTable::get();
    const auto registered = commonTable.declare("Shared");
    commonTable.alias("SharedAlias", "Shared");
    assert(ParamModule("Shared").getClass() == registered);
    assert(ParamModule("SharedAlias") == ParamModule("Shared"));

    ModuleClassTable scoped;
    scoped.retainDeclarations(false);
    {
        const auto temporary = scoped.declare("Temporary");
        assert(scoped.find("Temporary") == temporary);
    }
    assert(scoped.empty() && !scoped.find("Temporary"));
    assert(scoped.declare("Replacement")->getId() == 0);
}
