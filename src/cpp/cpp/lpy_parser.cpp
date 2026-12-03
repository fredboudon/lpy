// SPDX-License-Identifier: GPL-2.0-or-later
#include "lpy_parser.h"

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

ModuleToken readModule(Text source, Text layout, std::size_t& pos, const SourceModel& model)
{
    const auto last = syntax::lineEnd(layout, pos);
    pos = syntax::skipHorizontalSpace(layout, pos, last);
    if (pos == last) throw std::runtime_error("expected a module");
    auto& classes = core::ModuleClassTable::get();
    const auto token = layout.substr(pos, last - pos);
    std::size_t length = 0;
    classes.findPrefix(token.begin(), token.end(), length);
    for (const auto& line : model.moduleLines) {
        for (const auto& module : line.declarations) {
            if (module.name.size() > length && token.substr(0, module.name.size()) == module.name)
                length = module.name.size();
        }
    }
    if (!length && !letter(token.front())) throw std::runtime_error("expected a module name");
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

std::vector<SourceModule<PatternArgument>> readQueryPattern(Text source, Text layout, const SourceModel& model)
{
    std::vector<SourceModule<PatternArgument>> pattern;
    auto pos = layout.find_first_not_of(" \t\r\n");
    while (pos != Text::npos) {
        const auto token = readModule(source, layout, pos, model);
        SourceModule<PatternArgument> module{token.name, {}};
        for (const auto& argument : arguments(token.arguments)) {
            if (argument == "_") module.arguments.push_back(PatternArgument::capture("-"));
            else if (identifier(argument)) module.arguments.push_back(PatternArgument::capture(argument));
            else module.arguments.push_back(PatternArgument::literal(number(argument)));
        }
        pattern.push_back(std::move(module));
        pos = layout.find_first_not_of(" \t\r\n", pos);
    }
    return pattern;
}

enum class TranslationScope { Rule, Expressions };

bool isUnqualified(Text layout, std::size_t position)
{
    while (position && (layout[position - 1] == ' ' || layout[position - 1] == '\t')) --position;
    if (position && layout[position - 1] == '.') return false;
    return position < 2 || (layout.substr(position - 2, 2) != "::" && layout.substr(position - 2, 2) != "->");
}

std::string translateCpp(Text source, Text layout, std::size_t& line, TranslationScope scope,
                         SourceModel& model)
{
    std::string result;
    std::size_t copied = 0;
    for (auto pos = layout.find_first_of("Imnp"); pos != Text::npos; pos = layout.find_first_of("Imnp", pos + 1)) {
        const auto command = syntax::productionCommandAt(layout, pos);
        if (layout[pos] == 'I' || command == syntax::ProductionCommand::MakeString) {
            if (!isUnqualified(layout, pos)) continue;
        } else {
            if (!command || scope == TranslationScope::Expressions) continue;
            const auto open = pos ? layout.rfind('\n', pos - 1) : Text::npos;
            const auto start = open == Text::npos ? 0 : open + 1;
            if (!trim(layout.substr(start, pos - start)).empty()) continue;
        }

        line += std::count(layout.begin() + copied, layout.begin() + pos, '\n');
        result.append(source.substr(copied, pos - copied));
        copied = pos;
        const auto replacement = layout[pos] == 'I'
            ? syntax::translateContextQuery(source, layout, pos, syntax::NoToken{},
                [&](const syntax::ContextQuerySyntax& query) {
                    const auto id = model.queries.size();
                    model.queries.push_back(readQueryPattern(query.pattern, query.patternLayout, model));
                    std::ostringstream code;
                    code << "lpy_query(" << (query.side == syntax::ContextSide::Left ? "true" : "false") << ", " << id;
                    if (query.captures) code << ", &(" << *query.captures << ')';
                    code << ')';
                    return code.str();
                })
            : syntax::translateProduction(
            layout, pos, syntax::ProductionTerminator::SemicolonOrNewline,
            [&](std::size_t& offset) { return readModule(source, layout, offset, model); },
            [](std::size_t offset, char) { return offset; },
            [&](syntax::ProductionCommand operation, const std::vector<ModuleToken>& modules,
                std::size_t sourceLines) {
                const bool expression = operation == syntax::ProductionCommand::MakeString;
                const bool terminal = operation == syntax::ProductionCommand::Produce;
                std::ostringstream code;
                code << (expression ? "LpyString{" : "do { ");
                if (!expression && modules.empty())
                    code << (terminal ? "lpy_produce(); " : "lpy_produce(\"\"); ");
                const char* separator = "";
                for (const auto& module : modules) {
                    std::string arguments;
                    if (!module.arguments.empty()) {
                        const auto offset = module.arguments.data() - source.data();
                        auto argumentLine = line + std::count(layout.begin() + pos, layout.begin() + offset, '\n');
                        arguments = translateCpp(module.arguments, layout.substr(offset, module.arguments.size()),
                                                 argumentLine, TranslationScope::Expressions, model);
                    }
                    code << separator << (expression ? "{" : "lpy_produce(")
                         << std::quoted(module.name) << ", {" << arguments << (expression ? "}}" : "}); ");
                    separator = expression ? ", " : "";
                }
                if (terminal) code << "return; ";
                code << (expression ? "}" : "} while (false);");
                auto generated = code.str();
                const auto generatedLines = static_cast<std::size_t>(std::count(generated.begin(), generated.end(), '\n'));
                if (generatedLines < sourceLines) generated.append(sourceLines - generatedLines, '\n');
                return generated;
            });
        if (replacement) {
            result += replacement->code;
            line += std::count(layout.begin() + pos, layout.begin() + replacement->end, '\n');
            copied = replacement->end;
            pos = copied - 1;
        }
    }
    result.append(source.substr(copied));
    line += std::count(layout.begin() + copied, layout.end(), '\n');
    return result;
}

SourceRule readRule(Text source, Text layout, const syntax::RuleNode& node,
                    std::size_t& line, SourceModel& model)
{
    if (node.header.end == node.body.begin || node.bodyKind != syntax::RuleBody::Code || node.isStatic)
        throw std::runtime_error("expected a production rule header ending in ':'");
    const auto header = node.header.text(layout);
    std::size_t pos = 0;
    const auto module = readModule(node.header.text(source), header, pos, model);
    if (!trim(header.substr(pos)).empty())
        throw std::runtime_error("expected a single module in the predecessor");
    const auto end = syntax::lineEnd(layout, node.body.begin);
    if (end >= node.body.end || !trim(layout.substr(node.body.begin, end - node.body.begin)).empty())
        throw std::runtime_error("expected an indented C++ rule body after ':'");

    auto captures = arguments(module.arguments);
    std::set<std::string> names;
    for (const auto& name : captures) {
        if (!identifier(name) || name == "lpy_produce" || !names.insert(name).second)
            throw std::runtime_error("invalid or duplicate capture name '" + name + "'");
    }
    const auto body = layout.substr(end + 1, node.body.end - end - 1);
    if (body.find_first_not_of(" \t\r\n") == Text::npos)
        throw std::runtime_error("expected an indented C++ rule body after ':'");
    const auto firstLine = ++line;
    auto code = translateCpp(source.substr(end + 1, body.size()), body, line, TranslationScope::Rule, model);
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

    syntax::SyntaxTree tree;
    try {
        tree = syntax::Parser(source, layout).parse();
    } catch (const syntax::ParseError& error) {
        throw std::runtime_error("line " + std::to_string(error.line) + ": " + error.what());
    }
    SourceModel model;
    bool axiomSeen = false;
    std::size_t line = 1;
    try {
        for (auto& node : tree.nodes) {
            line = std::visit([](const auto& entry) { return entry.source.line; }, node);
            if (const auto* host = std::get_if<syntax::HostCodeNode>(&node)) {
                if (!host->trivia) model.declarations.push_back({line, std::string(host->source.text(source))});
            } else if (auto* declaration = std::get_if<syntax::ModuleNode>(&node)) {
                if (declaration->declarations.empty()) throw std::runtime_error("expected a module declaration");
                if (!declaration->metadata.otherAttributes.empty())
                    throw std::runtime_error("Unsupported module attribute '" +
                                             declaration->metadata.otherAttributes.front() + "'");
                model.moduleLines.push_back(std::move(*declaration));
            } else if (const auto* directive = std::get_if<syntax::DirectiveNode>(&node)) {
                const auto argument = directive->argument.text(layout);
                switch (directive->kind) {
                case syntax::Directive::Axiom: {
                    if (axiomSeen) throw std::runtime_error("duplicate Axiom directive");
                    axiomSeen = true;
                    std::size_t pos = 0;
                    while (pos < argument.size()) {
                        const auto token = readModule(directive->argument.text(source), argument, pos, model);
                        SourceModule<double> module{token.name, {}};
                        for (const auto& value : arguments(token.arguments))
                            module.arguments.push_back(number(value));
                        model.axiom.push_back(std::move(module));
                        pos = syntax::skipHorizontalSpace(argument, pos, argument.size());
                    }
                    break;
                }
                case syntax::Directive::DerivationLength: {
                    if (argument.empty()) throw std::runtime_error("expected a nonnegative derivation length");
                    const auto parsed = std::from_chars(argument.begin(), argument.end(), model.iterations);
                    if (parsed.ec != std::errc{} || parsed.ptr != argument.end())
                        throw std::runtime_error("expected a nonnegative derivation length");
                    break;
                }
                case syntax::Directive::Production:
                case syntax::Directive::EndLsystem:
                    break;
                default:
                    throw std::runtime_error("unsupported directive in .lcpp");
                }
            } else {
                model.rules.push_back(readRule(source, layout, std::get<syntax::RuleNode>(node), line, model));
            }
        }
        if (!axiomSeen) throw std::runtime_error("missing Axiom directive");
        if (model.rules.empty()) throw std::runtime_error("expected at least one production rule");
        for (auto& block : model.declarations) {
            line = block.firstLine;
            block.code = translateCpp(block.code, cppLayout(block.code), line, TranslationScope::Expressions, model);
        }
    } catch (const std::exception& error) {
        throw std::runtime_error("line " + std::to_string(line) + ": " + error.what());
    }
    return model;
}

} // namespace cpp::detail
LPY_END_NAMESPACE
