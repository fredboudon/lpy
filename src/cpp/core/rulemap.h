// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "moduleclass.h"
#include "../global.h"

LPY_BEGIN_NAMESPACE
namespace core {

template<class Rule>
class RulePtrMap {
public:
    using RulePtrSet = std::vector<const Rule*>;
    using RulePtrSetMap = std::vector<RulePtrSet>;

    RulePtrMap() = default;

    explicit RulePtrMap(const RulePtrSet& rules, eDirection direction = eForward)
        : rulesByClass_(ModuleClass::getMaxId()), size_(rules.size()) {
        ModuleClassList derivedClasses;
        using Matching = typename Rule::Matching;
        if (Matching::isInheritanceModuleMatchingActivated()) {
            for (const auto& type : ModuleClassTable::get().getClasses()) {
                if (type->hasBaseClasses()) derivedClasses.push_back(type);
            }
        }
        for (auto* rule : rules) {
            const auto classes = direction == eForward ? rule->predecessor().getFirstClassId()
                                                       : rule->predecessor().getLastClassId();
            for (const auto id : classes) {
                const auto base = ModuleClassTable::get().find(id);
                if (base && base->kind() == ModuleKind::Star) {
                    for (auto& candidates : rulesByClass_) candidates.push_back(rule);
                    defaults_.push_back(rule);
                } else {
                    rulesByClass_[id].push_back(rule);
                    if (base) {
                        for (const auto& type : derivedClasses) {
                            if (type != base && type->issubclass(base)) rulesByClass_[type->getId()].push_back(rule);
                        }
                    }
                }
            }
        }
    }

    const RulePtrSet& operator[](std::size_t id) const {
        return id < rulesByClass_.size() ? rulesByClass_[id] : defaults_;
    }
    bool empty() const { return size_ == 0; }
    std::size_t size() const { return size_; }

private:
    RulePtrSetMap rulesByClass_;
    RulePtrSet defaults_;
    std::size_t size_ = 0;
};

} // namespace core
LPY_END_NAMESPACE
