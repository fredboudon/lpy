// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "matching.h"
#include "../core/lsysrule.h"
#include "../core/parsing/pattern.h"

LPY_BEGIN_NAMESPACE
namespace cpp::detail {

struct SourceBlock {
    std::size_t firstLine;
    std::string code;
};

struct SourcePatternModule;
using SourcePattern = std::vector<SourcePatternModule>;

struct SourceConstrainedCapture {
    std::size_t condition;
};

struct SourceFixedValue {
    std::size_t expression;
};

struct SourceConstraint {
    std::string variable;
    SourceBlock expression;
    bool structured;
};

struct SourceModuleClass {
    std::string name;
};

using SourcePatternArgument = std::variant<PatternArgument, SourcePattern, SourceConstrainedCapture, SourceModuleClass,
                                           SourceFixedValue>;

struct SourcePatternModule {
    std::string name;
    std::vector<SourcePatternArgument> arguments;
};

struct SourceCapture {
    std::string name;
    bool structured;
};

struct SourceRule {
    core::RulePatterns<SourcePattern> patterns;
    std::vector<SourceCapture> captures;
    SourceBlock body;
};

struct SourceDocument {
    std::string source;
    std::string layout;
    core::syntax::SyntaxTree tree;
};

struct SourceModel {
    std::optional<SourceBlock> axiom;
    std::vector<const core::syntax::ModuleNode*> moduleLines;
    std::vector<SourceBlock> numericDirectives;
    std::vector<SourceBlock> declarations;
    std::vector<std::vector<std::string>> filters;
    std::vector<SourceBlock> groups;
    std::vector<SourceRule> rules;
    std::vector<SourcePattern> queries;
    std::vector<SourceConstraint> constraints;
    std::vector<SourceBlock> fixedValues;
};

SourceDocument readDocument(const std::string& filename);
SourceModel lowerModel(std::string_view source, std::string_view layout, const core::syntax::SyntaxTree& tree);

} // namespace cpp::detail
LPY_END_NAMESPACE
