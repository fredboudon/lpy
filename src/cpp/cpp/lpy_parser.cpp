// SPDX-License-Identifier: GPL-2.0-or-later
#include "lpy_parser.h"
#include "model_source.h"
#include "../core/parsing/lexical.h"
#include "../core/lsystembuildplan.h"

#include <algorithm>
#include <charconv>
#include <iomanip>
#include <set>
#include <sstream>

namespace lpy {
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

constexpr auto cppSyntax = [] {
    syntax::HostPolicy policy{"{", "}"};
    policy.terminator = ';';
    policy.moduleComment = '#';
    policy.inlineRules = false;
    policy.qualified = [](Text layout, std::size_t pos) {
        return syntax::followsOperator(layout, pos, {".", "::", "->"});
    };
    return policy;
}();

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

void readModuleParameter(Text source, Text layout, bool allowVariadic, syntax::ModuleDeclaration& module)
{
    const auto parameter = trim(layout);
    const auto fail = [&] {
        throw std::invalid_argument("Expected a C++ module parameter in the form 'type name', got '" +
                                    std::string(trim(source)) + "'");
    };
    if (parameter.empty()) fail();

    auto nameStart = parameter.size();
    while (nameStart && syntax::isIdentifierPart(parameter[nameStart - 1])) --nameStart;
    const auto name = parameter.substr(nameStart);
    if (!syntax::isIdentifier(name)) fail();

    static constexpr Text typeKeywords[] = {
        "auto", "bool", "char", "char16_t", "char32_t", "const", "double", "float", "int", "long",
        "short", "signed", "unsigned", "void", "volatile", "wchar_t"
    };
    if (std::find(std::begin(typeKeywords), std::end(typeKeywords), name) != std::end(typeKeywords)) fail();

    const auto type = trim(parameter.substr(0, nameStart));
    const bool variadic = allowVariadic && (type == "*" || type == "**");
    const bool typed = !type.empty() && !variadic;
    if (typed && type.back() == ':') fail();
    const bool previousTyped = !module.parameterTypes.empty();
    if (!module.parameters.empty() && typed != previousTyped)
        throw std::invalid_argument("Use either typed or untyped parameters throughout a module declaration");
    if (typed) {
        const auto offset = static_cast<std::size_t>(type.data() - layout.data());
        module.parameterTypes.emplace_back(source.substr(offset, type.size()));
    }
    module.parameters.emplace_back(variadic ? parameter : name);
}

void parseCppModuleParameters(Text source, Text layout, bool allowVariadic, syntax::ModuleDeclaration& module)
{
    if (trim(layout).empty()) return;
    std::vector<char> closers;
    std::size_t start = 0;
    const auto addParameter = [&](std::size_t end) {
        readModuleParameter(source.substr(start, end - start), layout.substr(start, end - start),
                            allowVariadic, module);
    };
    for (std::size_t pos = 0; pos < layout.size(); ++pos) {
        const auto ch = layout[pos];
        if (!closers.empty() && ch == closers.back()) {
            closers.pop_back();
        } else if (ch == '(' || ch == '[' || ch == '{') {
            closers.push_back(ch == '(' ? ')' : ch == '[' ? ']' : '}');
        } else if (ch == '<' && (closers.empty() || closers.back() == '>')) {
            closers.push_back('>');
        } else if (ch == ')' || ch == ']' || ch == '}' || (ch == '>' && closers.empty())) {
            throw std::invalid_argument("Unexpected closing delimiter in C++ module parameter type");
        } else if (ch == '=' && closers.empty()) {
            throw std::invalid_argument("Default values are not supported in C++ module declarations");
        } else if (ch == ',' && closers.empty()) {
            addParameter(pos);
            start = pos + 1;
        }
    }
    if (!closers.empty()) throw std::invalid_argument("Unclosed delimiter in C++ module parameter type");
    addParameter(layout.size());
}

core::ModuleKind patternKind(Text name, SourceModel& model);

syntax::ModuleResolver cppModuleResolver(Text layout, SourceModel& model,
                                         syntax::ModuleForm reference = syntax::ModuleForm::Plain)
{
    return [layout, &model, reference](syntax::SourceSpan name) {
        const auto token = name.text(layout);
        auto length = std::min(model.names.longest, token.size());
        while (length && !model.names.kinds.count(token.substr(0, length))) --length;
        for (const auto& line : model.moduleLines) {
            for (const auto& module : line->declarations) {
                if (module.name.size() > length && token.substr(0, module.name.size()) == module.name)
                    length = module.name.size();
            }
        }
        if (!length && !token.empty() && syntax::isLetter(token.front())) length = 1;
        model.resolution.emplace_back(length);
        const auto form = reference != syntax::ModuleForm::Plain && length &&
                          patternKind(token.substr(0, length), model) == core::ModuleKind::ModuleCapture
                          ? reference : syntax::ModuleForm::Plain;
        return syntax::ModuleName{length, form};
    };
}

syntax::LstringNode parseCppLstring(Text source, Text layout, syntax::SourceSpan span, SourceModel& model,
                                   bool production = false)
{
    syntax::LstringOptions options;
    options.unpackArguments = production;
    const auto reference = production ? syntax::ModuleForm::Insertion : syntax::ModuleForm::Plain;
    return syntax::parseLstring(source, layout, span, options, cppModuleResolver(layout, model, reference));
}

core::ModuleKind patternKind(Text name, SourceModel& model)
{
    // Resolve file-local aliases in reverse declaration order, before publishing them.
    for (auto line = model.moduleLines.rbegin(); line != model.moduleLines.rend(); ++line) {
        for (auto module = (*line)->declarations.rbegin(); module != (*line)->declarations.rend(); ++module) {
            if (module->alias && name == module->name) name = *module->alias;
        }
    }
    const auto type = model.names.kinds.find(name);
    const auto kind = type == model.names.kinds.end() ? core::ModuleKind::Symbol : type->second;
    model.resolution.emplace_back(kind);
    return kind;
}

const std::vector<syntax::SourceSpan>& checkedArguments(const syntax::LstringModule& module)
{
    if (module.arguments.hasEmptyArgument) throw std::runtime_error("empty module argument");
    return module.arguments.values;
}

SourceFixedValue lowerFixedValue(syntax::SourceSpan expression, Text source, SourceModel& model)
{
    const auto index = model.fixedValues.size();
    model.fixedValues.push_back({expression.line, std::string(expression.text(source))});
    return {index};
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
                    const auto name = capture->name.text(source);
                    if (capture->kind == syntax::CaptureKind::Named && !capture->constraint &&
                        (name == "true" || name == "false"))
                        module.arguments.emplace_back(lowerFixedValue(capture->name, source, model));
                    else module.arguments.push_back(lowerCppCapture(*capture, source, model, wildcard && module.arguments.empty()));
                } else {
                    const auto value = std::get<syntax::FixedValueNode>(argument).expression;
                    module.arguments.emplace_back(lowerFixedValue(value, source, model));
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
                     std::set<std::string>& names, SourceModel& model, bool structured = false)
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
                        cppSyntax, syntax::CodeScope::Host);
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
                const auto name = module.name.text(source);
                const auto typed = model.typedModuleIndices.find(name);
                if (typed != model.typedModuleIndices.end()) {
                    const auto factory = typedModuleSymbol(typed->second);
                    if (unpacking.empty()) {
                        code << factory << (expression ? "(" : "_emit(lpy_produce, ");
                        code << std::quoted(std::string(name));
                        if (!trim(arguments).empty()) code << ", " << arguments;
                        code << ')';
                        if (!expression) code << "; ";
                    } else {
                        if (!expression) code << "lpy_produce(";
                        code << factory << "_packed(lpy_make_module(" << std::quoted(std::string(name))
                             << ", {" << arguments << "}))";
                        if (!expression) code << "); ";
                    }
                } else if (!unpacking.empty()) {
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
    const bool successor = node.bodyKind == syntax::RuleBody::Successor;
    bool staticProduction = node.isStatic;
    if (successor) {
        const auto& production = std::get<syntax::ProductionNode>(node.code.nodes.front());
        const auto trailing = layout.substr(production.source.end, node.body.end - production.source.end);
        if (trailing.find_first_not_of(" \t\r\n") != Text::npos)
            throw std::runtime_error("unexpected code after C++ rule successor");
        const auto modules = parseCppLstring(source, layout, production.operand, model, true);
        staticProduction = staticProduction || std::all_of(modules.modules.begin(), modules.modules.end(),
            [&](const syntax::LstringModule& module) {
                return !module.insertion && !module.arguments.hasEmptyArgument && module.arguments.unpacking.empty() &&
                    std::all_of(module.arguments.values.begin(), module.arguments.values.end(), [&](auto argument) {
                        const auto value = trim(argument.text(source));
                        return syntax::isDecimalLiteral(value) || value == "true" || value == "false";
                    });
            });
    } else {
        if (node.header.end == node.body.begin || node.isStatic)
            throw std::runtime_error("expected a rule header ending in ':' or a successor");
        const auto end = syntax::lineEnd(layout, node.body.begin);
        if (end >= node.body.end || !trim(layout.substr(node.body.begin, end - node.body.begin)).empty() ||
            layout.substr(end + 1, node.body.end - end - 1).find_first_not_of(" \t\r\n") == Text::npos)
            throw std::runtime_error("expected an indented C++ rule body after ':'");
    }

    const auto read = [&](std::optional<syntax::SourceSpan> span) {
        return span ? readPattern(source, layout, *span, model) : SourcePattern{};
    };
    const auto& header = node.patterns;
    core::RulePatterns<SourcePattern> patterns{
        read(header.predecessor), read(header.left), read(header.newLeft), read(header.right), read(header.newRight)};
    std::vector<SourceCapture> captures;
    std::set<std::string> names;
    for (const auto* pattern : patterns.inSourceOrder()) collectCaptures(*pattern, captures, names, model);
    auto code = lowerCppBody(source, layout, node.code, line, model);
    if (staticProduction) captures.clear();
    return {std::move(patterns), std::move(captures), {node.code.source.line, std::move(code)}, staticProduction};
}

// Collect the fragments the native compiler needs, using the AST's source order
// to resolve module names. Runtime bindings and rule registration happen later.
class CppLowerer {
public:
    CppLowerer(Text source, Text layout, std::size_t& line, ModuleNames names)
        : source(source), layout(layout), line(line) { model.names = std::move(names); }

    void operator()(const syntax::HostCodeNode& host)
    {
        if (!host.trivia) model.declarations.push_back({host.source.line, std::string(host.source.text(source))});
    }

    void operator()(const syntax::ModuleNode& declaration)
    {
        if (declaration.declarations.empty()) throw std::runtime_error("expected a module declaration");
        if (!declaration.metadata.otherAttributes.empty())
            throw std::runtime_error("Unsupported module attribute '" + declaration.metadata.otherAttributes.front() + "'");
        model.add(declaration, model.moduleLines, &declaration);
        for (const auto& module : declaration.declarations) {
            if (!module.parameterTypes.empty()) {
                model.typedModuleIndices.insert_or_assign(module.name, model.typedModules.size());
                model.typedModules.push_back({&module, declaration.source.line});
            } else if (module.alias) {
                const auto target = model.typedModuleIndices.find(*module.alias);
                if (target != model.typedModuleIndices.end())
                    model.typedModuleIndices.insert_or_assign(module.name, target->second);
            }
        }
    }

    void operator()(const syntax::FilterNode& filter)
    {
        std::vector<syntax::SourceSpan> names;
        const auto modules = parseCppLstring(source, layout, filter.modules, model);
        names.reserve(modules.modules.size());
        for (const auto& module : modules.modules) names.push_back(module.name);
        model.add(filter, model.filters, std::move(names));
    }

    void operator()(const syntax::GroupNode& group) { model.add(group, model.groups, block(group.expression)); }
    void operator()(const syntax::EndGroupNode&) {}
    void operator()(const syntax::SectionNode&) {}

    void operator()(const syntax::NumericDirectiveNode& numeric)
    {
        model.add(numeric, model.numericDirectives, block(numeric.expression));
    }

    void operator()(const syntax::DirectiveNode& directive)
    {
        if (directive.kind == syntax::Directive::EndLsystem) return;
        if (directive.kind != syntax::Directive::Axiom) unsupported();
        if (model.axiom) throw std::runtime_error("duplicate Axiom directive");
        const auto span = directive.argument;
        const syntax::CodeBody code{span,
            {syntax::ProductionNode{span, span, syntax::ProductionCommand::MakeString}}};
        model.axiom = SourceBlock{span.line, lowerCppBody(source, layout, code, line, model)};
    }

    void operator()(const syntax::RuleNode& node)
    {
        model.add(node, model.rules, readRule(source, layout, node, line, model));
    }

    void operator()(const syntax::InitialisationNode&) { unsupported(); }

    SourceModel finish()
    {
        if (!model.axiom) throw std::runtime_error("missing Axiom directive");
        for (auto& host : model.declarations) {
            line = host.firstLine;
            const auto hostLayout = cppLayout(host.code);
            const auto code = syntax::Parser(host.code, hostLayout).code(
                {0, host.code.size(), line}, cppSyntax, syntax::CodeScope::Host);
            host.code = lowerCppBody(host.code, hostLayout, code, line, model);
        }
        return std::move(model);
    }

private:
    SourceBlock block(syntax::SourceSpan span) const { return {span.line, std::string(span.text(source))}; }

    [[noreturn]] static void unsupported() { throw std::runtime_error("unsupported directive in .lcpp"); }

    Text source;
    Text layout;
    std::size_t& line;
    SourceModel model;
};

} // namespace

SourceModel lowerModel(std::string_view source, std::string_view layout, const syntax::SyntaxTree& tree,
                       core::LsystemBuildPlan& plan, ModuleNames names)
{
    std::size_t line = 1;
    CppLowerer lower(source, layout, line, std::move(names));
    try {
        plan.collect(tree, [&](const auto& node) {
            line = node.source.line;
            lower(node);
        });
        return lower.finish();
    } catch (const syntax::ParseError& error) {
        throw std::runtime_error("line " + std::to_string(error.line) + ": " + error.what());
    } catch (const std::exception& error) {
        throw std::runtime_error("line " + std::to_string(line) + ": " + error.what());
    }
}

} // namespace cpp::detail

core::syntax::SourceDocument cpp::LpyParsing::parseDocument(std::string source, bool allowVariadicParameters)
{
    core::syntax::ParseOptions options;
    options.policy = &detail::cppSyntax;
    options.allowVariadicParameters = allowVariadicParameters;
    options.moduleParameterParser = detail::parseCppModuleParameters;
    return core::syntax::parseDocument(std::move(source), detail::cppLayout, options);
}

core::syntax::SourceDocument cpp::LpyParsing::readDocument(const std::string& filename, bool allowVariadicParameters)
{
    return parseDocument(core::syntax::readSourceFile(filename), allowVariadicParameters);
}

} // namespace lpy
