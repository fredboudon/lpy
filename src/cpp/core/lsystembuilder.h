// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsystem.h"
#include "parsing/syntax_tree.h"
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace lpy::core {

// The backend lowers host expressions and rule bodies. The builder owns the
// assembly order and resolves the AST's indices into the loaded L-system.
template<class Rule, class Filter>
class LsystemBuilder : private LsystemRuleTypes {
public:
    explicit LsystemBuilder(Lsystem& system) : system_(system) {}

    template<class Backend>
    void build(const syntax::SyntaxTree& tree, Backend& backend) {
        groups_.clear();
        filters_.clear();

        // A compiled backend may need all module bindings before materializing
        // the axiom and rules. Filters still see declarations in source order.
        if constexpr (Backend::bindModulesFirst) {
            backend.prepare(tree);
            std::vector<const syntax::NumericDirectiveNode*> settings;
            std::vector<const syntax::GroupNode*> groups;
            std::vector<const syntax::RuleNode*> rules;
            tree.visit([&](const auto& node) {
                using Node = std::decay_t<decltype(node)>;
                if constexpr (std::is_same_v<Node, syntax::NumericDirectiveNode>) settings.push_back(&node);
                else if constexpr (std::is_same_v<Node, syntax::GroupNode>) groups.push_back(&node);
                else if constexpr (std::is_same_v<Node, syntax::RuleNode>) rules.push_back(&node);
                else apply(node, backend);
            });
            backend.finishBindings();
            applyAxiom(backend);
            for (const auto* setting : settings) apply(*setting, backend);
            for (const auto* group : groups) apply(*group, backend);
            for (const auto* rule : rules) apply(*rule, backend);
        } else {
            tree.visit([&](const auto& node) { apply(node, backend); });
            backend.compile();
            applyAxiom(backend);
        }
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
    template<class Backend>
    void applyAxiom(Backend& backend) {
        if (const auto axiom = backend.readAxiom()) setAxiom(*axiom);
    }

    template<class Node, class Backend>
    void apply(const Node& node, Backend& backend) { backend.lower(node); }

    template<class Backend>
    void apply(const syntax::ModuleNode& node, Backend& backend) {
        const auto scale = backend.evaluateScale(node);
        ModuleClassList bases;
        for (const auto& name : node.metadata.bases) {
            auto base = backend.findBase(name);
            if (!base) backend.missingBase(name, node.source.line);
            bases.push_back(std::move(base));
        }
        for (const auto& declaration : node.declarations) {
            const auto type = declaration.alias ? backend.declareAlias(declaration) : backend.declareModule(declaration);
            const bool hasScale = scale != ModuleClass::DEFAULT_SCALE;
            if (hasScale || !bases.empty()) {
                auto& attributes = backend.attributesFor(type);
                if (hasScale) attributes.scale = scale;
                if (!bases.empty()) backend.setModuleBases(type, attributes, bases);
            }
        }
        backend.modulesAdded(node);
    }

    template<class Backend>
    void apply(const syntax::FilterNode& node, Backend& backend) {
        const auto modules = backend.resolveFilter(node);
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
