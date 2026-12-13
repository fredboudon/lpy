// SPDX-License-Identifier: GPL-2.0-or-later
#ifdef LPY_MINIMAL_BACKEND_IN_TREE
#include <core/lsystembuilder.h>
#include <core/matching.h>
#include <core/model_loader.h>
#include <core/parsing/pattern.h>
#include <core/patternmodule.h>
#include <core/patternstring.h>
#include <core/sourcemoduledeclarations.h>
#include <core/systemexecution.h>
#else
#include <lpy/core/lsystembuilder.h>
#include <lpy/core/matching.h>
#include <lpy/core/model_loader.h>
#include <lpy/core/parsing/pattern.h>
#include <lpy/core/patternmodule.h>
#include <lpy/core/patternstring.h>
#include <lpy/core/sourcemoduledeclarations.h>
#include <lpy/core/systemexecution.h>
#endif

#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace example {

namespace core = lpy::core;
namespace syntax = core::syntax;
using core::AxialTree;
using core::PatternVariable;
using Value = std::variant<int, std::string, TOOLS(Vector3)>;
using Module = core::ParamModuleWithArguments<Value>;
extern const core::render::TurtleAdapter turtleAdapter;

} // namespace example

template<>
struct lpy::core::ArgumentPresentation<example::Module::ParameterList> {
    static constexpr auto turtle = &example::turtleAdapter;
    static constexpr lpy::core::FormatField format = nullptr;
};

namespace example {

using PatternModule = core::PatternModule<core::AbstractParamModule<PatternVariable>>;
using Pattern = core::PatternString<PatternModule>;

struct MatchingValues : core::MatchingBackendDefaults<Pattern, std::vector<Value>>,
                        core::ModuleArgumentReader<Module::ParameterList> {
    static Value name_value(const core::ParamModule& module) { return module.name(); }
};

struct RuleBackend {
    using Matching = core::MatchingEngine<MatchingValues>;
};

class Rule final : public core::MatchingRule<RuleBackend> {
public:
    using Body = std::function<AxialTree(const Arguments&)>;

    Rule(PatternModule predecessor, Body body, std::size_t id = 0, std::size_t group = 0, char prefix = 'p')
        : MatchingRule(id, group, prefix), body_(std::move(body)) {
        patterns_.predecessor.append(predecessor);
        collectFormalParameters();
    }

    std::unique_ptr<core::LsysRule> clone() const override { return std::make_unique<Rule>(*this); }
    void consider(Filter filter) { filter_ = std::move(filter); }

private:
    std::optional<Production> execute(const Arguments* captures) const override {
        return executeProduction([&]() -> std::optional<Production> {
            return Production(body_(captures ? *captures : Arguments{}));
        });
    }

    Body body_;
};

class Context final : public core::LsysContextWithProduction {};

class TurtleValues final : public core::render::TurtleArguments {
public:
    explicit TurtleValues(core::ParamModule& module) : TurtleArguments(*module.getClass()), module_(module) {}

    std::size_t size() const override { return module_.size(); }

protected:
    void appendQueryVector(const TOOLS(Vector3)& vector) override { args().emplace_back(vector); }

    bool tryWriteQueryVector(std::size_t index, const TOOLS(Vector3)& vector) override {
        if (!std::holds_alternative<TOOLS(Vector3)>(field(index))) return false;
        args().at(index) = vector;
        return true;
    }

    void writeQueryScalar(std::size_t index, real_t value) override {
        const double coordinate = value;
        if (!std::isfinite(coordinate) || coordinate != std::trunc(coordinate) ||
            coordinate < std::numeric_limits<int>::min() || coordinate > std::numeric_limits<int>::max())
            error("This backend can only store integer scalar coordinates");
        args().at(index) = static_cast<int>(coordinate);
    }

    void replaceQueryVector(std::size_t index, const TOOLS(Vector3)& vector) override { args().at(index) = vector; }

    bool readObject(std::size_t index, Object& result, bool checkOnly) const override {
        const auto& argument = field(index);
        return std::visit([&](auto& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_arithmetic_v<T>) {
                if (const auto* number = std::get_if<int>(&argument)) {
                    if constexpr (std::is_same_v<T, uchar_t>) {
                        if (*number < 0 || *number > std::numeric_limits<uchar_t>::max()) return false;
                    }
                    if (!checkOnly) value = static_cast<T>(*number);
                    return true;
                }
            } else if constexpr (std::is_same_v<T, std::string> || std::is_same_v<T, TOOLS(Vector3)>) {
                if (const auto* field = std::get_if<T>(&argument)) {
                    if (!checkOnly) value = *field;
                    return true;
                }
            }
            return false;
        }, result);
    }

private:
    const Value& field(std::size_t index) const { return module_.readArguments<Module::ParameterList>().at(index); }
    Module::ParameterList& args() { return module_.editArguments<Module::ParameterList>(); }
    core::ParamModule& module_;
};

const core::render::TurtleAdapter turtleAdapter = core::render::TurtleAdapter::fromArguments<TurtleValues>();

class ReadOnlyTurtleValues final : public core::render::TurtleArguments {
public:
    explicit ReadOnlyTurtleValues(const core::ParamModule& module)
        : TurtleArguments(*module.getClass()), module_(module) {}

    std::size_t size() const override { return module_.size(); }

protected:
    bool readObject(std::size_t, Object&, bool) const override { return false; }

private:
    const core::ParamModule& module_;
};

void checkReadOnlyTurtle() {
    PGL::PglTurtle turtle;
    const auto adapter = core::render::TurtleAdapter::fromArguments<ReadOnlyTurtleValues>();
    core::render::TreeInterpreter interpreter(turtle, adapter,
        [](const std::string& error) { throw std::invalid_argument(error); });
    AxialTree drawing{core::ParamModule("F")};
    interpreter.run(drawing);
    if (turtle.getScene()->size() != 1)
        throw std::runtime_error("Expected a drawing with a read-only turtle adapter");
    for (const auto* name : {"GetPos", "GetFrame"}) {
        AxialTree query{core::ParamModule(name)};
        try {
            interpreter.run(query);
            throw std::runtime_error("Expected a turtle query error from a read-only adapter");
        } catch (const std::invalid_argument& error) {
            if (std::string(error.what()).find("requires a writable argument adapter") == std::string::npos ||
                query[0].hasArgumentStorage())
                throw;
        }
    }
}

class System final : public core::SystemExecution<System, Rule, std::vector<Value>> {
public:
    static constexpr char modelLanguage[] = "minimal";
    static constexpr const char* modelExtensions[] = {".lmin"};

    System() { core::render::initializeModuleClasses(); }

    static std::unique_ptr<System> loadModelSource(std::string source, const std::string& filename) {
        auto system = std::make_unique<System>();
        system->reloadModel(std::move(source), filename);
        return system;
    }

    void reloadModel(std::string source, const std::string& filename);

    Context& backendContext() const { return context_; }

    Module makeBackendModule(const std::string& name, const std::vector<Value>& values) const {
        Module module(resolveModuleClass(name));
        for (const auto& value : values) module.append(value);
        return module;
    }

    const core::render::TurtleAdapter& turtleFallbackAdapter() const { return turtleAdapter; }

private:
    mutable Context context_;
};

PatternModule pattern(const std::string& module, std::initializer_list<std::string> names) {
    PatternModule result(module);
    for (const auto& name : names) result.append(PatternVariable(name));
    return result;
}

constexpr char commentMarker = '!';

std::string scanLayout(std::string_view source) {
    std::string layout(source);
    for (auto pos = layout.find(commentMarker); pos != layout.npos; pos = layout.find(commentMarker, pos + 1)) {
        const auto end = syntax::lineEnd(layout, pos);
        std::fill(layout.begin() + pos + 1, layout.begin() + end, ' ');
    }
    return layout;
}

std::string diagnostic(const std::string& filename, std::size_t line, std::string_view message) {
    return (filename.empty() ? "<string>" : filename) + ": line " + std::to_string(line) + ": " +
           std::string(message);
}

int integer(std::string_view text, std::size_t line) {
    text = syntax::trim(text);
    int number = 0;
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, number);
    if (parsed.ec != std::errc{} || parsed.ptr != end)
        throw syntax::ParseError("expected an integer in minimal expression", line);
    return number;
}

struct Expression {
    enum Operation { Literal, AddCapture, MultiplyCapture };
    Operation operation;
    int operand;
    std::size_t line;

    int evaluate(const Rule::Arguments& arguments, const std::string& filename) const {
        if (operation == Literal) return operand;
        const long long capture = std::get<int>(arguments.at(0));
        const auto result = operation == AddCapture ? capture + operand : capture * operand;
        if (result < std::numeric_limits<int>::min() || result > std::numeric_limits<int>::max())
            throw std::runtime_error(diagnostic(filename, line, "minimal integer overflow"));
        return static_cast<int>(result);
    }
};

Expression compileExpression(std::string_view text, std::string_view capture, std::size_t line) {
    if (text.substr(0, 2) != "[[") return {Expression::Literal, integer(text, line), line};
    if (text.size() < 4 || text.substr(text.size() - 2) != "]]")
        throw syntax::ParseError("expected ']]' to close minimal expression", line);
    const auto expression = syntax::trim(text.substr(2, text.size() - 4));
    const auto op = expression.find_first_of("+*");
    if (capture.empty() || syntax::trim(expression.substr(0, op)) != capture)
        throw syntax::ParseError("expected the predecessor capture in minimal expression", line);
    if (op == expression.npos) return {Expression::AddCapture, 0, line};
    return {expression[op] == '+' ? Expression::AddCapture : Expression::MultiplyCapture,
            integer(expression.substr(op + 1), line), line};
}

struct SuccessorModule {
    core::ModuleClassPtr type;
    std::vector<Expression> arguments;
};

class SourceBuilder : public core::LsystemBuildNotifications {
public:
    SourceBuilder(const syntax::SourceDocument& document, const std::string& filename)
        : document_(document), filename_(filename) {}

    auto& moduleDeclarations() { return declarations_; }
    void publish(Context& context) { declarations_.publish(context); }
    void compile() {}
    std::optional<AxialTree> readAxiom() const { return axiom_; }

    int evaluateScale(const syntax::ModuleNode& node) const {
        if (node.metadata.scale || !node.metadata.bases.empty() || !node.metadata.otherAttributes.empty())
            unsupported(node.source);
        return core::ModuleClass::DEFAULT_SCALE;
    }

    [[noreturn]] void missingBase(const std::string&, std::size_t line) const {
        throw syntax::ParseError("minimal backend does not support base classes", line);
    }

    std::size_t evaluateGroup(const syntax::GroupNode& node) const { unsupported(node.source); }
    core::ModuleClassList resolveFilter(const syntax::FilterNode& node) const { unsupported(node.source); }
    std::optional<std::size_t> evaluateNumeric(const syntax::NumericDirectiveNode& node) const {
        unsupported(node.source);
    }

    void lower(const syntax::DirectiveNode& node) {
        if (node.kind == syntax::Directive::Axiom && !node.block) {
            axiom_ = lowerSuccessor(node.argument, {})({});
        } else if (node.kind != syntax::Directive::EndLsystem) {
            unsupported(node.source);
        }
    }

    void lower(const syntax::SectionNode&) {}
    void lower(const syntax::HostCodeNode& node) {
        requireTrivia(node.source);
    }
    template<class Node> void lower(const Node& node) const { unsupported(node.source); }

    Rule prepareRule(const syntax::RuleNode& node, std::size_t id, std::size_t group, char prefix) const {
        const auto& patterns = node.patterns;
        if (patterns.left || patterns.newLeft || patterns.right || patterns.newRight ||
            node.code.nodes.size() != 1 || node.isStatic)
            unsupported(node.source);
        const auto* successor = std::get_if<syntax::ProductionNode>(&node.code.nodes.front());
        if (!successor || !successor->successor) unsupported(node.source);
        // The shared rule extent includes subsequent indented lines.
        const auto operand = successor->operand.text(document_.layout);
        const auto lines = std::count(operand.begin(), operand.end(), '\n');
        requireTrivia({successor->operand.end, node.source.end, successor->operand.line + lines});

        const auto parsed = syntax::PatternParser(document_.source, document_.layout, lstringOptions(),
            resolver(), [this](auto span) { return moduleClass(span)->kind(); }).parse(patterns.predecessor);
        if (parsed.terms.size() != 1 || parsed.terms.front().arguments.size() != 1) unsupported(patterns.predecessor);
        const auto& term = parsed.terms.front();
        const auto* capture = std::get_if<syntax::CaptureNode>(&term.arguments.front());
        if (!capture || capture->kind != syntax::CaptureKind::Named || capture->constraint ||
            !std::holds_alternative<std::monostate>(term.expression))
            unsupported(patterns.predecessor);

        const auto name = capture->name.text(document_.source);
        PatternModule predecessor(moduleClass(term.module.name));
        predecessor.append(PatternVariable(std::string(name)));
        return Rule(std::move(predecessor), lowerSuccessor(successor->operand, name), id, group, prefix);
    }

private:
    [[noreturn]] static void unsupported(syntax::SourceSpan span) {
        throw syntax::ParseError("unsupported minimal model syntax", span.line);
    }

    void requireTrivia(syntax::SourceSpan span) const {
        auto text = span.text(document_.layout);
        while (!text.empty()) {
            const auto end = syntax::lineEnd(text, 0);
            const auto line = syntax::trim(text.substr(0, end));
            if (!line.empty() && line.front() != commentMarker) unsupported(span);
            text.remove_prefix(std::min(end + 1, text.size()));
            ++span.line;
        }
    }

    static syntax::LstringOptions lstringOptions() {
        syntax::LstringOptions options;
        options.comment = commentMarker;
        return options;
    }

    syntax::ModuleResolver resolver() const {
        return [this](syntax::SourceSpan span) {
            const auto text = span.text(document_.layout);
            std::size_t length = 0;
            if (!text.empty() && syntax::isIdentifierStart(text.front()))
                while (length < text.size() && syntax::isIdentifierPart(text[length])) ++length;
            return syntax::ModuleName{length};
        };
    }

    core::ModuleClassPtr moduleClass(syntax::SourceSpan span) const {
        const std::string name(span.text(document_.source));
        if (auto type = classes_.findClass(name)) return type;
        throw syntax::ParseError("unknown minimal module '" + name + "'", span.line);
    }

    Rule::Body lowerSuccessor(syntax::SourceSpan span, std::string_view capture) const {
        const auto parsed = syntax::parseLstring(document_.source, document_.layout, span,
                                                 lstringOptions(), resolver());
        std::vector<SuccessorModule> successor;
        for (const auto& module : parsed.modules) {
            if (module.arguments.hasEmptyArgument)
                throw syntax::ParseError("empty minimal module argument", module.source.line);
            SuccessorModule output{moduleClass(module.name), {}};
            for (const auto& value : module.arguments.values)
                output.arguments.push_back(compileExpression(value.text(document_.source), capture, value.line));
            successor.push_back(std::move(output));
        }
        return [successor = std::move(successor), filename = filename_](const Rule::Arguments& captures) {
            AxialTree tree;
            for (const auto& output : successor) {
                Module module(output.type);
                for (const auto& argument : output.arguments) module.append(argument.evaluate(captures, filename));
                tree.push_back(std::move(module));
            }
            return tree;
        };
    }

    const syntax::SourceDocument& document_;
    const std::string& filename_;
    core::SourceModuleClasses classes_;
    core::StagedModuleDeclarations declarations_{classes_};
    std::optional<AxialTree> axiom_;
};

void System::reloadModel(std::string source, const std::string& filename) {
    syntax::takeModelLanguage(source, filename, modelLanguage);
    syntax::HostPolicy policy;
    policy.comment = commentMarker;
    policy.inlineRules = false;
    syntax::ParseOptions options;
    options.policy = &policy;
    try {
        const auto document = syntax::parseDocument(std::move(source), scanLayout, options);
        SourceBuilder backend(document, filename);
        reloadPreparedModel(filename, [&](core::Lsystem& loaded) {
            core::LsystemBuilder<Rule>(loaded).build(document.tree, backend);
        }, [&] { backend.publish(context_); });
    } catch (const syntax::ParseError& error) {
        throw std::invalid_argument(diagnostic(filename, error.line, error.what()));
    }
}

std::string describe(const AxialTree& tree) {
    std::string result;
    for (const auto& module : tree) {
        if (!result.empty()) result += ' ';
        result += module.name() + '(';
        const auto& arguments = module.readArguments<Module::ParameterList>();
        for (std::size_t i = 0; i < arguments.size(); ++i) {
            if (i) result += ',';
            result += std::to_string(std::get<int>(arguments[i]));
        }
        result += ')';
    }
    return result;
}

void checkLoadedModel(System& system, const std::string& filename) {
    if (system.getFilename() != filename || !system.context()->isDeclared("A") || !system.context()->isDeclared("B"))
        throw std::runtime_error("Expected the source filename and declarations");
    auto tree = system.getAxiom();
    auto derivation = describe(tree);
    for (std::size_t step = 0; step < 3; ++step) {
        tree = system.derive(tree, step, 1);
        derivation += " -> " + describe(tree);
    }
    if (derivation != "A(1) -> B(2) -> A(4) -> B(5)")
        throw std::runtime_error("Unexpected derivation: " + derivation);

    auto commands = system.applyInterpretationRules(tree);
    const auto interpretation = describe(commands);
    if (interpretation != "F(5) ?P(0,0,0)" || system.renderScene(commands)->size() != 1)
        throw std::runtime_error("Unexpected interpretation: " + interpretation);
    system.applyTurtleQueries(commands);
    const auto queried = describe(commands);
    if (queried != "F(5) ?P(0,0,5)") throw std::runtime_error("Unexpected turtle position: " + queried);

    std::cout << std::filesystem::u8path(filename).filename().u8string() << '\n'
              << derivation << '\n' << interpretation << " -> " << queried << " (1 shape)\n";
}

template<class Load>
void checkDiagnostic(Load load, const std::string& expected) {
    try {
        load();
        throw std::runtime_error("Expected diagnostic: " + expected);
    } catch (const std::invalid_argument& error) {
        if (error.what() != expected) throw;
    }
}

void checkModelLoading(const std::filesystem::path& directory) {
    core::ModelLoaderRegistry<> registry;
    registry.registerBackend<System>();
    registry.registerUnavailable("cpp", {".lcpp"});

    const auto byExtension = (directory / "parameters.lmin").u8string();
    const auto byHeader = (directory / "parameters.lcpp").u8string();
    auto extensionModel = registry.load(byExtension);
    auto explicitModel = registry.load(byHeader);
    auto& system = dynamic_cast<System&>(*extensionModel);
    checkLoadedModel(system, byExtension);
    checkLoadedModel(dynamic_cast<System&>(*explicitModel), byHeader);

    const auto invalid = (directory / "malformed.lcpp").u8string();
    const auto invalidExpression = invalid + ": line 8: expected an integer in minimal expression";
    checkDiagnostic([&] { registry.load(invalid); }, invalidExpression);
    checkDiagnostic([&] { system.read(invalid); }, invalidExpression);
    checkDiagnostic([&] { system.setCode("! comment\n\nBAD\n"); },
                    byExtension + ": line 3: unsupported minimal model syntax");
    checkDiagnostic([&] {
        system.setCode("module A(x)\nproduction:\nA(x) --> A(\n    [[x]])\n    ! comment\n    BAD\n");
    }, byExtension + ": line 6: unsupported minimal model syntax");
    const auto invalidSymbol = byExtension + ": line 4: Invalid symbol '$' in AxialTree.";
    checkDiagnostic([&] { system.setCode("module A(x)\nAxiom: A(1)\nproduction:\nA(x) --> $(x)\n"); }, invalidSymbol);
    if (system.getFilename() != byExtension || !system.context()->isDeclared("B") || describe(system.derive(3)) != "B(5)")
        throw std::runtime_error("Expected failed loads to preserve the installed model");
    std::cout << invalidExpression << '\n' << invalidSymbol << '\n';
}

} // namespace example

int main(int argc, char* argv[])
{
    using namespace example;
    if (argc != 2) throw std::invalid_argument("Expected the fixture directory");
    checkModelLoading(std::filesystem::u8path(argv[1]));

    System system;
    using QueryScope = core::ContextQueryScope<Rule::Query>;
    const auto empty = AxialTree{};
    Rule::Query query(empty.begin(), empty.end(), empty.begin(), empty.end(), empty.end(), {}, nullptr);
    {
        const QueryScope outer(*system.context(), &query);
        try {
            const QueryScope nested(*system.context(), nullptr);
            if (QueryScope::active(*system.context())->query())
                throw std::logic_error("Expected a query-free nested rule to mask the outer query");
            throw std::runtime_error("nested rule failed");
        } catch (const std::runtime_error&) {
            if (QueryScope::active(*system.context())->query() != &query)
                throw std::logic_error("Expected the outer query after unwinding the nested rule");
        }
    }
    if (QueryScope::active(*system.context()))
        throw std::logic_error("Expected the query scope to end with the outer rule");

    Rule::Arguments captures;
    try {
        RuleBackend::Matching::module_match(system.makeModule("F", {3}), pattern("F", {"*values"}), captures);
        throw std::runtime_error("Expected an error for an unsupported positional pack");
    } catch (const std::logic_error& error) {
        if (std::string(error.what()).find("positional packs (*args)") == std::string::npos || !captures.empty())
            throw;
    }
    try {
        Rule(pattern("or", {"alternative"}), [](const auto&) { return AxialTree{}; });
        throw std::runtime_error("Expected an error for an unsupported alternative");
    } catch (const std::logic_error& error) {
        if (std::string(error.what()).find("subpatterns") == std::string::npos) throw;
    }

    checkReadOnlyTurtle();
    auto distance = system.makeModule("F", {3});
    const TurtleValues arguments(distance);
    if (arguments.real(0) != 3 || arguments.extract<TOOLS(Vector3)>(0).check() || arguments.extract<int>(1).check())
        throw std::runtime_error("Expected checked scalar and vector argument reads");
    try {
        arguments.real(1);
        throw std::runtime_error("Expected a required read to reject a missing field");
    } catch (const std::invalid_argument& error) {
        if (std::string(error.what()).find("Missing parameter 2") == std::string::npos) throw;
    }

    system.setAxiom(AxialTree{system.makeModule("Shoot", {2, 0, std::string("green")})});
    system.addRule(Rule(pattern("Shoot", {"length", "-", "label"}), [&](const auto& captures) {
        auto* context = core::LsysContextWithProduction::currentProductionContext();
        if (context != system.context()) throw std::runtime_error("Expected the system's production context");
        if (!system.isRunning()) throw std::runtime_error("Expected an active derivation");
        if (captures.size() != 2) throw std::runtime_error("Expected only the named captures");
        context->nproduce(AxialTree{system.makeModule("Mark", {captures.at(1)})});
        return AxialTree{system.makeModule("Advance", {std::get<int>(captures.at(0)) + 1})};
    }));
    system.addRule(Rule(pattern("Advance", {"length"}), [&](const auto& captures) {
        return AxialTree{system.makeModule("F", {captures.at(0)}), system.makeModule("GetPos", {0, 0, 0})};
    }), System::eInterpretation);

    Context outer;
    core::ContextMaintainer scope(&outer);
    const auto derived = system.derive(1);
    if (system.isRunning() || !outer.isCurrent())
        throw std::runtime_error("Expected the derivation to release execution and restore the outer context");
    const AxialTree expected{system.makeModule("Mark", {std::string("green")}), system.makeModule("Advance", {3})};
    if (derived != expected) throw std::runtime_error("Unexpected ordered production");

    auto commands = system.applyInterpretationRules(derived);
    const AxialTree expectedCommands{system.makeModule("Mark", {std::string("green")}),
                                     system.makeModule("F", {3}), system.makeModule("GetPos", {0, 0, 0})};
    if (commands != expectedCommands || system.sceneInterpretation(derived)->size() != 1)
        throw std::runtime_error("Unexpected interpretation");
    if (system.renderScene(commands)->size() != 1 || commands != expectedCommands)
        throw std::runtime_error("Expected rendering to draw without changing the source commands");

    commands.append(system.makeModule("GetPos", {}));
    commands.append(system.makeModule("GetFrame", {std::string("placeholder")}));
    commands.append(system.makeModule("GetPos", {TOOLS(Vector3)(0, 0, 0)}));
    commands.append(system.makeModule("GetFrame", {0, 0, 0, 0, std::string("kept")}));
    const auto position = commands.borrowModule(2);
    const auto emptyQuery = commands.borrowModule(3);
    const auto frameQuery = commands.borrowModule(4);
    if (position->turtleAdapter() != &turtleAdapter)
        throw std::runtime_error("Expected the argument layout to supply the turtle adapter");
    if (emptyQuery->hasArgumentStorage())
        throw std::runtime_error("Expected a query without storage to use the fallback adapter");
    system.applyTurtleQueries(commands);
    if (emptyQuery->turtleAdapter() != &turtleAdapter)
        throw std::runtime_error("Expected the fallback adapter to create the query argument storage");
    const Module::ParameterList expectedPosition{0, 0, 3};
    const Module::ParameterList expectedVector{TOOLS(Vector3)(0, 0, 3)};
    if (position->readArguments<Module::ParameterList>() != expectedPosition ||
        emptyQuery->readArguments<Module::ParameterList>() != expectedVector ||
        commands[5].readArguments<Module::ParameterList>() != expectedVector)
        throw std::runtime_error("Expected GetPos to write the turtle position in the command tree");
    Module::ParameterList expectedFrame{TOOLS(Vector3)(0, 0, 3), TOOLS(Vector3)(0, 0, 1),
                                        TOOLS(Vector3)(1, 0, 0), TOOLS(Vector3)(0, -1, 0)};
    if (frameQuery->readArguments<Module::ParameterList>() != expectedFrame)
        throw std::runtime_error("Expected GetFrame to fill four frame vectors");
    expectedFrame.emplace_back(std::string("kept"));
    if (commands[6].readArguments<Module::ParameterList>() != expectedFrame)
        throw std::runtime_error("Expected GetFrame to preserve trailing fields");
}
