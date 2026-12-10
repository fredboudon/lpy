// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsysrule.h"
#include <array>
#include <memory>
#include <stdexcept>

namespace lpy::core {

struct LsystemRuleTypes {
    enum eRuleType { eProduction, eDecomposition, eInterpretation };
};

// Declaration order in each section is the priority used by the rule index.
class RuleGroup : public LsystemRuleTypes {
public:
    using RuleSet = std::vector<std::unique_ptr<LsysRule>>;

    RuleGroup() = default;
    LPY_API RuleGroup(const RuleGroup& source);
    RuleGroup(RuleGroup&&) noexcept = default;
    RuleGroup& operator=(RuleGroup source) noexcept {
        sections_.swap(source.sections_);
        return *this;
    }

    const RuleSet& getGroup(eRuleType type) const { return sections_.at(type); }
    void add(eRuleType type, std::unique_ptr<LsysRule> rule) {
        if (!rule) throw std::invalid_argument("Cannot register a null rule");
        sections_.at(type).push_back(std::move(rule));
    }
    static LPY_API void appendCopies(std::vector<RuleGroup>& destination, const std::vector<RuleGroup>& sourceGroups);

private:
    std::array<RuleSet, 3> sections_;
};

} // namespace lpy::core
