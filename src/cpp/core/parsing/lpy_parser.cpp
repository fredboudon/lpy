// SPDX-License-Identifier: GPL-2.0-or-later
#include "lpy_parser.h"
#include <algorithm>
#include <array>
#include "lexical.h"
#include "legacy_syntax.h"

namespace lpy::core::syntax {
namespace {
#include "../../module_declaration_syntax.inc"

namespace keyword {
#define LPY_DIRECTIVE(name, text, payload) constexpr std::string_view name = text;
#include "../../lsystem_directives.inc"
#undef LPY_DIRECTIVE
}
namespace body {
#define LPY_RULE_BODY(name, text, payload) constexpr std::string_view name = text;
#include "../../rule_body_syntax.inc"
#undef LPY_RULE_BODY
}

// Preserve the public Directive ordering. Imports by inclusion and embedded
// productions are handled before and after the document grammar respectively.
constexpr std::array<std::string_view, 16> keywords{
    "", keyword::Axiom, keyword::DerivationLength, keyword::MaximumDepth, keyword::Production,
    keyword::Decomposition, keyword::Interpretation, keyword::Homomorphism, keyword::Group,
    keyword::Endgroup, keyword::Endlsystem, keyword::Consider, keyword::Ignore, keyword::Module,
    keyword::Undeclare, keyword::Lpyimport
};

}

std::string_view matchKeyword(std::string_view source, std::size_t position, std::string_view word)
{
    if (position >= source.size() || word.empty() || source.substr(position, word.size()) != word) return {};
    const auto end = position + word.size();
    if ((position && isAlphanumeric(source[position - 1])) || (end < source.size() && isAlphanumeric(source[end]))) return {};
    return word;
}

DirectiveToken readDirective(std::string_view source, std::size_t position)
{
    if (const auto axiom = matchKeyword(source, position, keyword::LowercaseAxiom); !axiom.empty())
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

ModuleNames parseModuleNames(std::string_view source, char delimiter)
{
    ModuleNames result{{}, 0};
    std::size_t& pos = result.end;
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\n'; };
    const auto skipSpaces = [&] {
        while (pos < source.size() && source[pos] != delimiter && space(source[pos])) ++pos;
    };
    bool first = true;
    while (pos < source.size() && source[pos] != delimiter) {
        skipSpaces();
        if (pos == source.size() || source[pos] == delimiter || source[pos] == ':' || source[pos] == '#') break;
        if (!first) {
            if (source[pos] != ',') throw std::runtime_error("Invalid syntax in module declaration: Wait for ','.");
            ++pos;
            skipSpaces();
            if (pos == source.size() || source[pos] == delimiter)
                throw std::runtime_error("Invalid syntax in module declaration: Require module name.");
        }
        first = false;
        const auto start = pos;
        while (pos < source.size() && source[pos] != delimiter && !space(source[pos]) &&
               std::string_view(",:=#").find(source[pos]) == std::string_view::npos) ++pos;
        if (pos != start) result.modules.emplace_back(source.substr(start, pos - start));
    }
    return result;
}

ModuleDeclarations parseModuleDeclarations(std::string_view source, char delimiter, bool allowVariadicParameters)
{
    return parseModuleDeclarations(source, source, delimiter, allowVariadicParameters, nullptr);
}

namespace {

void parseNamedParameters(std::string_view parameters, bool allowVariadicParameters, ModuleDeclaration& module)
{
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
            if (!isIdentifier(identifier))
                throw std::invalid_argument("Invalid parameter name '" + std::string(parameter) + "'");
            module.parameters.emplace_back(parameter);
        }
        if (comma == std::string_view::npos) break;
        parameters.remove_prefix(comma + 1);
    }
}

} // namespace

ModuleDeclarations parseModuleDeclarations(std::string_view source, std::string_view layout,
                                           char delimiter, bool allowVariadicParameters,
                                           ModuleParameterParser parseParameters)
{
    return parseModuleDeclarations(source, layout, delimiter, allowVariadicParameters, parseParameters, '#');
}

ModuleDeclarations parseModuleDeclarations(std::string_view source, std::string_view layout,
                                           char delimiter, bool allowVariadicParameters,
                                           ModuleParameterParser parseParameters, char comment)
{
    const auto atEnd = [&](std::size_t pos) {
        return pos == layout.size() || layout[pos] == delimiter || layout[pos] == '\n' ||
               layout[pos] == ModuleAttributesMarker || (comment && layout[pos] == comment);
    };
    std::vector<ModuleDeclaration> modules;
    std::size_t pos = 0;
    while (true) {
        pos = skipHorizontalSpace(layout, pos, layout.size());
        if (atEnd(pos)) break;
        if (!modules.empty()) {
            if (layout[pos] != ModuleListSeparator) throw std::runtime_error("Expected ',' between module declarations");
            pos = skipHorizontalSpace(layout, pos + 1, layout.size());
            if (atEnd(pos)) break;
        }
        const auto start = pos;
        while (!atEnd(pos) && std::string_view(" ,\t\r=(").find(layout[pos]) == std::string_view::npos) ++pos;
        if (start == pos) throw std::runtime_error("Expected a module name");
        ModuleDeclaration module{std::string(layout.substr(start, pos - start)), {}, {}, false, {}};
        pos = skipHorizontalSpace(layout, pos, layout.size());
        if (!atEnd(pos) && moduleSuffix(layout[pos]) == ModuleSuffix::Alias) {
            const auto target = skipHorizontalSpace(layout, pos + 1, layout.size());
            pos = target;
            while (pos < layout.size() && isIdentifierPart(layout[pos])) ++pos;
            if (pos == target) throw std::runtime_error("Expected a module name after '='");
            module.alias = layout.substr(target, pos - target);
        } else if (!atEnd(pos) && moduleSuffix(layout[pos]) == ModuleSuffix::Parameters) {
            const auto close = readModuleArguments(layout, pos).close;
            if (close == layout.size()) throw std::runtime_error("Expected ')' after module parameters");
            const auto length = close - pos - 1;
            const auto parameters = layout.substr(pos + 1, length);
            module.hasParameterText = !parameters.empty();
            if (parseParameters)
                parseParameters(source.substr(pos + 1, length), parameters, allowVariadicParameters, module);
            else parseNamedParameters(parameters, allowVariadicParameters, module);
            pos = close + 1;
        }
        modules.push_back(std::move(module));
    }
    return {std::move(modules), pos};
}

namespace {

std::vector<std::string> parseBaseNames(std::string_view value)
{
    value = trim(value);
    if (value.empty()) return {};
    if (value.front() != '(' && value.front() != '[') return {std::string(value)};
    const auto close = value.front() == '(' ? ')' : ']';
    if (value.back() != close || value.size() < 2)
        throw std::runtime_error("Expected a closing delimiter for base modules");
    value = trim(value.substr(1, value.size() - 2));
    std::vector<std::string> bases;
    while (!value.empty()) {
        const auto comma = value.find(',');
        const auto name = trim(value.substr(0, comma));
        if (name.empty()) throw std::runtime_error("Expected a base module name");
        bases.emplace_back(name);
        if (comma == std::string_view::npos) break;
        value = trim(value.substr(comma + 1));
    }
    return bases;
}

std::size_t metadataValueEnd(std::string_view layout, std::size_t position, char delimiter, char comment,
                             ModuleStringScanner scanString)
{
    std::vector<char> ends;
    while (position < layout.size()) {
        const char ch = layout[position];
        if (ends.empty() && (ch == ',' || ch == delimiter || ch == '\n' || (comment && ch == comment))) break;
        if (scanString) {
            const auto next = scanString(layout, position);
            if (next < position || next > layout.size())
                throw std::invalid_argument("Invalid module string boundary");
            if (next != position) {
                position = next;
                continue;
            }
        }
        switch (ch) {
        case '(': ends.push_back(')'); break;
        case '[': ends.push_back(']'); break;
        case '{': ends.push_back('}'); break;
        case ')': case ']': case '}':
            if (ends.empty() || ends.back() != ch)
                throw std::runtime_error("Unexpected closing delimiter in module metadata");
            ends.pop_back();
            break;
        }
        ++position;
    }
    if (!ends.empty()) throw std::runtime_error("Unclosed delimiter in module metadata");
    return position;
}

} // namespace

ParsedModuleMetadata parseModuleMetadata(std::string_view source, std::string_view layout, char delimiter)
{
    return parseModuleMetadata(source, layout, delimiter, '#', legacy::quotedAttributeEnd);
}

ParsedModuleMetadata parseModuleMetadata(std::string_view source, std::string_view layout,
                                         char delimiter, char comment, ModuleStringScanner scanString)
{
    ParsedModuleMetadata result{{}, 0};
    if (layout.empty() || layout.front() != ModuleAttributesMarker) return result;
    auto& pos = result.end;
    do {
        pos = skipHorizontalSpace(layout, pos + 1, layout.size());
        const auto start = pos;
        while (pos < layout.size() && layout[pos] != delimiter && isIdentifierPart(layout[pos])) ++pos;
        const auto key = layout.substr(start, pos - start);
        pos = skipHorizontalSpace(layout, pos, layout.size());
        if (key.empty() || pos == layout.size() || layout[pos] != ModuleAssignment)
            throw std::runtime_error("Invalid module attribute in module declaration ('=' missing).");
        const auto valueStart = pos + 1;
        pos = metadataValueEnd(layout, valueStart, delimiter, comment, scanString);
        const auto value = trim(source.substr(valueStart, pos - valueStart));
        if (key == "scale") result.metadata.scale = value;
        else if (key == "base") result.metadata.bases = parseBaseNames(layout.substr(valueStart, pos - valueStart));
        else result.metadata.otherAttributes.emplace_back(key);
    } while (pos < layout.size() && layout[pos] == ',' && layout[pos] != delimiter);
    return result;
}

std::string_view productionKeyword(ProductionCommand command)
{
    switch (command) {
    case ProductionCommand::Produce: return body::Produce;
    case ProductionCommand::Nproduce: return body::Nproduce;
    case ProductionCommand::MakeString: return body::Makestring;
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
    return side == ContextSide::Left ? body::LeftContext : body::RightContext;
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
        if (source[pos] == '(') {
            const auto close = readModuleArguments(source, pos).close;
            if (close == source.size()) break;
            pos = close;
            continue;
        }
        if (source[pos] == ':') {
            const auto body = source.find_first_not_of(" \t", pos + 1);
            constexpr std::string_view marker = "@static";
            if (body != std::string_view::npos && source.substr(body, marker.size()) == marker)
                return {pos, body + marker.size(), RuleBody::Code, true};
            return {pos, pos + 1};
        }
        if (source[pos] != '-' || (pos && source[pos - 1] == '-')) continue;
        constexpr std::string_view arrow = body::Arrow;
        constexpr std::string_view staticArrow = "-static->";
        if (source.substr(pos, arrow.size()) == arrow)
            return {pos, pos + arrow.size(), RuleBody::Successor};
        if (source.substr(pos, staticArrow.size()) == staticArrow)
            return {pos, pos + staticArrow.size(), RuleBody::Successor, true};
    }
    return {source.size(), source.size()};
}

} // namespace core::syntax
