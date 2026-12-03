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

SyntaxTree Parser::parse() const
{
    SyntaxTree tree;
    bool inRules = false;
    std::size_t hostBraces = 0;
    std::size_t line = 1;
    try {
        for (std::size_t start = 0; start < layout_.size();) {
            const auto end = lineEnd(layout_, start);
            const auto next = end < layout_.size() ? end + 1 : end;
            const auto visible = layout_.substr(start, end - start);
            const auto token = hostBraces ? DirectiveToken{} : readDirective(visible);
            const auto tail = trim(visible.substr(token.length));
            const bool colon = !tail.empty() && tail.front() == ':';
            const SourceSpan span{start, next, line};

            if (!inRules && token.kind == Directive::Module &&
                (visible.size() == token.length || isIndented(visible.substr(token.length)))) {
                auto declaration = moduleDeclaration({start, end, line}, start + token.length);
                declaration.source.end = next;
                tree.nodes.emplace_back(std::move(declaration));
            } else if (colon && ((!inRules && token.kind == Directive::Axiom) ||
                                  token.kind == Directive::DerivationLength)) {
                const auto argument = trim(tail.substr(1));
                const auto begin = static_cast<std::size_t>(argument.data() - layout_.data());
                tree.nodes.emplace_back(DirectiveNode{span, token.kind, {begin, begin + argument.size(), line}});
            } else if (startsRuleSection(token.kind) && tail == ":") {
                tree.nodes.emplace_back(DirectiveNode{span, token.kind, {end, end, line}});
                inRules = true;
            } else if (token.kind == Directive::EndLsystem && tail.empty()) {
                tree.nodes.emplace_back(DirectiveNode{span, token.kind, {end, end, line}});
                inRules = false;
            } else if (!inRules) {
                appendFragment(tree, span, false);
                for (const char ch : visible) {
                    if (ch == '{') ++hostBraces;
                    else if (ch == '}' && hostBraces) --hostBraces;
                }
            } else if (trim(visible).empty()) {
                appendFragment(tree, span, true);
            } else {
                if (isIndented(visible)) throw std::runtime_error("unexpected indentation before rule");
                auto node = rule(start, line);
                start = node.source.end;
                line += node.newlines;
                tree.nodes.emplace_back(std::move(node));
                continue;
            }
            start = next;
            ++line;
        }
    } catch (const std::exception& error) {
        throw std::runtime_error("line " + std::to_string(line) + ": " + error.what());
    }
    return tree;
}

} // namespace core::syntax
LPY_END_NAMESPACE
