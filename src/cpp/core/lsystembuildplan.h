// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "parsing/syntax_tree.h"

namespace lpy::core {

// Borrowed nodes from the source document, in each phase's execution order.
struct LsystemBuildPlan {
    using Binding = std::variant<const syntax::ModuleNode*, const syntax::FilterNode*>;
    std::vector<Binding> bindings;
    std::vector<const syntax::NumericDirectiveNode*> settings;
    std::vector<const syntax::GroupNode*> groups;
    std::vector<const syntax::RuleNode*> rules;

    template<class Lower>
    void collect(const syntax::SyntaxTree& tree, Lower lower) {
        tree.visit([&](const auto& node) {
            lower(node);
            record(node);
        });
    }

private:
    template<class Node> void record(const Node&) {}
    void record(const syntax::ModuleNode& node) { bindings.emplace_back(&node); }
    void record(const syntax::FilterNode& node) { bindings.emplace_back(&node); }
    void record(const syntax::NumericDirectiveNode& node) { settings.push_back(&node); }
    void record(const syntax::GroupNode& node) { groups.push_back(&node); }
    void record(const syntax::RuleNode& node) { rules.push_back(&node); }
};

} // namespace lpy::core
