// SPDX-License-Identifier: GPL-2.0-or-later
#ifdef LPY_MINIMAL_BACKEND_IN_TREE
#include <core/matching.h>
#include <core/patternmodule.h>
#include <core/patternstring.h>
#include <core/systemexecution.h>
#else
#include <lpy/core/matching.h>
#include <lpy/core/patternmodule.h>
#include <lpy/core/patternstring.h>
#include <lpy/core/systemexecution.h>
#endif

#include <cmath>
#include <functional>
#include <initializer_list>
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

struct PatternAccess;
using PatternModule = core::PatternModule<core::AbstractParamModule<PatternVariable>, PatternAccess>;
using Pattern = core::PatternString<PatternModule>;

struct PatternAccess {
    static const Pattern* subpattern(const PatternVariable&) { return nullptr; }
    static Pattern* subpattern(PatternVariable&) { return nullptr; }
    static std::optional<std::size_t> capturedClassId(const PatternVariable&) { return std::nullopt; }
};

// The example supports fixed-arity module patterns with named captures.
// MatchingEngine also instantiates paths for richer captures, which this host reports as errors.
struct MatchingValues : core::ModuleArgumentReader<Module::ParameterList> {
    using PatternModule = example::PatternModule;
    using PatternString = Pattern;
    using Iterator = AxialTree::const_iterator;
    using IteratorMap = AxialTree::IteratorMap;
    using Filter = core::ConsiderFilterPtr;
    using Arguments = std::vector<Value>;

    static bool is_args(const PatternVariable& var) { return var.isArgs(); }
    static bool is_kwargs(const PatternVariable& var) { return var.isKwds(); }
    static bool ignores_value(const PatternVariable& var) { return !var.isNamed(); }
    static bool has_condition(const PatternVariable&) { return false; }
    static bool is_compatible(const PatternVariable&, const Value&) { return true; }
    static Value name_value(const core::ParamModule& module) { return module.name(); }

    static void append_arg(Arguments& args, const Value& value) { args.push_back(value); }
    static void append_arg_ref(Arguments& args, const Value& value) { append_arg(args, value); }
    static void append_args(Arguments& args, const Arguments& values) {
        args.insert(args.end(), values.begin(), values.end());
    }
    static void prepend_args(Arguments& args, const Arguments& values) {
        args.insert(args.begin(), values.begin(), values.end());
    }
    static void append_n_arg(Arguments& args, std::size_t count, const Value& value) {
        args.insert(args.end(), count, value);
    }

    [[noreturn]] static void unsupported() { throw std::logic_error("Unsupported capture in the minimal backend"); }
    static const Pattern& subpattern(const PatternVariable&) { unsupported(); }
    static std::size_t repetition_bound(const PatternVariable&) { unsupported(); }
    static core::ModuleClassPtr captured_class(const PatternVariable&) { unsupported(); }
    static Value module_value(Iterator, Iterator, Iterator, const Filter&) { unsupported(); }
    static Value iterator_value(Iterator, Iterator, Iterator) { unsupported(); }
    static Value empty_list() { unsupported(); }
    static Value missing_value() { unsupported(); }
    static Value single_positional_pack(const core::ParamModule&, bool, bool) { unsupported(); }
    static Value positional_values(const core::ParamModule&, std::size_t, std::size_t) { unsupported(); }
    static Value keyword_values(const core::ParamModule&, std::size_t, bool) { unsupported(); }
    static Arguments fusion_args(const std::vector<Arguments>&) { unsupported(); }
};

struct RuleBackend {
    using Pattern = example::Pattern;
    using Matching = core::MatchingEngine<MatchingValues>;
    using Arguments = Matching::Arguments;
    using Filter = Matching::Filter;
    using IteratorMap = Matching::IteratorMap;

    static void append_captures(Arguments& args, const Arguments& values) { MatchingValues::append_args(args, values); }
};

class Rule final : public core::MatchingRule<RuleBackend> {
public:
    using Body = std::function<AxialTree(const Arguments&)>;

    Rule(PatternModule predecessor, Body body) : body_(std::move(body)) {
        patterns_.predecessor.append(predecessor);
        collectFormalParameters();
    }

    std::unique_ptr<core::LsysRule> clone() const override { return std::make_unique<Rule>(*this); }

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
    System() { core::render::initializeModuleClasses(); }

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

} // namespace example

int main()
{
    using namespace example;
    System system;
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

    system.setAxiom(AxialTree{system.makeModule("Shoot", {2, std::string("green")})});
    system.addRule(Rule(pattern("Shoot", {"length", "label"}), [&](const auto& captures) {
        auto* context = core::LsysContextWithProduction::currentProductionContext();
        if (context != system.context()) throw std::runtime_error("Expected the system's production context");
        if (!system.isRunning()) throw std::runtime_error("Expected an active derivation");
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
