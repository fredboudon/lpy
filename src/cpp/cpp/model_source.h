// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "matching.h"
#include "../core/lsysrule.h"
#include "../core/parsing/pattern.h"
#include <map>
#include <unordered_map>

namespace lpy {
namespace core { struct LsystemBuildPlan; }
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
    bool staticProduction = false;
};

struct SourceTypedModule {
    const core::syntax::ModuleDeclaration* declaration;
    std::size_t line;
};

inline std::string typedModuleSymbol(std::size_t index) { return "lpy_make_params_" + std::to_string(index); }

// Copied on the model thread. No class objects or registry references cross
// into the parser and code generator.
struct ModuleNames {
    std::map<std::string, core::ModuleKind, std::less<>> kinds;
    std::size_t longest = 0;
};

struct SourceModel {
    ModuleNames names;
    // Resolution decisions made by the lowerer, independent of unrelated
    // additions to the module registry.
    using NameResolution = std::vector<std::variant<std::size_t, core::ModuleKind>>;
    NameResolution resolution;

    // Each entry points at the generated data for one node in the source document.
    std::unordered_map<const void*, std::size_t> symbolIndices;

    template<class Node, class Value>
    void add(const Node& node, std::vector<Value>& entries, Value value) {
        symbolIndices.emplace(&node, entries.size());
        entries.push_back(std::move(value));
    }

    template<class Node>
    std::size_t index(const Node& node) const { return symbolIndices.at(&node); }

    std::optional<SourceBlock> axiom;
    std::vector<const core::syntax::ModuleNode*> moduleLines;
    std::vector<SourceBlock> numericDirectives;
    std::vector<SourceBlock> declarations;
    std::vector<std::vector<core::syntax::SourceSpan>> filters;
    std::vector<SourceBlock> groups;
    std::vector<SourceRule> rules;
    std::vector<SourcePattern> queries;
    std::vector<SourceConstraint> constraints;
    std::vector<SourceBlock> fixedValues;
    std::vector<SourceTypedModule> typedModules;
    std::map<std::string, std::size_t, std::less<>> typedModuleIndices;
};

SourceModel lowerModel(std::string_view source, std::string_view layout, const core::syntax::SyntaxTree& tree,
                       core::LsystemBuildPlan& plan, ModuleNames names);

} // namespace cpp::detail
} // namespace lpy
