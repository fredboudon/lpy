// SPDX-License-Identifier: GPL-2.0-or-later
#include "syntax_tree.h"

LPY_BEGIN_NAMESPACE
namespace core::syntax {
namespace {

bool startsRuleSection(Directive kind)
{
    return kind == Directive::Production || kind == Directive::Decomposition ||
           kind == Directive::Interpretation || kind == Directive::Homomorphism;
}

bool isPythonDirective(Directive kind, Directive section)
{
    const bool inRules = section != Directive::None;
    switch (kind) {
    case Directive::Production:
    case Directive::EndLsystem:
    case Directive::Consider:
    case Directive::Ignore:
        return true;
    case Directive::Axiom:
    case Directive::Undeclare:
    case Directive::LpyImport:
        return !inRules;
    case Directive::DerivationLength:
        return !inRules || section == Directive::Production;
    case Directive::Decomposition:
    case Directive::Interpretation:
    case Directive::Homomorphism:
    case Directive::Group:
    case Directive::EndGroup:
        return inRules;
    case Directive::MaximumDepth:
        return inRules && section != Directive::Production;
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

} // namespace

ModuleNode Parser::moduleDeclaration(SourceSpan input, std::size_t argumentsBegin,
                                     bool allowVariadicParameters, char delimiter) const
{
    auto declarations = parseModuleDeclarations(layout_.substr(argumentsBegin, input.end - argumentsBegin),
                                                 delimiter, allowVariadicParameters);
    const auto metadataStart = argumentsBegin + declarations.end;
    const auto remaining = input.end - metadataStart;
    auto parsed = parseModuleMetadata(source_.substr(metadataStart, remaining),
                                      layout_.substr(metadataStart, remaining), delimiter);
    return {{input.begin, metadataStart + parsed.end, input.line},
            std::move(declarations.modules), std::move(parsed.metadata)};
}

RuleNode Parser::rule(std::size_t start, std::size_t line) const
{
    auto extent = readRule(layout_.substr(start));
    const auto firstLineEnd = lineEnd(layout_, start);
    const auto header = splitRule(layout_.substr(start, firstLineEnd - start));
    const auto end = start + extent.length;
    return {{start, end, line}, {start, start + header.end, line},
            {start + header.body, end, line}, header.kind, header.isStatic,
            extent.newlines, std::move(extent.unindentedBlankLines)};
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
    Directive section = Directive::None;
    std::size_t hostDelimiters = 0;
    std::size_t operandEnd = 0;
    bool continued = false;
    std::size_t line = 1;
    try {
        for (std::size_t start = 0; start < limit;) {
            auto end = lineEnd(program, start);
            auto next = end < limit ? end + 1 : end;
            const auto visible = program.substr(start, end - start);
            auto token = hostDelimiters || continued || start < operandEnd ? DirectiveToken{} : readDirective(visible);
            if (indented && token.length < visible.size() && visible[token.length] == '_') token = {};
            const auto tail = visible.substr(token.length);
            const auto beforeComment = tail.substr(0, tail.find('#'));
            const auto value = trim(indented ? beforeComment : tail);
            const bool colon = !value.empty() && value.front() == ':';
            const bool inRules = section != Directive::None;
            const SourceSpan span{start, next, line};

            if (!inRules && token.kind == Directive::Module &&
                (visible.size() == token.length || isIndented(tail))) {
                const auto& moduleParser = indented ? unmasked : main;
                auto declaration = moduleParser.moduleDeclaration({start, indented ? limit : end, line},
                                                                   start + token.length, options.allowVariadicParameters);
                if (indented) {
                    end = lineEnd(program, declaration.source.end);
                    next = end < limit ? end + 1 : end;
                }
                declaration.source.end = next;
                tree.nodes.emplace_back(std::move(declaration));
            } else if (indented && isPythonDirective(token.kind, section)) {
                auto argument = start + token.length;
                auto argumentEnd = end;
                const auto separator = beforeComment.find(':');
                const bool hasColon = separator != std::string_view::npos;
                bool block = false;
                if (token.kind == Directive::Group) {
                    if (hasColon) argumentEnd = argument + separator;
                } else if (hasColon && token.kind != Directive::Undeclare && token.kind != Directive::LpyImport) {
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
                if (startsRuleSection(token.kind)) section = token.kind;
                else if (token.kind == Directive::EndLsystem) section = Directive::None;
            } else if (!indented && colon && ((!inRules && token.kind == Directive::Axiom) ||
                                              token.kind == Directive::DerivationLength)) {
                const auto argument = trim(value.substr(1));
                const auto begin = static_cast<std::size_t>(argument.data() - program.data());
                tree.nodes.emplace_back(DirectiveNode{span, token.kind, {begin, begin + argument.size(), line}});
            } else if (!indented && startsRuleSection(token.kind) && value == ":") {
                tree.nodes.emplace_back(DirectiveNode{span, token.kind, {end, end, line}});
                section = token.kind;
            } else if (!indented && token.kind == Directive::EndLsystem && value.empty()) {
                tree.nodes.emplace_back(DirectiveNode{span, token.kind, {end, end, line}});
                section = Directive::None;
            } else if (indented && inRules && matchKeyword(visible, 0, "def") == "def") {
                tree.nodes.emplace_back(DirectiveNode{span, Directive::None, {end, end, line}});
                section = Directive::None;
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
                auto node = main.rule(start, line);
                start = node.source.end;
                line += node.newlines;
                tree.nodes.emplace_back(std::move(node));
                continue;
            }
            line += std::count(program.begin() + start, program.begin() + next, '\n');
            start = next;
        }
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
LPY_END_NAMESPACE
