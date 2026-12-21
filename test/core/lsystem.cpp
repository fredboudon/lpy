// SPDX-License-Identifier: GPL-2.0-or-later
#include "cpp/lsystem.h"
#include "cpp/compilation.h"
#include "core/model_loader.h"
#include "core/parsing/lpy_parser.h"
#include "core/render/plot.h"
#include "core/render/text.h"
#include <plantgl/scenegraph/appearance/material.h>
#include <plantgl/scenegraph/geometry/sphere.h>
#include <plantgl/scenegraph/scene/shape.h>
#include <plantgl/scenegraph/transformation/scaled.h>

#include <atomic>
#include <cassert>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <type_traits>

namespace {
using LPY(cpp::Lsystem);
using LPY(cpp::LsysRule);
using LPY(cpp::MatchArguments);
using LPY(cpp::MatchModule);
using LPY(core::AxialTree);
using LPY(cpp::PatternArgument);
using LPY(cpp::PatternModule);
using LPY(cpp::PatternValue);

MatchModule numbered(const char* name, std::int64_t value)
{
    MatchModule module(name);
    module.append(value);
    return module;
}

std::int64_t value(const LPY(core::ParamModule)& module)
{ return std::get<std::int64_t>(module.readArguments<MatchModule::ParameterList>().at(0)); }

PatternModule capture(const char* name, const char* variable)
{
    PatternModule pattern(name);
    pattern.append(PatternArgument::capture(variable));
    return pattern;
}

LsysRule rename(const char* input, const char* output)
{
    return LsysRule({capture(input, "value")}, [output](const MatchArguments& arguments) {
        return AxialTree{numbered(output, std::get<std::int64_t>(std::get<PatternValue>(arguments[0].value)))};
    });
}

void compile_on_worker_and_load_on_host()
{
    const std::string source = "module PendingNative(int i)\nAxiom: PendingNative(4)QZT\n";
    const std::string filename = "pending.lcpp";
    const auto& classes = lpy::core::ModuleClassTable::get();
    AxialTree retained;
    {
        lpy::cpp::Compilation job(source, filename);
        assert(!job.isCurrent());
        // The worker must use the original snapshot, in which QZT means
        // three single-letter modules. A later compilation would see one.
        auto added = lpy::core::ModuleClassTable::get().declare("QZT");
        std::thread worker([&] { job.compile(); });
        worker.join();
        assert(!classes.find("PendingNative"));
        assert(!job.isCurrent());
        auto loaded = job.load();
        assert(loaded->getFilename() == filename);
        retained = loaded->getAxiom();
        assert(retained.size() == 4 && retained[1].name() == "Q");
    }
    assert(value(retained[0]) == 4);
}

void update_native_runtime_parameters()
{
    using lpy::core::RuntimeParameterValues;
    const std::string source = R"lcpp(LPY_PARAMETER(int, increment, 2);
static_assert(std::is_same_v<decltype(increment), const int&>);
module NativeParameterInput(int value)
Axiom: NativeParameterInput(increment)
production:
NativeParameterInput(value):
    produce NativeParameterInput(value.as<std::int64_t>() + increment)
)lcpp";

    lpy::cpp::Compilation job(source, "runtime_parameters.lcpp");
    job.compile();
    auto system = job.load({{"increment", std::int64_t{3}}});
    auto independent = job.load();
    assert(value(system->getAxiom()[0]) == 3);
    const auto parameters = system->runtimeParameters();
    assert(parameters.size() == 1 && parameters[0].name == "increment");
    assert(std::get<std::int64_t>(parameters[0].defaultValue) == 2);
    assert(std::get<std::int64_t>(parameters[0].value) == 3);
    assert((independent->runtimeParameterValues() == RuntimeParameterValues{{"increment", std::int64_t{2}}}));

    const auto setIncrement = [&](int increment) {
        system->setRuntimeParameter("increment", std::int64_t{increment});
    };
    setIncrement(5);
    assert(value(system->derive(1)[0]) == 8);
    assert(value(independent->derive(1)[0]) == 4);

    {
        Lsystem destination;
        destination.setAxiom(system->getAxiom());
        destination.addRulesFrom(*system);
        try {
            setIncrement(9);
            assert(false && "A live copy of a native rule must pin its parameter state");
        } catch (const std::runtime_error&) {
        }
        assert(value(destination.derive(1)[0]) == 8);
    }
    setIncrement(7);
    assert(std::get<std::int64_t>(system->runtimeParameter("increment")) == 7);

    {
        // Copying an installed system shares its library rather than creating
        // new slots. Both copies are frozen until the sharing copy disappears.
        Lsystem copied = *system;
        assert(value(copied.derive(1)[0]) == 10);
        try {
            copied.setRuntimeParameter("increment", std::int64_t{13});
            assert(false && "A copied system must not mutate shared parameters");
        } catch (const std::runtime_error&) {
        }
        try {
            setIncrement(13);
            assert(false && "An outstanding copy must pin source parameters");
        } catch (const std::runtime_error&) {
        }
    }

    struct BlockingDebugger : Lsystem::Debugger {
        std::mutex mutex;
        std::condition_variable changed;
        bool entered = false;
        bool resume = false;
        void begin(const AxialTree&, lpy::core::eDirection) override {
            std::unique_lock lock(mutex);
            entered = true;
            changed.notify_one();
            changed.wait(lock, [&] { return resume; });
        }
    };
    auto debugger = std::make_shared<BlockingDebugger>();
    system->setDebugger(debugger);
    AxialTree derived;
    std::thread worker([&] { derived = system->derive(1); });
    {
        std::unique_lock lock(debugger->mutex);
        debugger->changed.wait(lock, [&] { return debugger->entered; });
        try {
            setIncrement(11);
            assert(false && "A running model must reject parameter updates");
        } catch (const lpy::core::ConcurrentExecution&) {
        }
        debugger->resume = true;
    }
    debugger->changed.notify_one();
    worker.join();
    assert(value(derived[0]) == 10);
    system->clearDebugger();
    setIncrement(11);
    assert(value(system->derive(1)[0]) == 14);
}

void render_native_graphical_parameters()
{
    using lpy::core::RuntimeGraphic;
    using lpy::GraphicKind;
    AxialTree retained;
    PGL::ScenePtr scene;
    const PGL::Color3 color(12, 34, 56);
    {
        lpy::cpp::Compilation job(R"lcpp(
LPY_PARAMETER(lpy::model::Appearance, paint, lpy::model::Appearance{});
LPY_PARAMETER(lpy::model::Geometry, mesh, lpy::model::Geometry{});
module Drawable
Axiom: Drawable
interpretation:
Drawable --> SetColor(paint) @g(mesh)
)lcpp", "native_graphics.lcpp");
        job.compile();
        PGL::SpherePtr sphere(new PGL::Sphere(2));
        auto system = job.load({{"paint", RuntimeGraphic{GraphicKind::Appearance, new PGL::Material(color)}},
                                {"mesh", RuntimeGraphic{GraphicKind::Geometry, sphere.get()}}});
        sphere->getRadius() = 3;
        const auto snapshot = std::get<RuntimeGraphic>(system->runtimeParameter("mesh"));
        assert(dynamic_cast<PGL::Sphere*>(snapshot.object.get())->getRadius() == 2);
        retained = system->interpret(system->getAxiom());
        scene = system->sceneInterpretation(system->getAxiom());
        system->setRuntimeParameters({{"paint", RuntimeGraphic{}},
                                      {"mesh", RuntimeGraphic{GraphicKind::Geometry, new PGL::Sphere(4)}}});
        system->clear();
    }
    Lsystem reader;
    for (const auto& rendered : {scene, reader.sceneInterpretation(retained)}) {
        assert(rendered->size() == 1);
        auto shape = dynamic_pointer_cast<PGL::Shape>(rendered->getAt(0));
        assert(dynamic_pointer_cast<PGL::Material>(shape->getAppearance())->getAmbient() == color);
        auto geometry = shape->getGeometry();
        if (auto scaled = dynamic_pointer_cast<PGL::Scaled>(geometry)) geometry = scaled->getGeometry();
        auto sphere = dynamic_pointer_cast<PGL::Sphere>(geometry);
        assert(sphere && sphere->getRadius() == 2);
    }
}

void load_registered_model()
{
    lpy::core::ModelLoaderRegistry<> registry;
    registry.registerBackend<Lsystem>();
    registry.registerUnavailable("python", {".lpy"});
    const auto model = registry.loadSource("%language: cpp\nAxiom: F(2)\n", "model.lpy");
    const auto& native = dynamic_cast<const Lsystem&>(*model);
    assert(native.getFilename() == "model.lpy" && value(native.getAxiom()[0]) == 2);

    const auto rejected = [](auto action, const std::string& message) {
        try {
            action();
            assert(false);
        } catch (const std::invalid_argument& error) {
            assert(error.what() == message);
        }
    };
    rejected([&] { registry.loadSource("%language: python\nAxiom: F\n", "model.lcpp"); },
             "model.lcpp: line 1: unavailable model backend 'python'");
    rejected([&] { registry.loadSource("Axiom: F\n", "model.lpy"); },
             "model.lpy: unavailable model backend 'python'");
    rejected([&] { registry.loadSource("\n%language: missing\n", "model.lcpp"); },
             "model.lcpp: line 2: unknown model backend 'missing'");

    const auto custom = [](std::string source, const std::string& filename) {
        if (source == "fail") throw std::runtime_error("custom load failed");
        assert(source == "data" || source == "\r\n" + std::string(sizeof("%language: custom") - 1, ' ') + "\r\ndata");
        auto result = std::make_unique<lpy::core::Lsystem>();
        result->setFilename(filename);
        return result;
    };
    registry.registerLoader("custom", custom, {".custom", ".alt"});
    assert(registry.loadSource("\r\n%language: custom\r\ndata", "example.lcpp")->getFilename() == "example.lcpp");
    assert(registry.loadSource("data", "example.alt")->getFilename() == "example.alt");

    rejected([&] { registry.registerBackend<Lsystem>(); }, "duplicate model loader for language 'cpp'");
    rejected([&] { registry.registerLoader("other", custom, {".fresh", ".custom"}); },
             "duplicate model extension '.custom'");
    rejected([&] { registry.registerUnavailable("other", {".fresh", ".fresh"}); },
             "duplicate model extension '.fresh'");
    rejected([&] { registry.registerLoader("other", custom, {".lpy"}); },
             "duplicate model extension '.lpy'");
    registry.registerUnavailable("other", {".fresh"});
    rejected([&] { registry.loadSource("data", "example.fresh"); },
             "example.fresh: unavailable model backend 'other'");
    try {
        registry.loadSource("fail", "example.custom");
        assert(false);
    } catch (const std::runtime_error& error) {
        assert(std::string(error.what()) == "custom load failed");
    }
    assert(registry.loadSource("data", "example.custom")->getFilename() == "example.custom");
    assert(value(native.getAxiom()[0]) == 2);
}

void derive_and_decompose()
{
    Lsystem system;
    system.setAxiom({numbered("SysA", 3), numbered("SysA", 5)});
    system.addProductionRule(rename("SysA", "SysB"));
    system.addProductionRule(rename("SysD", "SysE"));
    system.addDecompositionRule(rename("SysB", "SysC"));
    system.addDecompositionRule(rename("SysC", "SysD"));
    system.setDecompositionMaxDepth(2);
    system.setDerivationLength(2);
    for (const auto direction : {LPY(core::eForward), LPY(core::eBackward)}) {
        system.setDirection(direction);
        assert((system.derive(1) == AxialTree{numbered("SysD", 3), numbered("SysD", 5)}));
        assert((system.derive() == AxialTree{numbered("SysE", 3), numbered("SysE", 5)}));
    }
    assert((system.decompose({numbered("SysB", 3)}) == AxialTree{numbered("SysD", 3)}));
    assert(system.nbTotalRules() == 4 && system.nbRules(Lsystem::eProduction, 9) == 0);
}

void prioritize_group_and_fall_back_after_decline()
{
    Lsystem system;
    system.setAxiom({numbered("SysP", 0), numbered("SysP", 1)});
    system.addProductionRule(rename("SysP", "SysFallback"));
    system.addProductionRule(LsysRule({capture("SysP", "value")}, [](const MatchArguments& arguments)
                                                        -> std::optional<AxialTree> {
        if (std::get<std::int64_t>(std::get<PatternValue>(arguments[0].value)) == 0) return std::nullopt;
        return AxialTree{};
    }), 2);
    system.setGroup(2);
    assert((system.derive(1) == AxialTree{numbered("SysFallback", 0)}));
    system.setGroup(99);
    assert((system.derive(1) == AxialTree{numbered("SysFallback", 0), numbered("SysFallback", 1)}));
}

void derive_with_new_contexts()
{
    Lsystem system;
    LsysRule::Patterns left;
    left.predecessor = {capture("SysP", "value")};
    left.newLeft = {capture("SysAnchor", "anchor")};
    system.addProductionRule(LsysRule(left, [](const MatchArguments&) { return AxialTree{numbered("SysLeft", 12)}; }));
    LsysRule::Patterns right;
    right.predecessor = {capture("SysP", "value")};
    right.newRight = {capture("SysAnchor", "anchor")};
    system.addProductionRule(LsysRule(right, [](const MatchArguments&) { return AxialTree{numbered("SysRight", 21)}; }));
    const auto anchor = numbered("SysAnchor", 1);
    const auto predecessor = numbered("SysP", 2);
    const auto forward = system.derive({anchor, predecessor}, 1);
    assert(forward.size() == 2 && forward.back().name() == "SysLeft" && value(forward.back()) == 12);
    system.setDirection(LPY(core::eBackward));
    const auto backward = system.derive({predecessor, anchor}, 1);
    assert(backward.size() == 2 && backward.front().name() == "SysRight" && value(backward.front()) == 21);
}

void enforce_partial_bounds_and_forward_cut()
{
    Lsystem system;
    const AxialTree source{MatchModule("SysA"), MatchModule("SysB"), MatchModule("SysC")};
    system.addProductionRule(LsysRule({PatternModule("SysA"), PatternModule("SysB")}, [](const MatchArguments&) {
        return AxialTree{MatchModule("SysPair")};
    }));
    assert((system.partial_derivation(source, 0, 1) == AxialTree{MatchModule("SysA")}));
    assert((system.partial_derivation(source, 0, 2) == AxialTree{MatchModule("SysPair")}));
    assert(system.partial_derivation(source, 99, 2).empty());
    system.setDirection(LPY(core::eBackward));
    assert((system.partial_derivation(source, 1, 1) == AxialTree{MatchModule("SysB")}));

    system.setDirection(LPY(core::eForward));
    const AxialTree branch{MatchModule("SysA"), MatchModule("["), MatchModule("%"), MatchModule("SysB"),
                              MatchModule("]"), MatchModule("SysC")};
    assert((system.derive(branch, 1) == AxialTree{MatchModule("SysA"), MatchModule("["),
                                                   MatchModule("]"), MatchModule("SysC")}));
}

void share_metadata_and_interpretation()
{
    Lsystem system;
    system.setFilename("examples/native.model.lcpp");
    assert(system.getFilename() == "examples/native.model.lcpp");
    assert(system.getShortFilename() == "native.model.lcpp");
    system.setAxiom({numbered("SysInput", 3)});
    system.addInterpretationRule(rename("SysInput", "SysIntermediate"));
    system.addInterpretationRule(rename("SysIntermediate", "SysDrawing"));
    assert(system.nbInterpretationRules(0) == 2 && system.interpretationRule(0, 0).predecessor().size() == 1);
    assert(system.nbProductionRules(0) == 0 && system.nbDecompositionRules(1) == 0);
    system.setInterpretationMaxDepth(2);
    assert((system.interpret(system.getAxiom()) == AxialTree{numbered("SysDrawing", 3)}));
    const AxialTree branch{MatchModule("["), numbered("SysInput", 3), MatchModule("%"), numbered("SysInput", 7),
                              MatchModule("]")};
    assert((system.interpret(branch) == AxialTree{MatchModule("["), numbered("SysDrawing", 3), MatchModule("]")}));
}

void debug_using_stable_positions()
{
    struct Probe : Lsystem::Debugger {
        using Iterator = AxialTree::const_iterator;
        std::vector<std::size_t> matched;
        std::size_t failures = 0;
        bool ignoreError = true;
        void total_match(Iterator first, Iterator last, const AxialTree&, std::size_t length,
                         const LsysRule*, MatchArguments) override {
            assert(sourcePosition(last) == sourcePosition(first) + 1 && length == 1);
            matched.push_back(sourcePosition(first));
        }
        bool error_match(Iterator, Iterator, const AxialTree&, const LsysRule*, MatchArguments) override {
            assert(std::current_exception());
            ++failures;
            return ignoreError;
        }
    };

    Lsystem system;
    system.setAxiom({numbered("DbgA", 1), numbered("DbgA", 2)});
    system.addProductionRule(LsysRule({capture("DbgA", "value")}, [](const MatchArguments&) -> AxialTree {
        throw std::runtime_error("rule declined through an exception");
    }));
    system.addProductionRule(rename("DbgA", "DbgB"));
    auto debugger = std::make_shared<Probe>();
    debugger->alwaysStop = false;
    debugger->insertLstringBreakPointAt(1);
    system.setDebugger(debugger);
    for (const auto direction : {LPY(core::eForward), LPY(core::eBackward)}) {
        system.setDirection(direction);
        debugger->ignoreError = true;
        assert((system.derive(1) == AxialTree{numbered("DbgB", 1), numbered("DbgB", 2)}));
        debugger->ignoreError = false;
        try {
            system.derive(1);
            assert(false && "rule exception should propagate");
        } catch (const std::runtime_error& error) {
            assert(std::string(error.what()) == "rule declined through an exception");
        }
    }
    assert((debugger->matched == std::vector<std::size_t>{1, 1}));
    assert(debugger->failures == 6);
}

void preserve_rule_subtype_on_subsystem_import()
{
    struct TaggedRule : LsysRule {
        explicit TaggedRule(bool& fail) : LsysRule(rename("Source", "Output")), fail(fail) {}
        std::unique_ptr<LPY(core::LsysRule)> clone() const override {
            if (fail) throw std::runtime_error("clone failed");
            return std::make_unique<TaggedRule>(*this);
        }
        bool& fail;
    };

    bool fail = false;
    Lsystem source, target;
    source.addProductionRule(rename("Other", "Output"));
    source.addProductionRule(TaggedRule(fail), 1);
    target.addProductionRule(rename("Existing", "Output"));
    fail = true;
    try {
        target.addSubLsystem(source);
        assert(false && "clone exception should propagate");
    } catch (const std::runtime_error& error) {
        assert(std::string(error.what()) == "clone failed");
    }
    assert(target.nbTotalRules() == 1 && target.nbGroups() == 1);

    fail = false;
    target.addSubLsystem(source);
    const auto& copy = target.productionRule(0, 1);
    assert(dynamic_cast<const TaggedRule*>(&copy));
    assert(&copy != &source.productionRule(0, 1));
}

void detach_debugger_during_step()
{
    struct Probe : Lsystem::Debugger {
        Lsystem& system;
        int& completed;
        Probe(Lsystem& system, int& completed) : system(system), completed(completed) {}
        void begin(const AxialTree&, LPY(core::eDirection)) override {
            assert(system.getDebugger().get() == this);
            system.clearDebugger();
        }
        void end(const AxialTree& result) override {
            assert(!system.hasDebugger());
            assert((result == AxialTree{numbered("DbgB", 1)}));
            ++completed;
        }
    };
    Lsystem system;
    system.setAxiom({numbered("DbgA", 1)});
    system.addProductionRule(rename("DbgA", "DbgB"));
    system.addProductionRule(rename("DbgB", "DbgC"));
    int completed = 0;
    system.setDebugger(std::make_shared<Probe>(system, completed));
    assert((system.derive(2) == AxialTree{numbered("DbgC", 1)}));
    assert(completed == 1 && !system.getDebugger());
}

void derive_with_polymorphic_core()
{
    LPY(core::Lsystem) system;
    system.addRule(rename("CoreA", "CoreB"));
    using Event = lpy::core::DerivationHook;
    struct Context : lpy::cpp::LsysContext {
        void onDerivationHook(Event hook, AxialTree&) override { calls.push_back(hook); }
        std::vector<Event> calls;
    } context;
    system.addRule(rename("CoreB", "CoreC"), lpy::core::Lsystem::eDecomposition);
    const auto result = system.derive(context, AxialTree{numbered("CoreA", 2)}, 1);
    assert(result == AxialTree{numbered("CoreC", 2)});
    assert((context.calls == std::vector<Event>{Event::Start, Event::StartEach, Event::EndEach, Event::End}));
}

void run_with_a_minimal_backend()
{
    using Event = lpy::core::DerivationHook;
    struct Context : lpy::core::LsysContext {
        lpy::core::HookResult invokeHook(const lpy::core::HookEvent& event) override {
            assert(isCurrent());
            calls.push_back(event.hook);
            if (event.hook == Event::StartInterpretation || event.hook == Event::EndInterpretation) {
                assert(event.turtle);
            } else if (event.hook == Event::PostDraw) {
                assert(!event.editable && !event.scene);
            } else {
                assert(event.editable == &event.input);
                const bool ending = event.hook == Event::EndEach || event.hook == Event::End;
                assert(bool(event.scene) == ending);
            }
            return {};
        }
        std::vector<Event> calls;
    };
    struct InMemorySystem : lpy::core::SystemExecution<InMemorySystem, LsysRule> {
        mutable Context context;

        Context& backendContext() const { return context; }
        lpy::core::render::TreeInterpreter commandInterpreter(PGL(Turtle)& turtle) const {
            static const lpy::core::render::TurtleAdapter adapter{+[](lpy::core::ParamModule&, PGL(Turtle)&) {}};
            return {turtle, adapter, +[](const std::string& message) { throw std::invalid_argument(message); }};
        }
    };

    InMemorySystem system;
    system.addRule(rename("MemoryA", "MemoryB"));
    system.addRule(rename("MemoryB", "MemoryC"));
    system.addRule(rename("MemoryC", "MemoryD"), InMemorySystem::eInterpretation);
    system.setAxiom({numbered("MemoryA", 2)});
    system.setDerivationLength(2);

    const auto first = system.derive(1);
    assert((first == AxialTree{numbered("MemoryB", 2)}));
    const auto second = system.derive(first, 1, 1);
    assert((second == AxialTree{numbered("MemoryC", 2)}));
    assert(system.getLastIterationNb() == 2);
    assert((system.context.calls == std::vector<Event>{Event::Start, Event::StartEach, Event::EndEach,
                                                     Event::StartEach, Event::EndEach, Event::End}));
    assert((system.interpret(second) == AxialTree{numbered("MemoryD", 2)}));
    assert(system.context.calls[system.context.calls.size() - 2] == Event::StartInterpretation);
    assert(system.context.calls.back() == Event::EndInterpretation);

    static int displayed = 0;
    lpy::core::render::registerPglPlotFunction(+[](const PGL(ScenePtr)&) { ++displayed; });
    const auto animated = system.animate(0);
    lpy::core::render::cleanPglPlotFunction();
    assert(animated == second && displayed == 3);
}

void reject_incompatible_rule_import_before_modifying_the_destination()
{
    struct ForeignRule : lpy::core::LsysRule {
        ForeignRule() : lpy::core::LsysRule(0, 0, 'd') {}
        std::unique_ptr<lpy::core::LsysRule> clone() const override {
            return std::make_unique<ForeignRule>(*this);
        }
        bool rewriteProduction(const AxialTree&, Position, AxialTree&, Position&,
                               AxialTree::IteratorMap*, lpy::core::eDirection, const AcceptPosition&) const override {
            assert(false && "foreign recursive rule must never be reached");
            return false;
        }
        bool isCompatible(lpy::core::eDirection) const override { return true; }
        std::vector<std::size_t> predecessorClassIds(lpy::core::eDirection) const override { return {}; }
    };

    Lsystem destination;
    destination.setAxiom({numbered("RejectedImportInput", 7)});
    destination.addProductionRule(rename("RejectedImportInput", "OriginalImportOutput"));
    const auto original = destination.derive(1);
    const auto originalGroups = destination.nbGroups();

    for (const auto kind : {Lsystem::eDecomposition, Lsystem::eInterpretation}) {
        lpy::core::Lsystem source;
        source.addRule(rename("RejectedImportInput", "WouldReplaceOriginal"), Lsystem::eProduction, 2);
        source.addRule(ForeignRule{}, kind, 2);

        bool rejected = false;
        try {
            destination.addRulesFrom(source);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        assert(rejected);
        assert(destination.nbGroups() == originalGroups && destination.nbTotalRules() == 1);
        assert(destination.derive(1) == original);
    }
}

void apply_shared_module_declarations()
{
    namespace syntax = lpy::core::syntax;
    lpy::cpp::LsysContext context;
    lpy::core::ContextMaintainer scope(&context);
    context.applyModuleDeclarations(syntax::parseModuleDeclarations("BatchModule(weight), BatchAlias=BatchModule").modules);
    assert(context.isDeclared("BatchModule") && context.isDeclared("BatchAlias"));
    const auto names = syntax::parseModuleNames("BatchModule, BatchAlias   # metadata");
    assert((names.modules == std::vector<std::string>{"BatchModule", "BatchAlias"}));
    context.setModuleScales(names.modules, 3);
    assert(lpy::core::ModuleClassTable::get().find("BatchAlias")->getScale() == 3);
    context.undeclareModules({"BatchAlias", "BatchModule"});
    assert(!context.isDeclared("BatchModule") && !context.isDeclared("BatchAlias"));
}

void preserve_context_options_after_copy()
{
    lpy::cpp::LsysContext context;
    auto copy = context;
    assert(copy.options.find("String matching"));
}

void reject_concurrent_execution_and_stop_without_releasing_the_guard()
{
    Lsystem system;
    system.setAxiom({numbered("ConcurrentInput", 1)});
    system.setDerivationLength(3);
    std::mutex mutex;
    std::condition_variable changed;
    bool entered = false;
    bool resume = false;
    system.addProductionRule(LsysRule({capture("ConcurrentInput", "value")}, [&](const MatchArguments&) {
        std::unique_lock lock(mutex);
        entered = true;
        changed.notify_one();
        changed.wait(lock, [&] { return resume; });
        return AxialTree{numbered("ConcurrentInput", 2)};
    }));
    std::thread worker([&] { assert(value(system.derive()[0]) == 2); });
    {
        std::unique_lock lock(mutex);
        changed.wait(lock, [&] { return entered; });
        assert(system.isRunning());
        try {
            system.derive();
            assert(false && "A running system must reject concurrent derivation");
        } catch (const lpy::core::ConcurrentExecution&) {
        }
        system.executionContext().stop();
        assert(system.isRunning());
        resume = true;
    }
    changed.notify_one();
    worker.join();
    assert(!system.isRunning());
    assert(!system.isEarlyReturnEnabled());
    assert(system.getLastIterationNb() == 1);
}

void parallel_cpp_production_preserves_order_and_pending_modules()
{
    Lsystem system;
    system.setDerivationLength(1);
    AxialTree source;
    source.append(MatchModule("["));
    for (std::int64_t index = 0; index < 32; ++index)
        source.append(numbered("ParallelInput", index));
    source.append(MatchModule("]"));
    system.setAxiom(source);

    const auto caller = std::this_thread::get_id();
    std::atomic<bool> usedWorker{false};
    bool fail = false;
    LsysRule rule({capture("ParallelInput", "value")}, [&](const MatchArguments& arguments) {
        const auto input = std::get<std::int64_t>(std::get<PatternValue>(arguments[0].value));
        if (std::this_thread::get_id() != caller) usedWorker.store(true);
        assert(lpy::core::LsysContextWithProduction::currentProductionContext() == &system.context());
        lpy::cpp::nproduce({numbered("ParallelBefore", input)});
        lpy::cpp::nproduce({numbered("ParallelDuring", input)});
        if (fail && input == 0) throw std::runtime_error("parallel rule failed");
        return AxialTree{numbered("ParallelAfter", input)};
    });
    rule.setParallelizable(true);
    system.addProductionRule(rule);

    const auto check = [&](auto direction) {
        system.setDirection(direction);
        system.setProductionThreadCount(1);
        const auto sequential = system.derive();
        assert(sequential.size() == 98);
        assert(sequential[1].name() == "ParallelBefore" && value(sequential[1]) == 0);
        usedWorker.store(false);
        system.setProductionThreadCount(4);
        assert(system.derive() == sequential);
        assert(usedWorker.load());
        assert(system.context().get_nproduction().empty());
    };
    check(lpy::core::eForward);
    check(lpy::core::eBackward);

    system.setDirection(lpy::core::eForward);
    fail = true;
    try {
        system.derive();
        assert(false);
    } catch (const std::runtime_error& error) {
        assert(std::string(error.what()) == "parallel rule failed");
    }
    assert(system.getAxiom() == source);
    assert(system.context().get_nproduction().empty());
    assert(!system.isCurrent());
    fail = false;
    check(lpy::core::eForward);

    auto withCut = source;
    withCut.insertAt(10, MatchModule("%"));
    usedWorker.store(false);
    const auto skipped = system.derive(withCut);
    assert(!usedWorker.load());
    system.setProductionThreadCount(1);
    assert(system.derive(withCut) == skipped);

    system.setProductionThreadCount(4);
    system.context().set_nproduction({numbered("ParallelPending", 1)});
    usedWorker.store(false);
    system.derive();
    assert(!usedWorker.load());
    assert(system.context().get_nproduction().empty());

    system.setProductionRuleParallelizable(0, 0, false);
    usedWorker.store(false);
    system.derive();
    assert(!usedWorker.load());

    Lsystem multi;
    multi.setProductionThreadCount(4);
    multi.setAxiom(source);
    LsysRule pair({capture("ParallelInput", "left"), capture("ParallelInput", "right")},
                  [&](const MatchArguments&) {
        if (std::this_thread::get_id() != caller) usedWorker.store(true);
        return AxialTree{numbered("ParallelPair", 1)};
    });
    pair.setParallelizable(true);
    multi.addProductionRule(pair);
    assert(multi.derive().size() == 18);
    assert(!usedWorker.load());
}

void record_native_frames()
{
    Lsystem system;
    system.setCode(R"lcpp(void EndEach(DerivationEvent& event) {
    if (event.iteration == 2) {
        event.frameDisplay(false);
        event.stop();
    }
}
Axiom: X F
derivation length: 3
production:
X --> X F
)lcpp");

    static std::size_t displayed = 0;
    static std::vector<std::pair<std::string, std::size_t>> saved;
    lpy::core::render::registerPglPlotFunction(+[](const PGL(ScenePtr)& scene) { displayed = scene->size(); });
    lpy::core::render::registerSaveImageFunction(+[](const std::string& path, const std::string&) {
        saved.emplace_back(path, displayed);
    });
    system.record("frame-");
    lpy::core::render::cleanSaveImageFunction();
    lpy::core::render::cleanPglPlotFunction();

    assert((saved == std::vector<std::pair<std::string, std::size_t>>{
        {"frame-0.png", 1}, {"frame-1.png", 2}, {"frame-2.png", 2}}));
    assert(!system.context().isEarlyReturnEnabled() && !system.context().isAnimationEnabled());
}
} // namespace

int main()
{
    static_assert(std::is_base_of_v<LPY(core::Lsystem), Lsystem>);
    load_registered_model();
    compile_on_worker_and_load_on_host();
    update_native_runtime_parameters();
    render_native_graphical_parameters();
    derive_with_polymorphic_core();
    run_with_a_minimal_backend();
    apply_shared_module_declarations();
    reject_incompatible_rule_import_before_modifying_the_destination();
    preserve_context_options_after_copy();
    static_assert(std::is_same_v<decltype(std::declval<Lsystem&>().derive()), LPY(core::AxialTree)>);
    {
        Lsystem system;
        const Lsystem& readOnlySystem = system;
        AxialTree commands{numbered("F", 3)};
        assert(lpy::core::render::formatTree(commands) == "F(3)");
        assert(system.sceneInterpretation(commands)->size() == 1);
        assert(!readOnlySystem.getLastComputedScene());
        commands.append(system.makeModule("GetPos", {0.0, 0.0, 0.0}));
        const auto query = commands.borrowModule(1);
        const auto positionZ = [&] { return std::get<double>(query->readArguments<MatchModule::ParameterList>().at(2)); };
        assert(system.renderScene(commands)->size() == 1);
        assert(positionZ() == 0.0);
        system.applyTurtleQueries(commands);
        assert(positionZ() == 3.0);
    }
    {
        Lsystem compiled;
        compiled.setCode(R"lcpp(%language: cpp
module NativeStep(int value)
Axiom: NativeStep(2)
production:
NativeStep(value):
    produce NativeStep(value + 1)
)lcpp");
        const auto result = compiled.derive(2);
        assert(result.size() == 1 && result[0].name() == "NativeStep" && value(result[0]) == 4);
        const auto resumed = compiled.derive(result, 2, 1);
        assert(resumed.size() == 1 && value(resumed[0]) == 5);
        assert(compiled.context().getIterationNb() == 3);
        try {
            compiled.setCode("%language: python\nAxiom: F\n");
            assert(false);
        } catch (const std::invalid_argument& error) {
            assert(std::string(error.what()).find("line 1: model declares language 'python'") != std::string::npos);
        }
        assert(compiled.getAxiom()[0].name() == "NativeStep");
    }
    derive_and_decompose();
    prioritize_group_and_fall_back_after_decline();
    derive_with_new_contexts();
    enforce_partial_bounds_and_forward_cut();
    share_metadata_and_interpretation();
    debug_using_stable_positions();
    detach_debugger_during_step();
    preserve_rule_subtype_on_subsystem_import();
    reject_concurrent_execution_and_stop_without_releasing_the_guard();
    parallel_cpp_production_preserves_order_and_pending_modules();
    record_native_frames();
}
