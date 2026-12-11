// SPDX-License-Identifier: GPL-2.0-or-later
#include "syntax_tree.h"
#include "model_language.h"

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

bool isPythonDirective(Directive kind, bool inRules)
{
    switch (kind) {
    case Directive::EndLsystem:
        return true;
    case Directive::Axiom:
    case Directive::Undeclare:
    case Directive::LpyImport:
        return !inRules;
    default:
        return false;
    }
}

std::size_t axiomEnd(std::string_view layout, std::size_t begin)
{
    std::size_t parentheses = 0;
    for (auto pos = begin; pos < layout.size(); ++pos) {
        const auto ch = layout[pos];
        if (ch == '(') ++parentheses;
        else if (ch == ')' && parentheses) --parentheses;
        else if (ch == '\n' && !parentheses) return pos;
    }
    return layout.size();
}

std::size_t pythonLpyOperandEnd(std::string_view layout, std::size_t position)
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
    if (layout[start] != '(') return axiomEnd(layout, start);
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

bool isUnqualified(std::string_view layout, std::size_t position)
{
    while (position && (layout[position - 1] == ' ' || layout[position - 1] == '\t')) --position;
    if (position && layout[position - 1] == '.') return false;
    return position < 2 || (layout.substr(position - 2, 2) != "::" && layout.substr(position - 2, 2) != "->");
}

std::optional<ProductionNode> productionNode(std::string_view layout, std::size_t start, std::size_t line,
                                             HostSyntax host, CodeScope scope, bool explicitSuccessor = false)
{
    const bool semicolon = host == HostSyntax::Braced && !explicitSuccessor;
    const bool staticArrow = layout.substr(start, 9) == "-static->";
    const bool successor = !semicolon && scope == CodeScope::Rule &&
                           (layout.substr(start, 3) == "-->" || staticArrow);
    auto command = successor ? std::optional{ProductionCommand::Produce} : productionCommandAt(layout, start);
    if (!command) return std::nullopt;
    const bool expression = *command == ProductionCommand::MakeString;
    if (semicolon && !expression) {
        if (scope != CodeScope::Rule) return std::nullopt;
        const auto open = start ? layout.rfind('\n', start - 1) : std::string_view::npos;
        const auto lineStart = open == std::string_view::npos ? 0 : open + 1;
        if (!trim(layout.substr(lineStart, start - lineStart)).empty()) return std::nullopt;
    } else if (semicolon && !isUnqualified(layout, start)) {
        return std::nullopt;
    }

    const auto keyword = successor ? (staticArrow ? std::string_view("-static->") : std::string_view("-->"))
                                   : productionKeyword(*command);
    const auto afterKeyword = start + keyword.size();
    const auto first = skipHorizontalSpace(layout, afterKeyword, layout.size());
    const bool wrapped = !successor && first < layout.size() && layout[first] == '(';
    if (semicolon && expression && !wrapped) return std::nullopt;
    if (semicolon && !wrapped && first == afterKeyword && first < layout.size() &&
        layout[first] != '\n' && layout[first] != ';') return std::nullopt;

    const auto operandStart = wrapped ? first + 1 : first;
    auto operandEnd = operandStart;
    if (wrapped) {
        operandEnd = readModuleArguments(layout, first).close;
        if (operandEnd == layout.size())
            throw std::runtime_error("missing ')' at the end of " + std::string(keyword));
    } else {
        std::size_t depth = 0;
        for (; operandEnd < layout.size(); ++operandEnd) {
            const auto ch = layout[operandEnd];
            if (!depth && (ch == '\n' || (semicolon && ch == ';'))) break;
            if (ch == '(') ++depth;
            else if (ch == ')' && depth) --depth;
        }
    }

    auto end = wrapped ? operandEnd + 1 : operandEnd;
    if (semicolon && !expression) {
        const auto lineLimit = lineEnd(layout, end);
        const auto next = skipHorizontalSpace(layout, end, lineLimit);
        const auto last = layout.substr(operandStart, operandEnd - operandStart).find_last_not_of(" \t\r\n");
        operandEnd = last == std::string_view::npos ? operandStart : operandStart + last + 1;
        if (next < lineLimit && layout[next] == ';') end = next + 1;
        else if (!wrapped) end = last == std::string_view::npos ? afterKeyword : operandEnd;
        if (skipHorizontalSpace(layout, end, lineLimit) != lineLimit)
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
    const auto split = std::min(args.close, args.lastTopLevelComma);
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
    return moduleDeclaration(input, argumentsBegin, allowVariadicParameters, delimiter, nullptr);
}

ModuleNode Parser::moduleDeclaration(SourceSpan input, std::size_t argumentsBegin, bool allowVariadicParameters,
                                     char delimiter, ModuleParameterParser parseParameters) const
{
    const auto length = input.end - argumentsBegin;
    auto declarations = parseModuleDeclarations(source_.substr(argumentsBegin, length),
                                                 layout_.substr(argumentsBegin, length), delimiter,
                                                 allowVariadicParameters, parseParameters);
    const auto metadataStart = argumentsBegin + declarations.end;
    const auto remaining = input.end - metadataStart;
    auto parsed = parseModuleMetadata(source_.substr(metadataStart, remaining),
                                      layout_.substr(metadataStart, remaining), delimiter);
    return {{input.begin, metadataStart + parsed.end, input.line},
            std::move(declarations.modules), std::move(parsed.metadata)};
}

CodeBody Parser::code(SourceSpan span, HostSyntax host, CodeScope scope) const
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
        if (host == HostSyntax::Braced && layout[pos] == 'I' && !isUnqualified(layout, pos))
            continue;
        // The layout keeps the comment marker for file parsing, but its contents are masked.
        line += std::count(layout.begin() + scanned, layout.begin() + pos, '\n');
        scanned = pos;
        std::optional<CodeNode> node;
        try {
            if (layout[pos] == 'I') {
                if (auto query = contextQueryNode(source, layout, pos, line)) node = std::move(*query);
            } else if (auto production = productionNode(layout, pos, line, host, scope)) {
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
    RulePatternSpans result{};
    std::optional<SourceSpan> predecessor;
    bool afterNewRight = false;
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
        const auto part = span(pos);
        if (ch == '<') {
            auto& context = doubled ? result.newLeft : result.left;
            if (predecessor || context) fail("Unexpected left context");
            if (part.begin != part.end) context = part;
        } else if (afterNewRight && !doubled) {
            if (part.begin != part.end) result.newRight = part;
            afterNewRight = false;
        } else {
            if (predecessor) fail("Unexpected right context");
            if (part.begin == part.end) fail("No Predecessor found");
            predecessor = part;
            afterNewRight = doubled;
        }
        pos += doubled;
        begin = pos + 1;
    }

    const auto tail = span(header.end);
    if (!predecessor) {
        if (tail.begin == tail.end) fail("No Predecessor found");
        predecessor = tail;
    } else if (tail.begin != tail.end) {
        (afterNewRight ? result.newRight : result.right) = tail;
    }
    if (result.newLeft && result.newRight) fail("New left and right contexts found");
    result.predecessor = *predecessor;
    return result;
}

RuleNode Parser::rule(std::size_t start, std::size_t line, HostSyntax host) const
{
    auto extent = readRule(layout_.substr(start));
    const auto firstLineEnd = lineEnd(layout_, start);
    const auto end = start + extent.length;
    const auto header = splitRule(layout_.substr(start, (host == HostSyntax::Braced ? firstLineEnd : end) - start));
    const SourceSpan head{start, start + header.end, line};
    auto bodyStart = start + (header.kind == RuleBody::Successor ? header.end : header.body);
    auto bodyLine = line + std::count(layout_.begin() + start, layout_.begin() + bodyStart, '\n');
    if (host == HostSyntax::Braced && header.kind == RuleBody::Code && firstLineEnd < end) {
        bodyStart = firstLineEnd + 1;
        bodyLine = line + 1;
    }
    const SourceSpan bodySpan{bodyStart, end, bodyLine};
    CodeBody body;
    if (host == HostSyntax::Braced && header.kind == RuleBody::Successor) {
        body = {bodySpan, {*productionNode(layout_.substr(0, end), bodyStart, bodyLine, host, CodeScope::Rule, true)}};
    } else {
        body = code(bodySpan, host, CodeScope::Rule);
    }
    return {{start, end, line}, head, rulePatterns(head),
            {start + header.body, end, line}, header.kind, header.isStatic,
            extent.newlines, std::move(extent.unindentedBlankLines),
            std::move(body), {}, {}};
}

SyntaxTree Parser::parse(ParseOptions options) const
{
    SyntaxTree tree;
    const bool indented = options.host == HostSyntax::Indented;
    const auto limit = options.initialisation.value_or(layout_.size());
    if (limit > layout_.size()) throw std::invalid_argument("Invalid initialisation offset");
    const auto program = layout_.substr(0, limit);
    const Parser main(source_.substr(0, limit), program);
    const Parser unmasked(source_.substr(0, limit), source_.substr(0, limit));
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
            if (indented && token.length < visible.size() && visible[token.length] == '_') token = {};
            const auto tail = visible.substr(token.length);
            const auto beforeComment = tail.substr(0, tail.find('#'));
            const auto value = trim(indented ? beforeComment : tail);
            const bool colon = !value.empty() && value.front() == ':';
            const bool inRules = section.has_value();
            const SourceSpan span{start, next, line};
            const auto nextSection = ruleSection(token.kind);
            const auto setting = numericSetting(token.kind, section);
            const bool filter = (token.kind == Directive::Consider || token.kind == Directive::Ignore) &&
                                (indented || colon || (inRules && (tail.empty() || isIndented(tail))));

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
                                     : indented ? value.find(':') : std::string_view::npos;
                if (separator == std::string_view::npos || separator == 0)
                    throw ParseError("Cannot find value and ':' after group", line);
                const auto expressionEnd = static_cast<std::size_t>(value.data() - program.data()) + separator;
                const auto expression = trim(source_.substr(start + token.length, expressionEnd - start - token.length));
                const auto begin = static_cast<std::size_t>(expression.data() - source_.data());
                tree.nodes.emplace_back(GroupNode{span, {begin, begin + expression.size(), line}});
                activeGroup = groupCount++;
            } else if (inRules && token.kind == Directive::EndGroup &&
                       (indented || value.empty() || value == ":")) {
                tree.nodes.emplace_back(EndGroupNode{span});
                activeGroup.reset();
            } else if (nextSection && (value == ":" ||
                       (indented && (inRules || *nextSection == RuleSection::Production)))) {
                tree.nodes.emplace_back(SectionNode{span, *nextSection, colon});
                section = nextSection;
            } else if (setting && (indented || colon || (inRules && (tail.empty() || isIndented(tail))))) {
                const std::string name(numericDirectiveName(*setting));
                if (!colon) throw ParseError("Cannot find ':' after " + name, line);
                // Layout masks strings. Keep the entire expression from the source.
                const auto expressionStart = static_cast<std::size_t>(value.data() - program.data()) + 1;
                const auto expressionEnd = indented ? start + token.length + beforeComment.size() : end;
                if (trim(source_.substr(expressionStart, expressionEnd - expressionStart)).empty())
                    throw ParseError("Cannot find value for " + name, line);
                tree.nodes.emplace_back(NumericDirectiveNode{span, *setting, {expressionStart, expressionEnd, line}});
            } else if (!inRules && token.kind == Directive::Module &&
                (visible.size() == token.length || isIndented(tail))) {
                const auto& moduleParser = indented ? unmasked : main;
                auto declaration = moduleParser.moduleDeclaration({start, indented ? limit : end, line},
                                                                   start + token.length, options.allowVariadicParameters,
                                                                   '\n', options.moduleParameterParser);
                if (indented) {
                    end = lineEnd(program, declaration.source.end);
                    next = end < limit ? end + 1 : end;
                }
                declaration.source.end = next;
                tree.nodes.emplace_back(std::move(declaration));
            } else if (indented && isPythonDirective(token.kind, inRules)) {
                auto argument = start + token.length;
                auto argumentEnd = end;
                const auto separator = beforeComment.find(':');
                const bool hasColon = separator != std::string_view::npos;
                bool block = false;
                if (hasColon && token.kind != Directive::Undeclare && token.kind != Directive::LpyImport) {
                    argument += separator + 1;
                }
                if (token.kind == Directive::Axiom && hasColon) {
                    end = axiomEnd(program, argument);
                    next = end < limit ? end + 1 : end;
                    argumentEnd = end;
                    const auto axiom = program.substr(argument, end - argument);
                    block = trim(axiom.substr(0, axiom.find('#'))).empty() && isIndented(program.substr(next));
                }
                tree.nodes.emplace_back(DirectiveNode{{start, next, line}, token.kind,
                                                       {argument, argumentEnd, line}, block, hasColon});
                if (token.kind == Directive::EndLsystem) {
                    if (!inRules) throw ParseError("endlsystem found before production statement.", line);
                    section.reset();
                }
            } else if (!indented && colon && !inRules && token.kind == Directive::Axiom) {
                const auto argument = trim(value.substr(1));
                const auto begin = static_cast<std::size_t>(argument.data() - program.data());
                tree.nodes.emplace_back(DirectiveNode{span, token.kind, {begin, begin + argument.size(), line}});
            } else if (!indented && token.kind == Directive::EndLsystem && value.empty()) {
                tree.nodes.emplace_back(DirectiveNode{span, token.kind, {end, end, line}});
                section.reset();
            } else if (indented && inRules && matchKeyword(visible, 0, "def") == "def") {
                tree.nodes.emplace_back(DirectiveNode{span, Directive::None, {end, end, line}});
                section.reset();
            } else if (!inRules) {
                appendFragment(tree, span, false);
                for (auto pos = std::max(start, operandEnd); pos < end;) {
                    const char ch = program[pos];
                    if (ch == '#' && indented) break;
                    if (indented && (ch == 'm' || ch == 'n' || ch == 'p' || ch == 'I')) {
                        // L-string brackets belong to the operand, even when it emits only one side of a branch.
                        operandEnd = pythonLpyOperandEnd(program, pos);
                        if (operandEnd > pos) {
                            pos = operandEnd;
                            continue;
                        }
                    }
                    if (ch == '{' || (indented && (ch == '(' || ch == '['))) ++hostDelimiters;
                    else if ((ch == '}' || (indented && (ch == ')' || ch == ']'))) && hostDelimiters)
                        --hostDelimiters;
                    ++pos;
                }
                continued = indented && !value.empty() && value.back() == '\\';
            } else if (trim(visible).empty() || (indented && visible.front() == '#')) {
                appendFragment(tree, span, true);
            } else {
                if (isIndented(visible)) throw std::runtime_error("unexpected indentation before rule");
                auto node = main.rule(start, line, options.host);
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
