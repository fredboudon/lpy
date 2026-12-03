// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsystem.h"
#include "parsing/syntax_tree.h"
#include <optional>
#include <utility>
#include <vector>

LPY_BEGIN_NAMESPACE
namespace core {

// Each backend supplies the resolved classes and the prepared rule body.
// The builder keeps the declaration indices used by the syntax tree and registers the rules.
template<class Rule, class Filter>
class LsystemBuilder : private LsystemRuleTypes {
public:
    explicit LsystemBuilder(Lsystem<Rule>& system) : system_(system) {}

    template<class MakeFilter>
    void addFilter(eConsiderMethod method, const ModuleClassList& modules, MakeFilter makeFilter) {
        filters_.push_back(modules.empty() ? Filter{} : makeFilter(modules, method));
    }

    void addGroup(std::size_t group) { groups_.push_back(group); }

    void setNumericSetting(syntax::NumericSetting setting, std::size_t value) {
        switch (setting) {
        case syntax::NumericSetting::DerivationLength:
            system_.setDerivationLength(value);
            break;
        case syntax::NumericSetting::DecompositionDepth:
            system_.setDecompositionMaxDepth(value);
            break;
        case syntax::NumericSetting::InterpretationDepth:
            system_.setInterpretationMaxDepth(value);
            break;
        }
    }

    template<class PrepareRule>
    Rule& addRule(syntax::RuleSection section, std::optional<std::size_t> group,
                  std::optional<std::size_t> filter, PrepareRule prepare) {
        const auto type = section == syntax::RuleSection::Decomposition ? eDecomposition
                        : section == syntax::RuleSection::Interpretation ? eInterpretation : eProduction;
        const auto groupId = group ? groups_.at(*group) : 0;
        return addRule(type, groupId, filter ? filters_.at(*filter) : Filter{}, std::move(prepare));
    }

    template<class PrepareRule>
    Rule& addRule(eRuleType type, std::size_t group, const Filter& filter, PrepareRule prepare) {
        const char prefix = type == eDecomposition ? 'd' : type == eInterpretation ? 'h' : 'p';
        auto rule = prepare(system_.nbRules(type, group), group, prefix);
        rule.consider(filter);
        return system_.registerRule(std::move(rule), type, group);
    }

private:
    Lsystem<Rule>& system_;
    std::vector<std::size_t> groups_;
    std::vector<Filter> filters_;
};

} // namespace core
LPY_END_NAMESPACE
