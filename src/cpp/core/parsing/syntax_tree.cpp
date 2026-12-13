// SPDX-License-Identifier: GPL-2.0-or-later
#include "syntax_tree.h"
#include "model_language.h"
#include "legacy_syntax.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace lpy::core::syntax {

std::string readSourceFile(const std::string& filename)
{
    std::ifstream input(std::filesystem::u8path(filename));
    if (!input) throw std::runtime_error("cannot open file");
    std::ostringstream buffer;
    buffer << input.rdbuf();
    if (input.bad()) throw std::runtime_error("cannot read file");
    return buffer.str();
}

SourceDocument parseDocument(std::string source, LayoutScanner scanLayout, ParseOptions options)
{
    auto layout = scanLayout(source);
    auto tree = Parser(source, layout).parse(options);
    return {std::move(source), std::move(layout), std::move(tree)};
}

namespace {

std::optional<RuleSection> ruleSection(Directive kind)
{
    switch (kind) {
    case Directive::Production: return RuleSection::Production;
    case Directive::Decomposition: return RuleSection::Decomposition;
    case Directive::Interpretation:
    case Directive::Homomorphism: return RuleSection::Interpretation;
    default: return {};
    }
}

std::optional<NumericSetting> numericSetting(Directive kind, std::optional<RuleSection> section)
{
    if (kind == Directive::DerivationLength && (!section || section == RuleSection::Production))
        return NumericSetting::DerivationLength;
    if (kind == Directive::MaximumDepth) {
        if (section == RuleSection::Decomposition) return NumericSetting::DecompositionDepth;
        if (section == RuleSection::Interpretation) return NumericSetting::InterpretationDepth;
    }
    return {};
}

std::size_t unwrappedOperandEnd(std::string_view layout, std::size_t begin, char terminator = 0)
{
    std::size_t parentheses = 0;
    for (auto pos = begin; pos < layout.size(); ++pos) {
        const auto ch = layout[pos];
        if (ch == '(') ++parentheses;
        else if (ch == ')' && parentheses) --parentheses;
        else if (!parentheses && (ch == '\n' || (terminator && ch == terminator))) return pos;
    }
    return layout.size();
}

std::size_t embeddedOperandEnd(std::string_view layout, std::size_t position, char terminator)
{
    std::string_view keyword;
    if (const auto command = productionCommandAt(layout, position)) {
        keyword = productionKeyword(*command);
    } else if (layout[position] == 'I') {
        for (const auto side : {ContextSide::Left, ContextSide::Right}) {
            keyword = matchKeyword(layout, position, contextQueryKeyword(side));
            if (!keyword.empty()) break;
        }
    }
    if (keyword.empty()) return position;
    const auto start = skipHorizontalSpace(layout, position + keyword.size(), layout.size());
    if (start == layout.size()) return start;
    if (layout[start] != '(') return unwrappedOperandEnd(layout, start, terminator);
    const auto close = readModuleArguments(layout, start).close;
    return close < layout.size() ? close + 1 : close;
}

void appendFragment(SyntaxTree& tree, SourceSpan source, bool trivia)
{
    if (!tree.nodes.empty()) {
        auto* previous = std::get_if<HostCodeNode>(&tree.nodes.back());
        if (previous && previous->trivia == trivia && previous->source.end == source.begin) {
            previous->source.end = source.end;
            return;
        }
    }
    tree.nodes.emplace_back(HostCodeNode{source, trivia});
}

std::optional<ProductionNode> productionNode(std::string_view layout, std::size_t start, std::size_t line,
                                             const HostPolicy& policy, CodeScope scope, bool explicitSuccessor = false)
{
    const char terminator = explicitSuccessor ? 0 : policy.terminator;
    const bool staticArrow = layout.substr(start, 9) == "-static->";
    const bool successor = !terminator && scope == CodeScope::Rule &&
                           (layout.substr(start, 3) == "-->" || staticArrow);
    auto command = successor ? std::optional{ProductionCommand::Produce} : productionCommandAt(layout, start);
    if (!command) return std::nullopt;
    const bool expression = *command == ProductionCommand::MakeString;
    if (terminator && !expression) {
        if (scope != CodeScope::Rule) return std::nullopt;
        const auto open = start ? layout.rfind('\n', start - 1) : std::string_view::npos;
        const auto lineStart = open == std::string_view::npos ? 0 : open + 1;
        if (!trim(layout.substr(lineStart, start - lineStart)).empty()) return std::nullopt;
    } else if (!successor && policy.qualified && policy.qualified(layout, start)) {
        return std::nullopt;
    }

    const auto keyword = successor ? (staticArrow ? std::string_view("-static->") : std::string_view("-->"))
                                   : productionKeyword(*command);
    const auto afterKeyword = start + keyword.size();
    const auto first = skipHorizontalSpace(layout, afterKeyword, layout.size());
    const bool wrapped = !successor && first < layout.size() && layout[first] == '(';
    if (terminator && expression && !wrapped) return std::nullopt;
    if (terminator && !wrapped && first == afterKeyword && first < layout.size() &&
        layout[first] != '\n' && layout[first] != terminator) return std::nullopt;

    const auto operandStart = wrapped ? first + 1 : first;
    auto operandEnd = operandStart;
    if (wrapped) {
        operandEnd = readModuleArguments(layout, first).close;
        if (operandEnd == layout.size())
            throw std::runtime_error("missing ')' at the end of " + std::string(keyword));
    } else {
        operandEnd = unwrappedOperandEnd(layout, operandStart, terminator);
    }

    auto end = wrapped ? operandEnd + 1 : operandEnd;
    if (terminator && !expression) {
        const auto lineLimit = lineEnd(layout, end);
        const auto next = skipHorizontalSpace(layout, end, lineLimit);
        const auto last = layout.substr(operandStart, operandEnd - operandStart).find_last_not_of(" \t\r\n");
        operandEnd = last == std::string_view::npos ? operandStart : operandStart + last + 1;
        if (next < lineLimit && layout[next] == terminator) end = next + 1;
        else if (!wrapped) end = last == std::string_view::npos ? afterKeyword : operandEnd;
        const auto trailing = skipHorizontalSpace(layout, end, lineLimit);
        if (trailing != lineLimit && (!policy.comment || layout[trailing] != policy.comment))
            throw std::runtime_error("expected end of line after " + std::string(keyword));
    }
    return ProductionNode{{start, end, line}, {operandStart, operandEnd, line}, *command, successor, wrapped};
}

std::optional<ContextQueryNode> contextQueryNode(std::string_view source, std::string_view layout,
                                                std::size_t start, std::size_t line)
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
    const auto args = readModuleArguments(layout, open);
    if (args.close == layout.size())
        throw std::runtime_error("missing ')' at the end of " + std::string(word));
    // Scan the capture expression from the right. Commas and unmatched
    // axial brackets are valid modules on the pattern side.
    auto split = args.close;
    unsigned depth = 0;
    for (auto pos = args.close; pos > open + 1;) {
        const auto ch = layout[--pos];
        if (ch == ')' || ch == ']' || ch == '}') ++depth;
        else if (ch == '(' || ch == '[' || ch == '{') {
            if (depth) --depth;
        } else if (ch == ',' && !depth) {
            split = pos;
            break;
        }
    }
    ContextQueryNode query{{start, args.close + 1, line}, {open + 1, split, line}, {}, side};
    if (split != args.close) {
        const auto captures = trim(source.substr(split + 1, args.close - split - 1));
        if (!captures.empty()) {
            const auto begin = static_cast<std::size_t>(captures.data() - source.data());
            const auto captureLine = line + std::count(layout.begin() + start, layout.begin() + begin, '\n');
            query.captures = SourceSpan{begin, begin + captures.size(), captureLine};
        }
    }
    return query;
}

} // namespace

ModuleNode Parser::moduleDeclaration(SourceSpan input, std::size_t argumentsBegin,
                                     bool allowVariadicParameters, char delimiter) const
{
    return moduleDeclaration(input, argumentsBegin, allowVariadicParameters, delimiter, nullptr, '#', legacy::quotedAttributeEnd);
}

ModuleNode Parser::moduleDeclaration(SourceSpan input, std::size_t argumentsBegin, bool allowVariadicParameters,
                                     char delimiter, ModuleParameterParser parseParameters, char comment,
                                     ModuleStringScanner scanString) const
{
    const auto length = input.end - argumentsBegin;
    auto declarations = parseModuleDeclarations(source_.substr(argumentsBegin, length),
                                                 layout_.substr(argumentsBegin, length), delimiter,
                                                 allowVariadicParameters, parseParameters, comment);
    const auto metadataStart = argumentsBegin + declarations.end;
    const auto remaining = input.end - metadataStart;
    auto parsed = parseModuleMetadata(source_.substr(metadataStart, remaining),
                                      layout_.substr(metadataStart, remaining), delimiter, comment, scanString);
    return {{input.begin, metadataStart + parsed.end, input.line},
            std::move(declarations.modules), std::move(parsed.metadata)};
}

CodeBody Parser::code(SourceSpan span, HostSyntax host, CodeScope scope) const
{
    return code(span, legacy::policyFor(host), scope);
}

CodeBody Parser::code(SourceSpan span, const HostPolicy& policy, CodeScope scope) const
{
    CodeBody body{span, {}};
    const auto source = source_.substr(0, span.end);
    const auto layout = layout_.substr(0, span.end);
    auto copied = span.begin;
    auto copiedLine = span.line;
    auto scanned = span.begin;
    auto line = span.line;
    const auto appendHost = [&](std::size_t end) {
        if (end > copied) body.nodes.emplace_back(HostCodeNode{{copied, end, copiedLine}});
    };
    for (auto pos = layout.find_first_of("Imnp-", copied); pos != std::string_view::npos;
         pos = layout.find_first_of("Imnp-", pos + 1)) {
        if (layout[pos] == 'I' && policy.qualified && policy.qualified(layout, pos))
            continue;
        // The layout keeps the comment marker for file parsing, but its contents are masked.
        line += std::count(layout.begin() + scanned, layout.begin() + pos, '\n');
        scanned = pos;
        std::optional<CodeNode> node;
        try {
            if (layout[pos] == 'I') {
                if (auto query = contextQueryNode(source, layout, pos, line)) node = std::move(*query);
            } else if (auto production = productionNode(layout, pos, line, policy, scope)) {
                node = std::move(*production);
            }
        } catch (const std::runtime_error& error) {
            throw ParseError(error.what(), line);
        }
        if (!node) continue;
        const auto end = std::visit([](const auto& value) { return value.source.end; }, *node);
        appendHost(pos);
        body.nodes.push_back(std::move(*node));
        line += std::count(layout.begin() + pos, layout.begin() + end, '\n');
        copiedLine = line;
        copied = end;
        scanned = end;
        pos = end - 1;
    }
    appendHost(span.end);
    return body;
}

RulePatternSpans Parser::rulePatterns(SourceSpan header) const
{
    const auto layout = layout_.substr(0, header.end);
    auto begin = header.begin;
    const auto span = [&](std::size_t end) {
        const auto first = std::min(layout.find_first_not_of(" \t\r\n", begin), end);
        const auto last = first == end ? end : layout.find_last_not_of(" \t\r\n", end - 1) + 1;
        const auto line = header.line + std::count(layout.begin() + header.begin, layout.begin() + first, '\n');
        return SourceSpan{first, last, line};
    };
    const auto fail = [&](const char* reason) {
        throw ParseError(std::string("Ill-formed Rule Header : ") + reason + " : " +
                         std::string(header.text(source_)), header.line);
    };
    struct RuleHeader {
        std::optional<SourceSpan> predecessor, leftContext, newLeftContext, rightContext, newRightContext;
    };
    struct Production {
        std::initializer_list<std::string_view> separators;
        std::initializer_list<std::optional<SourceSpan> RuleHeader::*> fields;
    };
    static const Production productions[] = {
#include "../../rule_header_productions.inc"
    };
    std::vector<std::string_view> separators;
    std::vector<SourceSpan> patterns;
    for (auto pos = begin; pos < layout.size(); ++pos) {
        const auto ch = layout[pos];
        // Brackets outside arguments are axial modules and can appear on one side of a separator.
        if (ch == '(') {
            const auto close = readModuleArguments(layout, pos).close;
            if (close == layout.size()) fail("Unclosed module arguments");
            pos = close;
            continue;
        }
        if (ch != '<' && ch != '>') continue;
        const bool doubled = pos + 1 < layout.size() && layout[pos + 1] == ch;
        patterns.push_back(span(pos));
        separators.push_back(layout.substr(pos, doubled ? 2 : 1));
        pos += doubled;
        begin = pos + 1;
    }
    patterns.push_back(span(header.end));
    for (const auto& production : productions) {
        if (!std::equal(separators.begin(), separators.end(),
                        production.separators.begin(), production.separators.end())) continue;
        RuleHeader fields;
        auto pattern = patterns.begin();
        for (auto field : production.fields) {
            if (pattern->begin != pattern->end) fields.*field = *pattern;
            ++pattern;
        }
        if (!fields.predecessor) fail("No Predecessor found");
        return {*fields.predecessor, fields.leftContext, fields.newLeftContext, fields.rightContext, fields.newRightContext};
    }
    const auto contains = [&](std::string_view token) {
        return std::find(separators.begin(), separators.end(), token) != separators.end();
    };
    if (contains("<<") && contains(">>")) fail("New left and right contexts found");
    fail(separators.back().front() == '<' ? "Unexpected left context" : "Unexpected right context");
    return {};
}

RuleNode Parser::rule(std::size_t start, std::size_t line, HostSyntax host) const
{
    return rule(start, line, legacy::policyFor(host));
}

RuleNode Parser::rule(std::size_t start, std::size_t line, const HostPolicy& policy) const
{
    const auto remaining = layout_.substr(start);
    auto extent = policy.ruleExtent ? policy.ruleExtent(remaining) : readRule(remaining);
    if (!extent.length || extent.length > remaining.size())
        throw ParseError("Invalid rule extent", line);
    const auto end = start + extent.length;
    const auto firstLineEnd = std::min(lineEnd(layout_, start), end);
    const auto header = splitRule(remaining.substr(0, policy.inlineRules ? extent.length : firstLineEnd - start));
    const SourceSpan head{start, start + header.end, line};
    auto bodyStart = start + (header.kind == RuleBody::Successor ? header.end : header.body);
    auto bodyLine = line + std::count(layout_.begin() + start, layout_.begin() + bodyStart, '\n');
    if (!policy.inlineRules && header.kind == RuleBody::Code && firstLineEnd < end) {
        bodyStart = firstLineEnd + 1;
        bodyLine = line + 1;
    }
    const SourceSpan bodySpan{bodyStart, end, bodyLine};
    CodeBody body;
    if (header.kind == RuleBody::Successor && (!policy.inlineRules || policy.terminator)) {
        body = {bodySpan, {*productionNode(layout_.substr(0, end), bodyStart, bodyLine, policy, CodeScope::Rule, true)}};
    } else {
        body = code(bodySpan, policy, CodeScope::Rule);
    }
    return {{start, end, line}, head, rulePatterns(head),
            {start + header.body, end, line}, header.kind, header.isStatic,
            extent.newlines, std::move(extent.unindentedBlankLines),
            std::move(body), {}, {}};
}

SyntaxTree Parser::parse(ParseOptions options) const
{
    SyntaxTree tree;
    const auto policy = options.policy ? *options.policy : legacy::policyFor(options.host);
    const bool extended = policy.extendedDirectives;
    const auto stripComment = [&](std::string_view text) {
        return policy.comment ? text.substr(0, text.find(policy.comment)) : text;
    };
    const auto limit = options.initialisation.value_or(layout_.size());
    if (limit > layout_.size()) throw std::invalid_argument("Invalid initialisation offset");
    const auto program = layout_.substr(0, limit);
    const Parser main(source_.substr(0, limit), program);
    const Parser moduleParser(main.source_, policy.rawModules ? main.source_ : program);
    std::optional<RuleSection> section;
    std::optional<std::size_t> activeFilter;
    std::size_t filterCount = 0;
    std::optional<std::size_t> activeGroup;
    std::size_t groupCount = 0;
    std::size_t hostDelimiters = 0;
    std::size_t operandEnd = 0;
    bool continued = false;
    std::size_t line = 1;
    try {
        for (std::size_t start = 0; start < limit;) {
            auto end = lineEnd(program, start);
            auto next = end < limit ? end + 1 : end;
            const auto visible = program.substr(start, end - start);
            const bool hostContinuation = hostDelimiters || continued || start < operandEnd;
            if (!hostContinuation && isModelLanguageDirective(visible))
                throw ParseError("%language must appear before the model code", line);
            auto token = hostContinuation ? DirectiveToken{} : readDirective(visible);
            if (extended && token.length < visible.size() && visible[token.length] == '_') token = {};
            const auto tail = visible.substr(token.length);
            const auto beforeComment = stripComment(tail);
            const auto value = trim(beforeComment);
            const bool colon = !value.empty() && value.front() == ':';
            const bool inRules = section.has_value();
            const SourceSpan span{start, next, line};
            const auto nextSection = ruleSection(token.kind);
            const auto setting = numericSetting(token.kind, section);
            const bool filter = (token.kind == Directive::Consider || token.kind == Directive::Ignore) &&
                                (extended || colon || (inRules && (tail.empty() || isIndented(tail))));

            if (filter) {
                const auto method = token.kind == Directive::Consider ? eConsider : eIgnore;
                if (!colon) throw ParseError(method == eConsider ? "Cannot find ':' after consider"
                                                               : "Cannot find ':' after ignore", line);
                const auto modules = trim(value.substr(1));
                const auto begin = static_cast<std::size_t>(modules.data() - program.data());
                tree.nodes.emplace_back(FilterNode{span, method, {begin, begin + modules.size(), line}});
                activeFilter = modules.empty() ? std::nullopt : std::optional{filterCount};
                ++filterCount;
            } else if (inRules && token.kind == Directive::Group) {
                // The final colon is outside the host expression, which can itself contain colons.
                const auto separator = !value.empty() && value.back() == ':' ? value.size() - 1
                                     : extended ? value.find(':') : std::string_view::npos;
                if (separator == std::string_view::npos || separator == 0)
                    throw ParseError("Cannot find value and ':' after group", line);
                const auto expressionEnd = static_cast<std::size_t>(value.data() - program.data()) + separator;
                const auto expression = trim(source_.substr(start + token.length, expressionEnd - start - token.length));
                const auto begin = static_cast<std::size_t>(expression.data() - source_.data());
                tree.nodes.emplace_back(GroupNode{span, {begin, begin + expression.size(), line}});
                activeGroup = groupCount++;
            } else if (inRules && token.kind == Directive::EndGroup &&
                       (extended || value.empty() || value == ":")) {
                tree.nodes.emplace_back(EndGroupNode{span});
                activeGroup.reset();
            } else if (nextSection && (value == ":" ||
                       (extended && (inRules || *nextSection == RuleSection::Production)))) {
                tree.nodes.emplace_back(SectionNode{span, *nextSection, colon});
                section = nextSection;
            } else if (setting && (extended || colon || (inRules && (tail.empty() || isIndented(tail))))) {
                const std::string name(numericDirectiveName(*setting));
                if (!colon) throw ParseError("Cannot find ':' after " + name, line);
                // Layout masks strings. Keep the entire expression from the source.
                const auto expressionStart = static_cast<std::size_t>(value.data() - program.data()) + 1;
                const auto expressionEnd = start + token.length + beforeComment.size();
                if (trim(source_.substr(expressionStart, expressionEnd - expressionStart)).empty())
                    throw ParseError("Cannot find value for " + name, line);
                tree.nodes.emplace_back(NumericDirectiveNode{span, *setting, {expressionStart, expressionEnd, line}});
            } else if (!inRules && token.kind == Directive::Module &&
                       (visible.size() == token.length || isIndented(tail))) {
                auto declaration = moduleParser.moduleDeclaration({start, extended ? limit : end, line},
                    start + token.length, options.allowVariadicParameters, '\n', options.moduleParameterParser,
                    policy.moduleComment ? policy.moduleComment : policy.comment, policy.moduleString);
                if (extended) {
                    end = lineEnd(program, declaration.source.end);
                    next = end < limit ? end + 1 : end;
                }
                declaration.source.end = next;
                tree.nodes.emplace_back(std::move(declaration));
            } else if (!inRules && token.kind == Directive::Axiom && (extended || colon)) {
                const auto separator = beforeComment.find(':');
                const bool hasColon = separator != std::string_view::npos;
                auto argument = start + token.length + (hasColon ? separator + 1 : 0);
                auto argumentEnd = end;
                bool block = false;
                if (extended && hasColon) {
                    end = unwrappedOperandEnd(program, argument);
                    next = end < limit ? end + 1 : end;
                    argumentEnd = end;
                    const auto axiom = program.substr(argument, end - argument);
                    block = trim(stripComment(axiom)).empty() && isIndented(program.substr(next));
                } else if (!extended) {
                    const auto axiom = trim(value.substr(1));
                    argument = static_cast<std::size_t>(axiom.data() - program.data());
                    argumentEnd = argument + axiom.size();
                }
                tree.nodes.emplace_back(DirectiveNode{{start, next, line}, token.kind,
                                                      {argument, argumentEnd, line}, block, hasColon});
            } else if (token.kind == Directive::EndLsystem && (extended || value.empty())) {
                if (extended && !inRules) throw ParseError("endlsystem found before production statement.", line);
                const auto separator = beforeComment.find(':');
                const bool hasColon = separator != std::string_view::npos;
                const auto argument = extended ? start + token.length + (hasColon ? separator + 1 : 0) : end;
                tree.nodes.emplace_back(DirectiveNode{span, token.kind, {argument, end, line}, false, !extended || hasColon});
                section.reset();
            } else if (extended && !inRules &&
                       (token.kind == Directive::Undeclare || token.kind == Directive::LpyImport)) {
                tree.nodes.emplace_back(DirectiveNode{span, token.kind, {start + token.length, end, line},
                                                      false, beforeComment.find(':') != std::string_view::npos});
            } else if (inRules && !matchKeyword(visible, 0, policy.declaration).empty()) {
                tree.nodes.emplace_back(DirectiveNode{span, Directive::None, {end, end, line}});
                section.reset();
            } else if (!inRules) {
                appendFragment(tree, span, false);
                for (auto pos = std::max(start, operandEnd); pos < end;) {
                    const char ch = program[pos];
                    if (policy.comment && ch == policy.comment) break;
                    if (policy.skipEmbeddedOperands && (ch == 'm' || ch == 'n' || ch == 'p' || ch == 'I')) {
                        // L-string brackets belong to the operand, even when it emits only one side of a branch.
                        operandEnd = embeddedOperandEnd(program, pos, policy.terminator);
                        if (operandEnd > pos) {
                            pos = operandEnd;
                            continue;
                        }
                    }
                    if (policy.openers.find(ch) != std::string_view::npos) ++hostDelimiters;
                    else if (hostDelimiters && policy.closers.find(ch) != std::string_view::npos)
                        --hostDelimiters;
                    ++pos;
                }
                continued = policy.continuation && !value.empty() && value.back() == policy.continuation;
            } else if (trim(visible).empty() || (policy.comment && visible.front() == policy.comment)) {
                appendFragment(tree, span, true);
            } else {
                if (isIndented(visible)) throw std::runtime_error("unexpected indentation before rule");
                auto node = main.rule(start, line, policy);
                node.filter = activeFilter;
                node.group = activeGroup;
                node.section = *section;
                start = node.source.end;
                line += node.newlines;
                tree.nodes.emplace_back(std::move(node));
                continue;
            }
            line += std::count(program.begin() + start, program.begin() + next, '\n');
            start = next;
        }
    } catch (const ParseError&) {
        throw;
    } catch (const std::invalid_argument& error) {
        throw ParseError(error.what(), line, true);
    } catch (const std::runtime_error& error) {
        throw ParseError(error.what(), line);
    }
    if (options.initialisation)
        tree.nodes.emplace_back(InitialisationNode{{limit, source_.size(), line}});
    return tree;
}

} // namespace core::syntax
