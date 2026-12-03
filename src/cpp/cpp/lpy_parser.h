// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "matching.h"
#include "../core/lpy_parser.h"

LPY_BEGIN_NAMESPACE
namespace cpp::detail {

struct SourceBlock {
    std::size_t firstLine;
    std::string code;
};

struct SourceRule {
    std::string predecessor;
    std::vector<std::string> captures;
    SourceBlock body;
};

template<class Arg>
struct SourceModule {
    std::string name;
    std::vector<Arg> arguments;
};

struct SourceModuleLine {
    std::size_t line;
    std::vector<core::syntax::ModuleDeclaration> modules;
    core::syntax::ModuleMetadata metadata;
};

struct SourceModel {
    std::vector<SourceModule<double>> axiom;
    std::vector<SourceModuleLine> moduleLines;
    std::size_t iterations = 1;
    std::vector<SourceBlock> declarations;
    std::vector<SourceRule> rules;
    std::vector<std::vector<SourceModule<PatternArgument>>> queries;
};

SourceModel readModel(const std::string& filename);

} // namespace cpp::detail
LPY_END_NAMESPACE
