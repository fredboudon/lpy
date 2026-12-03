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

template<class Arg>
struct SourceModule {
    std::string name;
    std::vector<Arg> arguments;
};

struct SourcePatternModule;
using SourcePattern = std::vector<SourcePatternModule>;

struct SourceConstrainedCapture {
    std::size_t condition;
};

struct SourceConstraint {
    std::string variable;
    SourceBlock expression;
    bool structured;
};

struct SourceModuleClass {
    std::string name;
};

using SourcePatternArgument = std::variant<PatternArgument, SourcePattern, SourceConstrainedCapture, SourceModuleClass>;

struct SourcePatternModule {
    std::string name;
    std::vector<SourcePatternArgument> arguments;
};

struct SourceCapture {
    std::string name;
    bool structured;
};

struct SourceFilter {
    eConsiderMethod method;
    std::size_t beforeDeclaration;
    std::vector<std::string> modules;
};

struct SourceRule {
    core::RulePatterns<SourcePattern> patterns;
    std::vector<SourceCapture> captures;
    SourceBlock body;
    std::optional<std::size_t> filter;
    std::optional<std::size_t> group;
    core::syntax::RuleSection section;
};

struct SourceNumericDirective {
    core::syntax::NumericSetting setting;
    SourceBlock expression;
};

struct SourceModel {
    std::vector<SourceModule<double>> axiom;
    std::vector<core::syntax::ModuleNode> moduleLines;
    std::vector<SourceNumericDirective> numericDirectives;
    std::vector<SourceBlock> declarations;
    std::vector<SourceFilter> filters;
    std::vector<SourceBlock> groups;
    std::vector<SourceRule> rules;
    std::vector<SourcePattern> queries;
    std::vector<SourceConstraint> constraints;
};

SourceModel readModel(const std::string& filename);

} // namespace cpp::detail
LPY_END_NAMESPACE
