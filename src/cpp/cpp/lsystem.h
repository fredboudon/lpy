// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsysrule.h"
#include "../core/lsystem.h"

LPY_BEGIN_NAMESPACE
namespace cpp {

class Lsystem : public core::Lsystem<LsysRule> {
public:
    void addRule(LsysRule rule, eRuleType type = eProduction, std::size_t group = 0) {
        rule.setGroupId(group);
        registerRule(std::move(rule), type, group);
    }
    void addProductionRule(LsysRule rule, std::size_t group = 0) { addRule(std::move(rule), eProduction, group); }
    void addDecompositionRule(LsysRule rule, std::size_t group = 0) { addRule(std::move(rule), eDecomposition, group); }

    void setGroup(std::size_t group) { group_ = group; }
    std::size_t getGroup() const { return group_; }
    void setDirection(eDirection direction) { direction_ = direction; }
    eDirection getDirection() const { return direction_; }

    void clear() {
        clearDerivation();
        group_ = 0;
        direction_ = eForward;
    }

    ModuleString derive() { return derive(getAxiom(), derivationLength()); }
    ModuleString derive(std::size_t iterations) { return derive(getAxiom(), iterations); }
    ModuleString derive(const ModuleString& source, std::size_t iterations) {
        ModuleString result = source;
        if (result.empty() || empty()) return result;
        deriveSteps(result, iterations, true, false,
                    [this](ModuleString&, std::size_t) { return IterationControl{direction_, group_}; },
                    [](ModuleString&, std::size_t) { return true; });
        return result;
    }

    ModuleString decompose(const ModuleString& source) const { return decomposeString(source, group_); }
    ModuleString partial_derivation(const ModuleString& source, std::size_t offset, std::size_t length) const {
        return partialRewrite(source, offset, length, {direction_, group_});
    }

private:
    ModuleString stepProduction(ModuleString& source, const RuleMap& rules, bool, bool& matched,
                                eDirection direction) override {
        auto result = rewriteRange(source, rules, 0, source.size(), direction, true, 1);
        matched = result.matched;
        return std::move(result.output);
    }

    std::size_t group_ = 0;
    eDirection direction_ = eForward;
};

} // namespace cpp
LPY_END_NAMESPACE
