// SPDX-License-Identifier: GPL-2.0-or-later
#include "rulegroup.h"

namespace lpy::core {

RuleGroup::RuleGroup(const RuleGroup& source)
{
    for (auto type : {eProduction, eDecomposition, eInterpretation}) {
        auto& target = sections_.at(type);
        const auto& original = source.getGroup(type);
        target.reserve(original.size());
        for (const auto& rule : original) target.push_back(rule->clone());
    }
}

void RuleGroup::appendCopies(std::vector<RuleGroup>& destination, const std::vector<RuleGroup>& sourceGroups)
{
    // Clone before touching the destination, including for self-import.
    std::vector<RuleGroup> imported = sourceGroups;
    const auto existing = std::min(destination.size(), imported.size());
    destination.reserve(std::max(destination.size(), imported.size()));
    for (std::size_t i = 0; i < existing; ++i) {
        for (auto type : {eProduction, eDecomposition, eInterpretation}) {
            auto& target = destination[i].sections_.at(type);
            target.reserve(target.size() + imported[i].getGroup(type).size());
        }
    }
    for (std::size_t i = 0; i < imported.size(); ++i) {
        if (i >= existing) destination.push_back(std::move(imported[i]));
        else {
            for (auto type : {eProduction, eDecomposition, eInterpretation}) {
                auto& target = destination[i].sections_.at(type);
                auto& source = imported[i].sections_.at(type);
                std::move(source.begin(), source.end(), std::back_inserter(target));
            }
        }
    }
}

} // namespace lpy::core
