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

#include <functional>
#include <initializer_list>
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
using Value = std::variant<int, std::string>;
using Module = core::ParamModuleWithArguments<Value>;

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

class System final : public core::SystemExecution<System, Rule, std::vector<Value>> {
public:
    Context& backendContext() const { return context_; }

    Module makeBackendModule(const std::string& name, const std::vector<Value>& values) const {
        Module module(resolveModuleClass(name));
        for (const auto& value : values) module.append(value);
        return module;
    }

    core::render::TreeInterpreter commandInterpreter(PGL::Turtle& turtle) const {
        static const core::render::TurtleAdapter adapter{[](core::ParamModule& module, PGL::Turtle& turtle) {
            if (module.name() == "F") turtle.F(std::get<int>(module.readArguments<Module::ParameterList>().at(0)));
        }};
        return {turtle, adapter, [](const std::string& error) { throw std::runtime_error(error); }};
    }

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
    system.setAxiom(AxialTree{system.makeModule("Shoot", {2, std::string("green")})});
    system.addRule(Rule(pattern("Shoot", {"length", "label"}), [&](const auto& captures) {
        auto* context = core::LsysContextWithProduction::currentProductionContext();
        if (context != system.context()) throw std::runtime_error("Expected the system's production context");
        if (!system.isRunning()) throw std::runtime_error("Expected an active derivation");
        context->nproduce(AxialTree{system.makeModule("Mark", {captures.at(1)})});
        return AxialTree{system.makeModule("Advance", {std::get<int>(captures.at(0)) + 1})};
    }));
    system.addRule(Rule(pattern("Advance", {"length"}), [&](const auto& captures) {
        return AxialTree{system.makeModule("F", {captures.at(0)})};
    }), System::eInterpretation);

    Context outer;
    core::ContextMaintainer scope(&outer);
    const auto derived = system.derive(1);
    if (system.isRunning() || !outer.isCurrent())
        throw std::runtime_error("Expected the derivation to release execution and restore the outer context");
    const AxialTree expected{system.makeModule("Mark", {std::string("green")}), system.makeModule("Advance", {3})};
    if (derived != expected) throw std::runtime_error("Unexpected ordered production");

    const auto commands = system.applyInterpretationRules(derived);
    const AxialTree expectedCommands{system.makeModule("Mark", {std::string("green")}), system.makeModule("F", {3})};
    if (commands != expectedCommands || system.sceneInterpretation(derived)->size() != 1)
        throw std::runtime_error("Unexpected interpretation");
}
