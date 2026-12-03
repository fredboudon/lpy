// SPDX-License-Identifier: GPL-2.0-or-later
#include "lpy_parser.h"
#include "../core/lpy_parser.h"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <set>
#include <sstream>

LPY_BEGIN_NAMESPACE
namespace cpp::detail {
namespace {

using Text = std::string_view;
namespace syntax = core::syntax;
using syntax::trim;

bool letter(char ch)
{
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
}

bool digit(char ch) { return ch >= '0' && ch <= '9'; }
bool identifierPart(char ch) { return letter(ch) || digit(ch) || ch == '_'; }

bool identifier(Text text)
{
    return !text.empty() && (letter(text.front()) || text.front() == '_') &&
           std::all_of(text.begin() + 1, text.end(), identifierPart);
}

std::size_t quoteEnd(Text source, std::size_t start)
{
    for (auto pos = start + 1; pos < source.size(); ++pos) {
        if (source[pos] == source[start]) return pos + 1;
        if (source[pos] == '\\' && pos + 1 < source.size()) {
            ++pos;
            if (source.substr(pos, 2) == "\r\n") ++pos;
        } else if (source[pos] == '\n') return pos;
    }
    return source.size();
}

std::size_t rawStringEnd(Text source, std::size_t start)
{
    const auto opening = source.find('(', start + 2);
    if (opening == Text::npos || opening - (start + 2) > 16) return start;
    const auto delimiter = source.substr(start + 2, opening - start - 2);
    if (delimiter.find_first_of(" \t\r\n\\)") != Text::npos) return start;
    const auto closing = ")" + std::string(delimiter) + '"';
    const auto end = source.find(closing, opening + 1);
    return end == Text::npos ? source.size() : end + closing.size();
}

bool preprocessorStart(Text source, std::size_t pos)
{
    while (pos && (source[pos - 1] == ' ' || source[pos - 1] == '\t')) --pos;
    return pos == 0 || source[pos - 1] == '\n';
}

std::size_t logicalLineEnd(Text source, std::size_t pos)
{
    auto end = syntax::lineEnd(source, pos);
    while (end < source.size()) {
        const auto last = source[end - 1] == '\r' ? end - 1 : end;
        if (!last || source[last - 1] != '\\') break;
        end = syntax::lineEnd(source, end + 1);
    }
    return end;
}

std::string cppLayout(Text source)
{
    std::string layout(source);
    for (std::size_t pos = 0; pos < source.size();) {
        auto end = pos;
        if (source.substr(pos, 2) == "//" || (source[pos] == '#' && preprocessorStart(source, pos))) {
            end = logicalLineEnd(source, pos);
        } else if (source.substr(pos, 2) == "/*") {
            const auto closing = source.find("*/", pos + 2);
            end = closing == Text::npos ? source.size() : closing + 2;
        } else if (source.substr(pos, 2) == "R\"") {
            end = rawStringEnd(source, pos);
        } else if (source[pos] == '"' || source[pos] == '\'') {
            end = quoteEnd(source, pos);
        } else if (digit(source[pos]) && (!pos || !identifierPart(source[pos - 1]))) {
            // Skip numeric tokens so a digit separator cannot open a character literal.
            ++pos;
            while (pos < source.size() && (identifierPart(source[pos]) || source[pos] == '.' ||
                   (source[pos] == '\'' && pos + 1 < source.size() && identifierPart(source[pos + 1]))))
                ++pos;
            continue;
        }
        if (end == pos) {
            ++pos;
            continue;
        }
        for (; pos < end; ++pos)
            if (layout[pos] != '\n') layout[pos] = ' ';
    }
    return layout;
}

struct ModuleToken {
    std::string name;
    Text arguments;
};

ModuleToken readModule(Text source, Text layout, std::size_t& pos)
{
    const auto last = syntax::lineEnd(layout, pos);
    pos = syntax::skipHorizontalSpace(layout, pos, last);
    if (pos == last) throw std::runtime_error("expected a module");
    auto& classes = core::ModuleClassTable::get();
    const auto token = layout.substr(pos, last - pos);
    std::size_t length = 0;
    const auto type = classes.findPrefix(token.begin(), token.end(), length);
    if (!type && !letter(token.front())) throw std::runtime_error("expected a module name");
    if (!length) length = 1;

    ModuleToken module{std::string(token.substr(0, length)), {}};
    pos += length;
    const auto open = syntax::skipHorizontalSpace(layout, pos, last);
    if (open == last || layout[open] != '(') return module;
    const auto close = syntax::readModuleArguments(layout, open).close;
    if (close == layout.size()) throw std::runtime_error("missing ')' in module arguments");
    module.arguments = source.substr(open + 1, close - open - 1);
    pos = close + 1;
    return module;
}

std::vector<std::string> arguments(Text text)
{
    std::vector<std::string> result;
    text = trim(text);
    while (!text.empty()) {
        const auto comma = text.find(',');
        const auto argument = trim(text.substr(0, comma));
        if (argument.empty()) throw std::runtime_error("empty module argument");
        result.emplace_back(argument);
        if (comma == Text::npos) break;
        text = trim(text.substr(comma + 1));
        if (text.empty()) throw std::runtime_error("empty module argument");
    }
    return result;
}

double number(const std::string& text)
{
    std::istringstream input(text);
    input.imbue(std::locale::classic());
    double value;
    if (!(input >> value) || input.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("expected a numeric axiom argument, got '" + text + "'");
    return value;
}

std::string translateBody(Text source, Text layout, std::size_t& line)
{
    std::ostringstream result;
    for (std::size_t start = 0; start < layout.size();) {
        auto end = syntax::lineEnd(layout, start);
        const auto first = syntax::skipHorizontalSpace(layout, start, end);
        const auto production = syntax::translateProduction(
            layout, first, syntax::ProductionTerminator::SemicolonOrNewline,
            [&](std::size_t& pos) { return readModule(source, layout, pos); },
            [](std::size_t pos, char) { return pos; },
            [](syntax::ProductionCommand command, const std::vector<ModuleToken>& modules,
               std::size_t sourceLines) {
                const bool terminal = command == syntax::ProductionCommand::Produce;
                std::ostringstream code;
                code << "do { ";
                if (modules.empty()) code << (terminal ? "lpy_produce(); " : "lpy_produce(\"\"); ");
                for (const auto& module : modules)
                    code << "lpy_produce(" << std::quoted(module.name) << ", {" << module.arguments << "}); ";
                if (terminal) code << "return; ";
                code << "} while (false);";
                auto result = code.str();
                const auto generatedLines = static_cast<std::size_t>(std::count(result.begin(), result.end(), '\n'));
                if (generatedLines < sourceLines) result.append(sourceLines - generatedLines, '\n');
                return result;
            });
        if (production) {
            end = syntax::lineEnd(layout, production->end);
            result << source.substr(start, first - start) << production->code
                   << source.substr(production->end, end - production->end);
        } else {
            result << source.substr(start, end - start);
        }
        line += std::count(layout.begin() + start, layout.begin() + end, '\n');
        if (end < layout.size()) {
            result << '\n';
            ++line;
            ++end;
        }
        start = end;
    }
    return result.str();
}

SourceRule readRule(Text source, Text layout, std::size_t& line)
{
    const auto header = syntax::splitRule(layout.substr(0, syntax::lineEnd(layout, 0)));
    if (header.end == header.body || header.kind != syntax::RuleBody::Code || header.isStatic)
        throw std::runtime_error("expected a production rule header ending in ':'");
    std::size_t pos = 0;
    const auto module = readModule(source.substr(0, header.end), layout.substr(0, header.end), pos);
    if (!trim(layout.substr(pos, header.end - pos)).empty())
        throw std::runtime_error("expected a single module in the predecessor");
    const auto end = syntax::lineEnd(layout, header.body);
    if (!trim(layout.substr(header.body, end - header.body)).empty() || end == layout.size())
        throw std::runtime_error("expected an indented C++ rule body after ':'");

    auto captures = arguments(module.arguments);
    std::set<std::string> names;
    for (const auto& name : captures) {
        if (!identifier(name) || name == "lpy_produce" || !names.insert(name).second)
            throw std::runtime_error("invalid or duplicate capture name '" + name + "'");
    }
    const auto body = end + 1;
    if (layout.find_first_not_of(" \t\r\n", body) == Text::npos)
        throw std::runtime_error("expected an indented C++ rule body after ':'");
    const auto firstLine = ++line;
    auto code = translateBody(source.substr(body), layout.substr(body), line);
    return {module.name, std::move(captures), {firstLine, std::move(code)}};
}

} // namespace

SourceModel readModel(const std::string& filename)
{
    std::ifstream input(std::filesystem::u8path(filename));
    if (!input) throw std::runtime_error("cannot open file");
    std::ostringstream buffer;
    buffer << input.rdbuf();
    if (input.bad()) throw std::runtime_error("cannot read file");
    const std::string source = buffer.str();
    const std::string layout = cppLayout(source);

    SourceModel model;
    bool axiomSeen = false;
    bool production = false;
    std::size_t braces = 0;
    std::size_t nextDeclarationLine = 0;
    std::size_t line = 1;
    try {
        for (std::size_t start = 0; start < source.size();) {
            const auto content = Text(layout).substr(start);
            const auto end = syntax::lineEnd(content, 0);
            const auto visible = content.substr(0, end);
            const auto directive = braces == 0 ? syntax::readDirective(visible) : syntax::DirectiveToken{};
            const auto tail = trim(visible.substr(directive.length));
            const auto value = !tail.empty() && tail.front() == ':' ? trim(tail.substr(1)) : Text{};
            const auto next = start + std::min(end + 1, content.size());
            if (!production && directive.kind == syntax::Directive::Axiom && !tail.empty() && tail.front() == ':') {
                if (axiomSeen) throw std::runtime_error("duplicate Axiom directive");
                axiomSeen = true;
                auto pos = syntax::skipHorizontalSpace(visible, value.data() - visible.data(), end);
                while (pos < end) {
                    const auto token = readModule(Text(source).substr(start, end), visible, pos);
                    MatchModule module(token.name);
                    for (const auto& argument : arguments(token.arguments)) module.append(number(argument));
                    model.axiom.push_back(std::move(module));
                    pos = syntax::skipHorizontalSpace(visible, pos, end);
                }
            } else if (directive.kind == syntax::Directive::DerivationLength && !tail.empty() && tail.front() == ':') {
                if (value.empty()) throw std::runtime_error("expected a nonnegative derivation length");
                const auto parsed = std::from_chars(value.begin(), value.end(), model.iterations);
                if (parsed.ec != std::errc{} || parsed.ptr != value.end())
                    throw std::runtime_error("expected a nonnegative derivation length");
            } else if (directive.kind == syntax::Directive::Production && tail == ":") {
                production = true;
            } else if (directive.kind == syntax::Directive::EndLsystem && tail.empty()) {
                production = false;
            } else if (!production) {
                if (line != nextDeclarationLine) {
                    model.declarations.push_back({line, {}});
                }
                model.declarations.back().code.append(source, start, next - start);
                nextDeclarationLine = line + 1;
                for (const char ch : visible) {
                    if (ch == '{') ++braces;
                    else if (ch == '}' && braces) --braces;
                }
            } else if (!trim(visible).empty()) {
                if (syntax::isIndented(visible))
                    throw std::runtime_error("unexpected indentation before production rule");
                const auto extent = syntax::readRule(content);
                auto ruleLine = line;
                try {
                    model.rules.push_back(readRule(Text(source).substr(start, extent.length),
                                                   content.substr(0, extent.length), ruleLine));
                } catch (...) {
                    line = ruleLine;
                    throw;
                }
                start += extent.length;
                line += extent.newlines;
                continue;
            }
            start = next;
            ++line;
        }
        if (!axiomSeen) throw std::runtime_error("missing Axiom directive");
        if (model.rules.empty()) throw std::runtime_error("expected at least one production rule");
    } catch (const std::exception& error) {
        throw std::runtime_error("line " + std::to_string(line) + ": " + error.what());
    }
    return model;
}

} // namespace cpp::detail
LPY_END_NAMESPACE
