// SPDX-License-Identifier: GPL-2.0-or-later
#include "lpy_parser.h"
#include <algorithm>
#include <array>
#include <cctype>

LPY_BEGIN_NAMESPACE
namespace core::syntax {
namespace {
constexpr std::array<std::string_view, 16> keywords{
    "", "Axiom", "derivation length", "maximum depth", "production", "decomposition", "interpretation", "homomorphism",
    "group", "endgroup", "endlsystem", "consider", "ignore", "module", "undeclare", "lpyimport"
};

bool alnum(char ch) { return std::isalnum(static_cast<unsigned char>(ch)); }
}

std::string_view matchKeyword(std::string_view source, std::size_t position, std::string_view word)
{
    if (position >= source.size() || word.empty() || source.substr(position, word.size()) != word) return {};
    const auto end = position + word.size();
    if ((position && alnum(source[position - 1])) || (end < source.size() && alnum(source[end]))) return {};
    return word;
}

DirectiveToken readDirective(std::string_view source, std::size_t position)
{
    if (const auto axiom = matchKeyword(source, position, "axiom"); !axiom.empty())
        return {Directive::Axiom, axiom.size()};
    for (std::size_t index = 1; index < keywords.size(); ++index) {
        if (const auto matched = matchKeyword(source, position, keywords[index]); !matched.empty())
            return {static_cast<Directive>(index), matched.size()};
    }
    return {};
}

std::string_view trim(std::string_view source)
{
    const auto first = source.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) return source.substr(source.size());
    return source.substr(first, source.find_last_not_of(" \t\r") - first + 1);
}

bool isIndented(std::string_view line)
{
    return !line.empty() && (line.front() == ' ' || line.front() == '\t');
}

std::size_t lineEnd(std::string_view source, std::size_t position)
{
    return std::min(source.find('\n', position), source.size());
}

std::size_t skipHorizontalSpace(std::string_view source, std::size_t position, std::size_t limit)
{
    return std::min(source.find_first_not_of(" \t\r", position), limit);
}

ModuleDeclarations parseModuleDeclarations(std::string_view source, char delimiter, bool allowVariadicParameters)
{
    const auto atEnd = [&](std::size_t pos) {
        return pos == source.size() || source[pos] == delimiter || source[pos] == '\n' ||
               source[pos] == ':' || source[pos] == '#';
    };
    const auto identifierCharacter = [](char ch) { return alnum(ch) || ch == '_'; };
    std::vector<ModuleDeclaration> modules;
    std::size_t pos = 0;
    while (true) {
        pos = skipHorizontalSpace(source, pos, source.size());
        if (atEnd(pos)) break;
        if (!modules.empty()) {
            if (source[pos] != ',') throw std::runtime_error("Expected ',' between module declarations");
            pos = skipHorizontalSpace(source, pos + 1, source.size());
            if (atEnd(pos)) break;
        }
        const auto start = pos;
        while (!atEnd(pos) && std::string_view(" ,\t\r=(").find(source[pos]) == std::string_view::npos) ++pos;
        if (start == pos) throw std::runtime_error("Expected a module name");
        ModuleDeclaration module{std::string(source.substr(start, pos - start)), {}, {}, false};
        pos = skipHorizontalSpace(source, pos, source.size());
        if (!atEnd(pos) && source[pos] == '=') {
            const auto target = skipHorizontalSpace(source, pos + 1, source.size());
            pos = target;
            while (pos < source.size() && identifierCharacter(source[pos])) ++pos;
            if (pos == target) throw std::runtime_error("Expected a module name after '='");
            module.alias = source.substr(target, pos - target);
        } else if (!atEnd(pos) && source[pos] == '(') {
            const auto close = readModuleArguments(source, pos).close;
            if (close == source.size()) throw std::runtime_error("Expected ')' after module parameters");
            auto parameters = source.substr(pos + 1, close - pos - 1);
            module.hasParameterText = !parameters.empty();
            while (!parameters.empty()) {
                const auto comma = parameters.find(',');
                auto parameter = parameters.substr(0, comma);
                const auto first = parameter.find_first_not_of(" \t\r\n");
                if (first != std::string_view::npos) {
                    parameter = parameter.substr(first, parameter.find_last_not_of(" \t\r\n") - first + 1);
                    auto identifier = parameter;
                    if (allowVariadicParameters && identifier.front() == '*') {
                        identifier.remove_prefix(identifier.substr(0, 2) == "**" ? 2 : 1);
                        identifier = trim(identifier);
                    }
                    if (identifier.empty() ||
                        !(std::isalpha(static_cast<unsigned char>(identifier.front())) || identifier.front() == '_') ||
                        !std::all_of(identifier.begin() + 1, identifier.end(), identifierCharacter))
                        throw std::invalid_argument("Invalid parameter name '" + std::string(parameter) + "'");
                    module.parameters.emplace_back(parameter);
                }
                if (comma == std::string_view::npos) break;
                parameters.remove_prefix(comma + 1);
            }
            pos = close + 1;
        }
        modules.push_back(std::move(module));
    }
    return {std::move(modules), pos};
}

std::string_view productionKeyword(ProductionCommand command)
{
    switch (command) {
    case ProductionCommand::Produce: return "produce";
    case ProductionCommand::Nproduce: return "nproduce";
    case ProductionCommand::MakeString: return "makestring";
    }
    return {};
}

std::optional<ProductionCommand> productionCommandAt(std::string_view source, std::size_t position)
{
    if (position >= source.size() || (position && source[position - 1] == '_')) return std::nullopt;
    ProductionCommand command;
    switch (source[position]) {
    case 'p': command = ProductionCommand::Produce; break;
    case 'n': command = ProductionCommand::Nproduce; break;
    case 'm': command = ProductionCommand::MakeString; break;
    default: return std::nullopt;
    }
    const auto keyword = matchKeyword(source, position, productionKeyword(command));
    if (keyword.empty()) return std::nullopt;
    const auto end = position + keyword.size();
    return end < source.size() && source[end] == '_' ? std::nullopt : std::optional{command};
}

std::string_view contextQueryKeyword(ContextSide side)
{
    return side == ContextSide::Left ? "InLeftContext" : "InRightContext";
}

RuleExtent readRule(std::string_view layout)
{
    auto end = lineEnd(layout, 0);
    RuleExtent rule{end < layout.size() ? end + 1 : end, end < layout.size() ? 1u : 0u, {}};
    while (rule.length < layout.size()) {
        auto body = rule.length;
        std::size_t blankLines = 0;
        while (body < layout.size()) {
            if (layout[body] == '\n') ++body;
            else if (layout.substr(body, 2) == "\r\n") body += 2;
            else break;
            ++blankLines;
        }
        if (!isIndented(layout.substr(body))) break;
        if (blankLines) rule.unindentedBlankLines.push_back(rule.newlines);
        rule.newlines += blankLines;
        end = lineEnd(layout, body);
        rule.length = end;
        if (end < layout.size()) {
            ++rule.length;
            ++rule.newlines;
        }
    }
    return rule;
}

RuleHeader splitRule(std::string_view source)
{
    for (std::size_t pos = 0; pos < source.size(); ++pos) {
        if (source[pos] == ':') {
            const auto body = source.find_first_not_of(" \t", pos + 1);
            constexpr std::string_view marker = "@static";
            if (body != std::string_view::npos && source.substr(body, marker.size()) == marker)
                return {pos, body + marker.size(), RuleBody::Code, true};
            return {pos, pos + 1};
        }
        if (source[pos] != '-' || (pos && source[pos - 1] == '-')) continue;
        constexpr std::string_view arrow = "-->";
        constexpr std::string_view staticArrow = "-static->";
        if (source.substr(pos, arrow.size()) == arrow)
            return {pos, pos + arrow.size(), RuleBody::Successor};
        if (source.substr(pos, staticArrow.size()) == staticArrow)
            return {pos, pos + staticArrow.size(), RuleBody::Successor, true};
    }
    return {source.size(), source.size()};
}

} // namespace core::syntax
LPY_END_NAMESPACE
