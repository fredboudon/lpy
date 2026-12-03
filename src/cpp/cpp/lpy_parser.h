// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "matching.h"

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

struct SourceModel {
    ModuleString axiom;
    std::size_t iterations = 1;
    std::vector<SourceBlock> declarations;
    std::vector<SourceRule> rules;
    std::vector<MatchingEngine::PatternString> queries;
};

SourceModel readModel(const std::string& filename);

} // namespace cpp::detail
LPY_END_NAMESPACE
