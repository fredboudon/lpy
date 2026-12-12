// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lpy_parser.h"
#include "../global.h"
#include <variant>

namespace lpy::core::syntax {

// Half-open byte offsets into the original source, with a one-based line number.
struct SourceSpan {
    std::size_t begin;
    std::size_t end;
    std::size_t line;

    std::string_view text(std::string_view source) const { return source.substr(begin, end - begin); }
};

struct HostCodeNode {
    SourceSpan source;
    bool trivia = false;
};

struct ProductionNode {
    SourceSpan source;
    SourceSpan operand;
    ProductionCommand command;
    bool successor = false;
    bool wrapped = false;
};

struct ContextQueryNode {
    SourceSpan source;
    SourceSpan pattern;
    std::optional<SourceSpan> captures;
    ContextSide side;
};

using CodeNode = std::variant<HostCodeNode, ProductionNode, ContextQueryNode>;

struct CodeBody {
    SourceSpan source;
    std::vector<CodeNode> nodes;
};

struct DirectiveNode {
    SourceSpan source;
    Directive kind;
    SourceSpan argument;
    bool block = false;
    bool hasColon = true;
};

enum class RuleSection { Production, Decomposition, Interpretation };

struct SectionNode {
    SourceSpan source;
    RuleSection kind;
    bool hasColon;
};

enum class NumericSetting { DerivationLength, DecompositionDepth, InterpretationDepth };

constexpr std::string_view numericDirectiveName(NumericSetting setting)
{
    return setting == NumericSetting::DerivationLength ? "derivation length" : "maximum depth";
}

struct NumericDirectiveNode {
    SourceSpan source;
    NumericSetting setting;
    SourceSpan expression;
};

struct ModuleNode {
    SourceSpan source;
    std::vector<ModuleDeclaration> declarations;
    ModuleMetadata metadata;
};

struct FilterNode {
    SourceSpan source;
    eConsiderMethod method;
    SourceSpan modules;
};

struct GroupNode {
    SourceSpan source;
    SourceSpan expression;
};

struct EndGroupNode {
    SourceSpan source;
};

struct RulePatternSpans {
    SourceSpan predecessor;
    std::optional<SourceSpan> left;
    std::optional<SourceSpan> newLeft;
    std::optional<SourceSpan> right;
    std::optional<SourceSpan> newRight;
};

struct RuleNode {
    SourceSpan source;
    SourceSpan header;
    RulePatternSpans patterns;
    SourceSpan body;
    RuleBody bodyKind;
    bool isStatic;
    std::size_t newlines;
    std::vector<std::size_t> unindentedBlankLines;
    CodeBody code;
    // Index in the sequence of filter directives, including empty directives.
    std::optional<std::size_t> filter;
    // Index in the sequence of group declarations. No index denotes group zero.
    std::optional<std::size_t> group;
    RuleSection section = RuleSection::Production;
};

struct InitialisationNode {
    SourceSpan source;
};

using SyntaxNode = std::variant<HostCodeNode, DirectiveNode, SectionNode, NumericDirectiveNode, ModuleNode, FilterNode,
                                GroupNode, EndGroupNode, RuleNode, InitialisationNode>;

struct SyntaxTree {
    std::vector<SyntaxNode> nodes;

    template<class Visitor>
    void visit(Visitor&& visitor) const {
        for (const auto& node : nodes) std::visit(visitor, node);
    }
};

enum class HostSyntax { Braced, Indented };
enum class CodeScope { Rule, Host };

// The layout scanner masks strings and comments, preserving offsets and newlines.
// It can leave a single comment marker for directives and L-string boundaries.
struct HostPolicy {
    std::string_view openers;
    std::string_view closers;
    char comment = 0;
    char continuation = 0;
    std::string_view declaration;
    bool skipEmbeddedOperands = false;

    // A nonzero terminator selects line-oriented production statements.
    char terminator = 0;
    bool (*qualified)(std::string_view layout, std::size_t position) = nullptr;
    bool inlineRules = true; // Allow code on the same line as the rule header.
    bool extendedDirectives = false; // Multiline axioms/modules, imports and optional section colons.
    // The default L-system rule consists of its header and indented lines.
    RuleExtent (*ruleExtent)(std::string_view layout) = nullptr;
    // Some syntaxes accept a separate trailing comment on module declarations.
    char moduleComment = 0;
    // Raw declarations preserve tokens that the document scanner masks.
    bool rawModules = false;
    ModuleStringScanner moduleString = nullptr;
};

struct ParseOptions {
    HostSyntax host = HostSyntax::Braced;
    bool allowVariadicParameters = false;
    std::optional<std::size_t> initialisation;
    ModuleParameterParser moduleParameterParser = nullptr;
    // Overrides the legacy host preset when supplied.
    const HostPolicy* policy = nullptr;
};

struct SourceDocument {
    std::string source;
    std::string layout;
    SyntaxTree tree;
};

using LayoutScanner = std::string (*)(std::string_view);

LPY_API std::string readSourceFile(const std::string& filename);
LPY_API SourceDocument parseDocument(std::string source, LayoutScanner scanLayout, ParseOptions options);

struct ParseError : std::runtime_error {
    ParseError(const std::string& message, std::size_t line, bool invalidValue = false)
        : std::runtime_error(message), line(line), invalidValue(invalidValue) {}

    std::size_t line;
    bool invalidValue;
};

// Source and layout have identical offsets. Layout can hide host strings and
// comments. The resulting tree contains offsets, not views into either input.
class LPY_API Parser {
public:
    Parser(std::string_view source, std::string_view layout) : source_(source), layout_(layout) {
        if (source.size() != layout.size()) throw std::invalid_argument("Source and layout lengths differ");
    }

    SyntaxTree parse(ParseOptions options = {}) const;
    ModuleNode moduleDeclaration(SourceSpan input, std::size_t argumentsBegin,
                                 bool allowVariadicParameters = false, char delimiter = '\n') const;
    RuleNode rule(std::size_t start, std::size_t line, HostSyntax host = HostSyntax::Braced) const;
    RuleNode rule(std::size_t start, std::size_t line, const HostPolicy& policy) const;
    RulePatternSpans rulePatterns(SourceSpan header) const;
    CodeBody code(SourceSpan span, HostSyntax host, CodeScope scope) const;
    CodeBody code(SourceSpan span, const HostPolicy& policy, CodeScope scope) const;

private:
    ModuleNode moduleDeclaration(SourceSpan input, std::size_t argumentsBegin,
                                 bool allowVariadicParameters, char delimiter,
                                 ModuleParameterParser parseParameters, char comment,
                                 ModuleStringScanner scanString) const;
    std::string_view source_;
    std::string_view layout_;
};

} // namespace core::syntax
