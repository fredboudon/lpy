// SPDX-License-Identifier: GPL-2.0-or-later
#include "lpy_parser.h"
#include "../core/parsing/lexical.h"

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
        } else if (syntax::isDigit(source[pos]) && (!pos || !syntax::isIdentifierPart(source[pos - 1]))) {
            // Skip numeric tokens so a digit separator cannot open a character literal.
            ++pos;
            while (pos < source.size() && (syntax::isIdentifierPart(source[pos]) || source[pos] == '.' ||
                   (source[pos] == '\'' && pos + 1 < source.size() && syntax::isIdentifierPart(source[pos + 1]))))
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

core::ModuleKind patternKind(Text name, const SourceModel& model);

syntax::ModuleResolver cppModuleResolver(Text layout, const SourceModel& model,
                                         syntax::ModuleForm reference = syntax::ModuleForm::Plain)
{
    return [layout, &model, reference](syntax::SourceSpan name) {
        const auto token = name.text(layout);
        std::size_t length = 0;
        core::ModuleClassTable::get().findPrefix(token.begin(), token.end(), length);
        for (const auto& line : model.moduleLines) {
            for (const auto& module : line.declarations) {
                if (module.name.size() > length && token.substr(0, module.name.size()) == module.name)
                    length = module.name.size();
            }
        }
        if (!length && !token.empty() && syntax::isLetter(token.front())) length = 1;
        const auto form = reference != syntax::ModuleForm::Plain && length &&
                          patternKind(token.substr(0, length), model) == core::ModuleKind::ModuleCapture
                          ? reference : syntax::ModuleForm::Plain;
        return syntax::ModuleName{length, form};
    };
}

syntax::LstringNode parseCppLstring(Text source, Text layout, syntax::SourceSpan span, const SourceModel& model,
                                   bool production = false)
{
    syntax::LstringOptions options;
    options.unpackArguments = production;
    const auto reference = production ? syntax::ModuleForm::Insertion : syntax::ModuleForm::Plain;
    return syntax::parseLstring(source, layout, span, options, cppModuleResolver(layout, model, reference));
}

core::ModuleKind patternKind(Text name, const SourceModel& model)
{
    // Resolve file-local aliases in reverse declaration order, before publishing them.
    for (auto line = model.moduleLines.rbegin(); line != model.moduleLines.rend(); ++line) {
        for (auto module = line->declarations.rbegin(); module != line->declarations.rend(); ++module) {
            if (module->alias && name == module->name) name = *module->alias;
        }
    }
    const auto type = core::ModuleClassTable::get().find(std::string(name));
    return type ? type->kind() : core::ModuleKind::Symbol;
}

const std::vector<syntax::SourceSpan>& checkedArguments(const syntax::LstringModule& module)
{
    if (module.arguments.hasEmptyArgument) throw std::runtime_error("empty module argument");
    return module.arguments.values;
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

PatternArgument repetitionBound(Text text)
{
    std::uint64_t value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size())
        throw std::runtime_error("expected a nonnegative integer repetition bound, got '" + std::string(text) + "'");
    return PatternArgument::literal(value);
}

SourcePatternArgument lowerCppCapture(const syntax::CaptureNode& capture, Text source, SourceModel& model,
                                       bool structured)
{
    if (capture.kind == syntax::CaptureKind::Ignored) return PatternArgument::capture("-");
    const std::string name(capture.name.text(source));
    if (!capture.constraint) return PatternArgument::capture(name);

    const auto expression = capture.constraint->expression;
    const bool pack = capture.kind == syntax::CaptureKind::PositionalPack ||
                      capture.kind == syntax::CaptureKind::KeywordPack;
    const auto index = model.constraints.size();
    model.constraints.push_back({name, {expression.line, std::string(expression.text(source))}, pack || structured});
    return SourceConstrainedCapture{index};
}

SourcePattern lowerCppPattern(const syntax::PatternNode& node, Text source, SourceModel& model)
{
    SourcePattern pattern;
    pattern.reserve(node.terms.size());
    for (const auto& term : node.terms) {
        SourcePatternModule module{std::string(term.module.name.text(source)), {}};
        checkedArguments(term.module);
        if (const auto* alternative = std::get_if<syntax::AlternativeNode>(&term.expression)) {
            for (const auto& choice : alternative->choices)
                module.arguments.emplace_back(lowerCppPattern(choice, source, model));
        } else if (const auto* repetition = std::get_if<syntax::RepetitionNode>(&term.expression)) {
            module.arguments.emplace_back(lowerCppPattern(repetition->pattern, source, model));
            for (const auto& bound : {repetition->minimum, repetition->maximum}) {
                if (bound) module.arguments.emplace_back(repetitionBound(bound->text(source)));
            }
        } else if (const auto* capture = std::get_if<syntax::ModuleCaptureNode>(&term.expression)) {
            module.arguments.push_back(lowerCppCapture(capture->variable, source, model, true));
            module.arguments.emplace_back(SourceModuleClass{std::string(capture->target.text(source))});
        } else if (const auto* iterator = std::get_if<syntax::IteratorCaptureNode>(&term.expression)) {
            module.arguments.push_back(lowerCppCapture(iterator->variable, source, model, true));
        } else {
            const bool wildcard = patternKind(module.name, model) == core::ModuleKind::Star;
            for (const auto& argument : term.arguments) {
                if (const auto* capture = std::get_if<syntax::CaptureNode>(&argument)) {
                    module.arguments.push_back(lowerCppCapture(*capture, source, model, wildcard && module.arguments.empty()));
                } else {
                    const auto value = std::get<syntax::FixedValueNode>(argument).expression;
                    module.arguments.emplace_back(PatternArgument::literal(number(std::string(value.text(source)))));
                }
            }
        }
        pattern.push_back(std::move(module));
    }
    return pattern;
}

SourcePattern readPattern(Text source, Text layout, syntax::SourceSpan span, SourceModel& model)
{
    const syntax::PatternParser parser(source, layout, {}, cppModuleResolver(layout, model, syntax::ModuleForm::Capture),
        [&](syntax::SourceSpan name) { return patternKind(name.text(source), model); }, {true, false});
    return lowerCppPattern(parser.parse(span), source, model);
}

void collectCaptures(const SourcePattern& pattern, std::vector<SourceCapture>& captures,
                     std::set<std::string>& names, const SourceModel& model, bool structured = false)
{
    for (const auto& module : pattern) {
        const auto kind = patternKind(module.name, model);
        for (const auto& argument : module.arguments) {
            if (const auto* nested = std::get_if<SourcePattern>(&argument)) {
                collectCaptures(*nested, captures, names, model, true);
                continue;
            }
            const auto* constrained = std::get_if<SourceConstrainedCapture>(&argument);
            const auto* ordinary = std::get_if<PatternArgument>(&argument);
            const auto* capture = ordinary ? ordinary->getCapture() : nullptr;
            if (!constrained && (!capture || !capture->isNamed())) continue;
            const auto variable = constrained ? PatternVariable(model.constraints.at(constrained->condition).variable)
                                              : *capture;
            const auto name = variable.varname();
            if (name == "lpy_produce" || !names.insert(name).second)
                throw std::runtime_error("invalid or duplicate capture name '" + name + "'");
            const bool moduleName = kind == core::ModuleKind::Star && &argument == &module.arguments.front();
            captures.push_back({name, structured || moduleName || kind == core::ModuleKind::ModuleCapture ||
                                      kind == core::ModuleKind::IteratorCapture ||
                                      variable.isArgs() || variable.isKwds()});
        }
    }
}

std::string lowerCppBody(Text source, Text layout, const syntax::CodeBody& body,
                         std::size_t& line, SourceModel& model)
{
    std::string result;
    for (const auto& entry : body.nodes) {
        const auto span = std::visit([](const auto& node) { return node.source; }, entry);
        line = span.line;
        if (const auto* host = std::get_if<syntax::HostCodeNode>(&entry)) {
            result.append(host->source.text(source));
            continue;
        }

        std::ostringstream code;
        bool padInsideCall = false;
        if (const auto* query = std::get_if<syntax::ContextQueryNode>(&entry)) {
            const auto id = model.queries.size();
            model.queries.push_back(readPattern(source, layout, query->pattern, model));
            code << "lpy_query(" << (query->side == syntax::ContextSide::Left ? "true" : "false") << ", " << id;
            if (query->captures) code << ", &(" << query->captures->text(source) << ')';
            code << ')';
            padInsideCall = true;
        } else {
            const auto& production = std::get<syntax::ProductionNode>(entry);
            const bool expression = production.command == syntax::ProductionCommand::MakeString;
            const bool terminal = production.command == syntax::ProductionCommand::Produce;
            const auto successor = parseCppLstring(source, layout, production.operand, model, true);
            code << (expression ? "LpyString{" : "do { ");
            if (!expression && successor.modules.empty())
                code << (terminal ? "lpy_produce(); " : "lpy_produce(\"\"); ");
            const char* separator = "";
            for (const auto& module : successor.modules) {
                std::string arguments;
                const auto lower = [&](syntax::SourceSpan argument) {
                    const auto nested = syntax::Parser(source, layout).code(argument,
                        syntax::HostSyntax::Braced, syntax::CodeScope::Host);
                    return lowerCppBody(source, layout, nested, line, model);
                };
                if (module.insertion) {
                    code << separator;
                    if (!expression) code << "lpy_produce(";
                    code << "lpy_reinsert(" << lower(module.insertion->expression) << ')';
                    if (!expression) code << "); ";
                    separator = expression ? ", " : "";
                    continue;
                }
                const auto& unpacking = module.arguments.unpacking;
                if (module.argumentList) {
                    auto rest = *module.argumentList;
                    // Copy host expressions between unpacking nodes, including template commas.
                    for (const auto& unpack : unpacking) {
                        arguments += lower({rest.begin, unpack.source.begin, rest.line});
                        arguments += unpack.kind == syntax::UnpackKind::Positional ? "lpy_unpack(" : "lpy_unpack_keywords(";
                        arguments += lower(unpack.operand);
                        arguments += ')';
                        rest.line = unpack.source.line + std::count(layout.begin() + unpack.source.begin,
                                                                    layout.begin() + unpack.source.end, '\n');
                        rest.begin = unpack.source.end;
                    }
                    arguments += lower(rest);
                }
                code << separator;
                if (!unpacking.empty()) {
                    if (!expression) code << "lpy_produce(";
                    code << "lpy_make_module(" << std::quoted(std::string(module.name.text(source)))
                         << ", {" << arguments << "})";
                    if (!expression) code << "); ";
                } else {
                    code << (expression ? "{" : "lpy_produce(")
                         << std::quoted(std::string(module.name.text(source))) << ", {" << arguments
                         << (expression ? "}}" : "}); ");
                }
                separator = expression ? ", " : "";
            }
            if (terminal) code << "return; ";
            code << (expression ? "}" : "} while (false);");
        }

        const auto original = span.text(source);
        auto generated = code.str();
        const auto missingLines = std::count(original.begin(), original.end(), '\n') -
                                  std::count(generated.begin(), generated.end(), '\n');
        if (missingLines > 0) {
            if (padInsideCall) generated.insert(generated.size() - 1, missingLines, '\n');
            else generated.append(missingLines, '\n');
        }
        result += generated;
    }
    return result;
}

SourceRule readRule(Text source, Text layout, const syntax::RuleNode& node,
                    std::size_t& line, SourceModel& model)
{
    if (node.header.end == node.body.begin || node.bodyKind != syntax::RuleBody::Code || node.isStatic)
        throw std::runtime_error("expected a production rule header ending in ':'");
    const auto end = syntax::lineEnd(layout, node.body.begin);
    if (end >= node.body.end || !trim(layout.substr(node.body.begin, end - node.body.begin)).empty())
        throw std::runtime_error("expected an indented C++ rule body after ':'");

    const auto read = [&](std::optional<syntax::SourceSpan> span) {
        return span ? readPattern(source, layout, *span, model) : SourcePattern{};
    };
    const auto& header = node.patterns;
    core::RulePatterns<SourcePattern> patterns{
        read(header.predecessor), read(header.left), read(header.newLeft), read(header.right), read(header.newRight)};
    std::vector<SourceCapture> captures;
    std::set<std::string> names;
    for (const auto* pattern : patterns.inSourceOrder()) collectCaptures(*pattern, captures, names, model);
    const auto body = layout.substr(end + 1, node.body.end - end - 1);
    if (body.find_first_not_of(" \t\r\n") == Text::npos)
        throw std::runtime_error("expected an indented C++ rule body after ':'");
    auto code = lowerCppBody(source, layout, node.code, line, model);
    return {std::move(patterns), std::move(captures), {node.code.source.line, std::move(code)},
            node.filter, node.group};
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
            } else if (const auto* filter = std::get_if<syntax::FilterNode>(&node)) {
                SourceFilter entry{filter->method, model.moduleLines.size(), {}};
                const auto modules = parseCppLstring(source, layout, filter->modules, model);
                for (const auto& module : modules.modules)
                    entry.modules.emplace_back(module.name.text(source));
                model.filters.push_back(std::move(entry));
            } else if (const auto* group = std::get_if<syntax::GroupNode>(&node)) {
                model.groups.push_back({group->expression.line, std::string(group->expression.text(source))});
            } else if (std::holds_alternative<syntax::EndGroupNode>(node)) {
                // The AST has already attached the active group to subsequent rules.
                continue;
            } else if (const auto* directive = std::get_if<syntax::DirectiveNode>(&node)) {
                const auto argument = directive->argument.text(layout);
                switch (directive->kind) {
                case syntax::Directive::Axiom: {
                    if (axiomSeen) throw std::runtime_error("duplicate Axiom directive");
                    axiomSeen = true;
                    const auto axiom = parseCppLstring(source, layout, directive->argument, model);
                    for (const auto& token : axiom.modules) {
                        SourceModule<double> module{std::string(token.name.text(source)), {}};
                        for (const auto& value : checkedArguments(token))
                            module.arguments.push_back(number(std::string(value.text(source))));
                        model.axiom.push_back(std::move(module));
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
            const auto hostLayout = cppLayout(block.code);
            const auto code = syntax::Parser(block.code, hostLayout).code(
                {0, block.code.size(), line}, syntax::HostSyntax::Braced, syntax::CodeScope::Host);
            block.code = lowerCppBody(block.code, hostLayout, code, line, model);
        }
    } catch (const syntax::ParseError& error) {
        throw std::runtime_error("line " + std::to_string(error.line) + ": " + error.what());
    } catch (const std::exception& error) {
        throw std::runtime_error("line " + std::to_string(line) + ": " + error.what());
    }
    return model;
}

} // namespace cpp::detail
LPY_END_NAMESPACE
