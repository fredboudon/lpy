// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../core/parsing/syntax_tree.h"

namespace lpy::python {
class LsysRule;

class PythonSourceGenerator {
public:
    PythonSourceGenerator(const std::string& source, std::string_view layout) : source_(source), layout_(layout) {}

    void appendHost(core::syntax::SourceSpan span, bool trivia = false);
    void appendModules(const core::syntax::ModuleNode& node);
    void appendComment(core::syntax::SourceSpan span);
    void appendExpression(const std::string& expression, core::syntax::SourceSpan span);
    void appendRule(const core::syntax::RuleNode& node, LsysRule& rule);
    void appendAxiom(const core::syntax::DirectiveNode& node);
    std::string finish();

private:
    const std::string& source_;
    std::string_view layout_;
    std::string code_;
    std::string callers_;
};

} // namespace lpy::python
