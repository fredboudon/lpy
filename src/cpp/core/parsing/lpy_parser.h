// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../lpy_config.h"
#include <algorithm>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

LPY_BEGIN_NAMESPACE
namespace core::syntax {

enum class Directive {
    None, Axiom, DerivationLength, MaximumDepth, Production, Decomposition, Interpretation, Homomorphism,
    Group, EndGroup, EndLsystem, Consider, Ignore, Module, Undeclare, LpyImport
};

struct DirectiveToken {
    Directive kind = Directive::None;
    std::size_t length = 0;
};

LPY_API std::string_view matchKeyword(std::string_view source, std::size_t position, std::string_view word);
LPY_API DirectiveToken readDirective(std::string_view source, std::size_t position = 0);
LPY_API std::string_view trim(std::string_view source);
LPY_API bool isIndented(std::string_view line);
LPY_API std::size_t lineEnd(std::string_view source, std::size_t position);

struct ModuleDeclaration {
    std::string name;
    std::vector<std::string> parameters;
    std::optional<std::string> alias;
    bool hasParameterText = false;
};

struct ModuleDeclarations {
    std::vector<ModuleDeclaration> modules;
    std::size_t end;
};

// Begins just after 'module' and stops before metadata, a comment or the line delimiter.
LPY_API ModuleDeclarations parseModuleDeclarations(std::string_view source, char delimiter = '\n',
                                                  bool allowVariadicParameters = false);

struct ModuleMetadata {
    std::optional<std::string> scale;
    std::vector<std::string> bases;
    std::vector<std::string> otherAttributes;
};

struct ParsedModuleMetadata {
    ModuleMetadata metadata;
    std::size_t end;
};

// Begins at ':' when metadata is present. A backend can supply masked host tokens.
LPY_API ParsedModuleMetadata parseModuleMetadata(std::string_view source, std::string_view layout,
                                                 char delimiter = '\n');

struct RuleExtent {
    std::size_t length;
    std::size_t newlines;
    std::vector<std::size_t> unindentedBlankLines;
};

// 'layout' has the same offsets as the source. A backend can mask host-language tokens
// that span lines (e.g. C++ raw strings) before scanning indentation.
LPY_API RuleExtent readRule(std::string_view layout);

enum class RuleBody { Code, Successor };

struct RuleHeader {
    std::size_t end;
    std::size_t body;
    RuleBody kind = RuleBody::Code;
    bool isStatic = false;
};

LPY_API RuleHeader splitRule(std::string_view source);

struct ModuleArguments {
    std::size_t close;
    std::size_t lastComma;
    std::size_t lastTopLevelComma;
};

struct NoToken {
    constexpr std::size_t operator()(std::size_t position) const { return position; }
};

// The backend may supply a lexical scanner or an input with strings and
// comments already masked. Argument expressions stay in the host language.
template<class SkipToken = NoToken>
ModuleArguments readModuleArguments(std::string_view source, std::size_t open, SkipToken skipToken = {})
{
    auto depth = 1u;
    auto lastComma = open + 1;
    auto separator = std::string_view::npos;
    for (auto pos = open + 1; pos < source.size();) {
        const auto next = skipToken(pos);
        if (next != pos) {
            pos = next;
            continue;
        }
        switch (source[pos]) {
        case '(': ++depth; break;
        case ')': if (--depth == 0) return {pos, lastComma, separator}; break;
        case ',':
            lastComma = pos;
            if (depth == 1) separator = pos;
            break;
        }
        ++pos;
    }
    return {source.size(), lastComma, separator};
}

enum class ProductionCommand { Produce, Nproduce, MakeString };
enum class ProductionTerminator { Newline, SemicolonOrNewline };

struct TranslatedCode {
    std::string code;
    std::size_t end;
};

LPY_API std::size_t skipHorizontalSpace(std::string_view source, std::size_t position, std::size_t limit);
LPY_API std::optional<ProductionCommand> productionCommandAt(std::string_view source, std::size_t position);
LPY_API std::string_view productionKeyword(ProductionCommand command);

// readModule advances past one module and returns the data needed by emit.
// skipComment returns its end, or its input offset for ordinary source.
template<class ReadModule, class SkipComment, class Emit>
std::optional<TranslatedCode> translateProduction(
    std::string_view layout, std::size_t start, ProductionTerminator terminator,
    ReadModule readModule, SkipComment skipComment, Emit emit)
{
    const auto command = productionCommandAt(layout, start);
    if (!command) return std::nullopt;
    const auto keyword = productionKeyword(*command);
    const auto afterKeyword = start + keyword.size();
    auto cursor = skipHorizontalSpace(layout, afterKeyword, layout.size());
    const bool wrapped = cursor < layout.size() && layout[cursor] == '(';
    const bool expression = *command == ProductionCommand::MakeString;
    const bool semicolonSyntax = terminator == ProductionTerminator::SemicolonOrNewline;
    if (expression && semicolonSyntax && !wrapped) return std::nullopt;
    const bool semicolon = semicolonSyntax && !expression;
    if (semicolon && !wrapped && cursor == afterKeyword && cursor < layout.size() &&
        layout[cursor] != '\n' && layout[cursor] != ';') return std::nullopt;
    const char delimiter = wrapped ? ')' : '\n';
    const auto firstModule = wrapped ? ++cursor : cursor;
    auto lastModuleEnd = afterKeyword;
    std::vector<std::invoke_result_t<ReadModule, std::size_t&>> modules;
    while (cursor < layout.size() && layout[cursor] != delimiter) {
        const char ch = layout[cursor];
        if (!wrapped && semicolon && ch == ';') break;
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            ++cursor;
            continue;
        }
        const auto next = skipComment(cursor, delimiter);
        if (next != cursor) {
            cursor = next;
            continue;
        }
        modules.push_back(readModule(cursor));
        lastModuleEnd = cursor;
    }

    const auto lines = std::count(layout.begin() + firstModule, layout.begin() + cursor, '\n');
    if (wrapped) {
        if (cursor == layout.size())
            throw std::runtime_error("missing ')' at the end of " + std::string(keyword));
        lastModuleEnd = ++cursor;
    }
    if (semicolon) {
        const auto end = lineEnd(layout, cursor);
        cursor = skipHorizontalSpace(layout, cursor, end);
        if (cursor < end && layout[cursor] == ';') lastModuleEnd = ++cursor;
        if (skipHorizontalSpace(layout, cursor, end) != end)
            throw std::runtime_error("expected end of line after " + std::string(keyword));
    }
    return TranslatedCode{emit(*command, modules, lines), semicolon ? lastModuleEnd : cursor};
}

enum class ContextSide { Left, Right };

struct ContextQuerySyntax {
    ContextSide side;
    std::string_view pattern;
    std::string_view patternLayout;
    std::optional<std::string_view> captures;
};

LPY_API std::string_view contextQueryKeyword(ContextSide side);

template<class SkipToken, class Emit>
std::optional<TranslatedCode> translateContextQuery(std::string_view source, std::string_view layout,
                                                    std::size_t start, SkipToken skipToken, Emit emit)
{
    const auto left = matchKeyword(layout, start, contextQueryKeyword(ContextSide::Left));
    const auto side = left.empty() ? ContextSide::Right : ContextSide::Left;
    const auto word = left.empty() ? matchKeyword(layout, start, contextQueryKeyword(side)) : left;
    if (word.empty() || (start && layout[start - 1] == '_')) return std::nullopt;
    const auto afterKeyword = start + word.size();
    if (afterKeyword < layout.size() && layout[afterKeyword] == '_') return std::nullopt;
    const auto open = skipHorizontalSpace(layout, afterKeyword, layout.size());
    if (open == layout.size() || layout[open] != '(')
        throw std::runtime_error("expected '(' after " + std::string(word));
    const auto args = readModuleArguments(layout, open, skipToken);
    if (args.close == layout.size())
        throw std::runtime_error("missing ')' at the end of " + std::string(word));
    const auto split = std::min(args.close, args.lastTopLevelComma);
    const auto size = split - open - 1;
    ContextQuerySyntax query{side, source.substr(open + 1, size), layout.substr(open + 1, size), {}};
    if (split != args.close) {
        const auto captures = trim(source.substr(split + 1, args.close - split - 1));
        if (!captures.empty()) query.captures = captures;
    }
    auto result = emit(query);
    const auto sourceLines = std::count(layout.begin() + start, layout.begin() + args.close, '\n');
    const auto resultLines = std::count(result.begin(), result.end(), '\n');
    if (resultLines < sourceLines) result.insert(result.size() - 1, sourceLines - resultLines, '\n');
    return TranslatedCode{std::move(result), args.close + 1};
}

} // namespace core::syntax
LPY_END_NAMESPACE
