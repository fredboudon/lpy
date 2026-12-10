// SPDX-License-Identifier: GPL-2.0-or-later
#include "rulemap.h"
#include "moduleclass.h"

namespace lpy::core {

RuleIndex::RuleIndex(const Candidates& rules, eDirection direction, bool inheritance)
    : rulesByClass_(ModuleClass::getMaxId()) {
    ModuleClassList derivedClasses;
    if (inheritance) {
        for (const auto& type : ModuleClassTable::get().getClasses()) {
            if (type->hasBaseClasses()) derivedClasses.push_back(type);
        }
    }
    for (const auto* rule : rules) {
        for (const auto id : rule->predecessorClassIds(direction)) {
            const auto base = ModuleClassTable::get().find(id);
            if (base && base->kind() == ModuleKind::Star) {
                for (auto& candidates : rulesByClass_) candidates.push_back(rule);
                defaults_.push_back(rule);
            } else {
                rulesByClass_.at(id).push_back(rule);
                if (base) {
                    for (const auto& type : derivedClasses) {
                        if (type != base && type->issubclass(base)) rulesByClass_[type->getId()].push_back(rule);
                    }
                }
            }
        }
    }
}

} // namespace lpy::core
