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

enum class CaptureKind { Named, Ignored, PositionalPack, KeywordPack };

struct ConstraintNode {
    SourceSpan expression;
};

struct CaptureNode {
    SourceSpan name;
    CaptureKind kind;
    std::optional<ConstraintNode> constraint;
};

struct FixedValueNode {
    SourceSpan expression;
};

struct ModuleCaptureNode {
    CaptureNode variable;
    SourceSpan target;
};

struct IteratorCaptureNode {
    CaptureNode variable;
};

using PatternExpression = std::variant<std::monostate, AlternativeNode, RepetitionNode,
                                       ModuleCaptureNode, IteratorCaptureNode>;

using PatternArgumentNode = std::variant<CaptureNode, FixedValueNode>;

struct PatternArgumentOptions {
    bool underscoreIgnored = false;
    bool implicitConstraint = false;
};

LPY_API PatternArgumentNode parsePatternArgument(std::string_view layout, SourceSpan span,
                                                  PatternArgumentOptions options = {});

struct PatternTerm {
    LstringModule module;
    PatternExpression expression;
    std::vector<PatternArgumentNode> arguments;
};

using ResolvePatternOperator = std::function<ModuleKind(SourceSpan)>;

// The resolver and the host lexer apply recursively to each operand.
class LPY_API PatternParser {
public:
    PatternParser(std::string_view source, std::string_view layout, LstringOptions options,
                  ModuleResolver resolve, ResolvePatternOperator classify,
                  PatternArgumentOptions arguments = {}, LstringComment comment = {});

    PatternNode parse(SourceSpan span) const;
    PatternExpression expression(ModuleKind kind, const LstringArguments& arguments, std::size_t line) const;
    ModuleCaptureNode moduleCapture(ModuleCaptureOperands operands) const;
    std::vector<PatternArgumentNode> arguments(const LstringArguments& raw) const;

private:
    PatternNode parse(SourceSpan span, const LstringOptions& options) const;

    std::string_view source_;
    std::string_view layout_;
    LstringOptions options_;
    ModuleResolver resolve_;
    ResolvePatternOperator classify_;
    PatternArgumentOptions arguments_;
    LstringComment comment_;
};

} // namespace core::syntax
LPY_END_NAMESPACE
