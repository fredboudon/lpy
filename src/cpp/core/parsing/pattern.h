// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lstring.h"
#include "../moduleclass.h"

LPY_BEGIN_NAMESPACE
namespace core::syntax {

struct PatternTerm;

struct PatternNode {
    SourceSpan source;
    std::vector<PatternTerm> terms;
};

struct AlternativeNode {
    std::vector<PatternNode> choices;
};

struct RepetitionNode {
    PatternNode pattern;
    std::optional<SourceSpan> minimum;
    std::optional<SourceSpan> maximum;
};

using PatternExpression = std::variant<std::monostate, AlternativeNode, RepetitionNode>;

struct PatternTerm {
    LstringModule module;
    PatternExpression expression;
};

using ResolvePatternOperator = std::function<ModuleKind(SourceSpan)>;

// The resolver and the host lexer apply recursively to each operand.
class LPY_API PatternParser {
public:
    PatternParser(std::string_view source, std::string_view layout, LstringOptions options,
                  ModuleResolver resolve, ResolvePatternOperator classify, LstringComment comment = {});

    PatternNode parse(SourceSpan span) const;
    PatternExpression expression(ModuleKind kind, const LstringArguments& arguments, std::size_t line) const;

private:
    PatternNode parse(SourceSpan span, const LstringOptions& options) const;

    std::string_view source_;
    std::string_view layout_;
    LstringOptions options_;
    ModuleResolver resolve_;
    ResolvePatternOperator classify_;
    LstringComment comment_;
};

} // namespace core::syntax
LPY_END_NAMESPACE
