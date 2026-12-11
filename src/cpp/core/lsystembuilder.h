// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsystem.h"
#include "lsystembuildplan.h"
#include <optional>
#include <utility>
#include <vector>

namespace lpy::core {

// A loader can override the notifications it needs while keeping its own
// compilation and materialization methods explicit.
struct LsystemBuildNotifications {
    void finishBindings() {}
    void modulesAdded(const syntax::ModuleNode&) {}
    void filterResolved(const syntax::FilterNode&) {}
    template<class Rule> void ruleAdded(const syntax::RuleNode&, Rule&) {}
    template<class Builder> void finish(Builder&) {}
};

// The backend lowers host expressions and rule bodies. The builder owns the
// assembly order and resolves the AST's indices into the loaded L-system.
template<class Rule, class Filter>
class LsystemBuilder : private LsystemRuleTypes {
public:
    explicit LsystemBuilder(Lsystem& system) : system_(system) {}

    template<class Backend>
    void build(const syntax::SyntaxTree& tree, Backend& backend) {
        reset();
        tree.visit([&](const auto& node) { apply(node, backend); });
        backend.compile();
        applyAxiom(backend);
        backend.finish(*this);
    }

    // Compiled backends lower host code first and bind declarations and filters
    // in source order before materializing the compiled axiom and rules.
    template<class Backend>
    void buildStaged(const syntax::SyntaxTree& tree, Backend& backend) {
        reset();
        LsystemBuildPlan plan;
        backend.prepare(tree, plan);
        for (const auto& binding : plan.bindings)
            std::visit([&](const auto* node) { apply(*node, backend); }, binding);
        backend.finishBindings();
        applyAxiom(backend);
        for (const auto* setting : plan.settings) apply(*setting, backend);
        for (const auto* group : plan.groups) apply(*group, backend);
        for (const auto* rule : plan.rules) apply(*rule, backend);
        backend.finish(*this);
    }

    void setAxiom(const Lsystem::String& axiom) { system_.setAxiom(axiom); }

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
    Rule& addRule(eRuleType type, std::size_t group, const Filter& filter, PrepareRule prepare) {
        const char prefix = type == eDecomposition ? 'd' : type == eInterpretation ? 'h' : 'p';
        auto rule = prepare(system_.nbRules(type, group), group, prefix);
        rule.consider(filter);
        return dynamic_cast<Rule&>(system_.storeRule(rule.clone(), type, group));
    }

private:
    void reset() {
        groups_.clear();
        filters_.clear();
    }

    template<class Backend>
    void applyAxiom(Backend& backend) {
        if (const auto axiom = backend.readAxiom()) setAxiom(*axiom);
    }

    template<class Node, class Backend>
    void apply(const Node& node, Backend& backend) { backend.lower(node); }

    template<class Backend>
    void apply(const syntax::ModuleNode& node, Backend& backend) {
        const auto scale = backend.evaluateScale(node);
        auto& bindings = backend.moduleDeclarations();
        ModuleClassList bases;
        for (const auto& name : node.metadata.bases) {
            auto base = bindings.findClass(name);
            if (!base) backend.missingBase(name, node.source.line);
            bases.push_back(std::move(base));
        }
        for (const auto& declaration : node.declarations) {
            const auto type = bindings.declare(declaration);
            if (scale != ModuleClass::DEFAULT_SCALE || !bases.empty()) bindings.applyMetadata(type, scale, bases);
        }
        backend.modulesAdded(node);
    }

    template<class Backend>
    void apply(const syntax::FilterNode& node, Backend& backend) {
        auto modules = backend.resolveFilter(node);
        backend.filterResolved(node);
        filters_.push_back(ConsiderFilter::make(modules, node.method));
    }

    template<class Backend>
    void apply(const syntax::GroupNode& node, Backend& backend) {
        groups_.push_back(backend.evaluateGroup(node));
    }

    template<class Backend>
    void apply(const syntax::NumericDirectiveNode& node, Backend& backend) {
        if (const auto value = backend.evaluateNumeric(node)) setNumericSetting(node.setting, *value);
    }

    template<class Backend>
    void apply(const syntax::RuleNode& node, Backend& backend) {
        const auto type = node.section == syntax::RuleSection::Decomposition ? eDecomposition
                        : node.section == syntax::RuleSection::Interpretation ? eInterpretation : eProduction;
        const auto groupId = node.group ? groups_.at(*node.group) : 0;
        const auto filter = node.filter ? filters_.at(*node.filter) : Filter{};
        auto& rule = addRule(type, groupId, filter, [&](auto id, auto group, auto prefix) {
            return backend.prepareRule(node, id, group, prefix);
        });
        backend.ruleAdded(node, rule);
    }

    Lsystem& system_;
    std::vector<std::size_t> groups_;
    std::vector<Filter> filters_;
};

} // namespace core
